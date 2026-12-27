#!/usr/bin/env python3
"""Runs the Quake server and switches it to new versions during a match.

  quake_server.py run              the service (see quake-server.service)
  quake_server.py update VERSION   switch to /srv/quake/versions/VERSION
  quake_server.py status           who is playing, which version, helpers seen

Each mod has a service and a config file of its own (QUAKE_CONFIG says which).

How a switch works is described in README.md in this folder.
"""
import collections, hashlib, http.server, json, os, re, shutil, socket
import subprocess, sys, tempfile, threading, time, urllib.parse, zipfile

ROOT = os.environ.get("QUAKE_ROOT", "/srv/quake")
CONFIG = os.environ.get("QUAKE_CONFIG", "/etc/quake-server/config.json")
GAME = ROOT + "/game"
VERSIONS = ROOT + "/versions"
DOWNLOAD_TIME = 5               # seconds the players' helpers get; the players see nothing
VERSION_RE = re.compile(r"[A-Za-z0-9][A-Za-z0-9.-]{0,60}")
STATUS_RE = re.compile(r"^\s*(\d+)\s+(-?\d+)\s+(\S+)\s+(.*?)\s*(?:\^7)?(\S+)\s+(\d+)$")

with open(CONFIG) as f:
    config = json.load(f)
PORT = config.get("port", 27960)
MOD = config.get("mod", "shatteredvoid")
STATE = config.get("state", ROOT + "/state")    # the only folder the service can write to
CURRENT = STATE + "/current"                    # link to the version being played
HOME = STATE + "/home"
SLEEP_AFTER = config.get("sleep_after", 300)    # seconds without players; 0 = never sleep
OOB = b"\xff\xff\xff\xff"                       # starts every Quake packet outside a match
SOCKET = config.get("socket", "/run/quake-server/control.sock")


def log(*a):
    print("[server]", *a, flush=True)


def version_files(version):
    """The pk3 files of a version: [{name, size, sha}]"""
    out = []
    folder = f"{VERSIONS}/{version}/{MOD}"
    for name in sorted(os.listdir(folder)):
        if name.endswith(".pk3"):
            with open(f"{folder}/{name}", "rb") as f:
                data = f.read()
            out.append({"name": name, "size": len(data), "sha": hashlib.sha256(data).hexdigest()})
    return out


def ask_port(question):
    """Ask the running game something over the network, like a player's server list
    does. The answer has the word SLEEPER where a player's own code goes."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.settimeout(1)
        try:
            s.sendto(OOB + question + b" SLEEPER", ("127.0.0.1", PORT))
            return s.recv(8192)
        except OSError:
            return None


class Game:
    """One ioq3ded process: type commands, read what it prints."""

    def __init__(self, path, home, args, quiet=False):
        self.lines = collections.deque(maxlen=5000)   # (number, time, text)
        self.count = 0
        self.news = threading.Condition()
        self.type_lock = threading.Lock()
        self.quiet = quiet
        self.marker = 0
        self.p = subprocess.Popen(
            [GAME + "/ioq3ded.x86_64", "+set", "fs_basepath", GAME, "+set", "fs_homepath", home,
             "+set", "fs_steampath", path, "+set", "fs_game", MOD, "+set", "dedicated", "1",
             "+set", "sv_pure", "1", "+set", "ttycon", "0", *args],
            cwd=GAME, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        for raw in self.p.stdout:
            text = raw.decode("latin1").rstrip()
            if not self.quiet and not text.startswith(("ECHO-", "broadcast:")):
                print(text, flush=True)
            with self.news:
                self.count += 1
                self.lines.append((self.count, time.time(), text))
                self.news.notify_all()
        self.p.wait()
        with self.news:
            self.news.notify_all()

    def alive(self):
        return self.p.poll() is None

    def type(self, command):
        with self.type_lock:
            try:
                self.p.stdin.write((command + "\n").encode("latin1"))
                self.p.stdin.flush()
            except (BrokenPipeError, ValueError):
                pass

    def wait(self, pattern, since, timeout):
        """First line after number `since` that matches, as (time, match), or None"""
        rx = re.compile(pattern)
        end = time.time() + timeout
        with self.news:
            while True:
                for n, t, text in list(self.lines):
                    if n > since:
                        m = rx.search(text)
                        if m:
                            return t, m
                        since = n
                left = end - time.time()
                if left <= 0 or not self.alive():
                    return None
                self.news.wait(min(left, 1))

    def ask(self, command, timeout=5):
        """What the server prints for a command; None = no answer"""
        self.marker += 1
        start = self.count
        mark = f"ECHO-{self.marker}"
        self.type(command)
        self.type("echo " + mark)
        if not self.wait("^" + mark + r"\b", start, timeout):
            return None
        return [text for n, _, text in list(self.lines) if n > start and not text.startswith("ECHO-")]

    def players(self):
        """People in the game: [{slot, name, ip}] (no bots); None = no answer"""
        lines = self.ask("status")
        if lines is None:
            return None
        out = []
        for line in lines:
            m = STATUS_RE.match(line)
            if m and m[5] != "bot":
                name = re.sub(r"\^.", "", m[4]).strip()
                out.append({"slot": int(m[1]), "name": name or "?", "ip": m[5].split(":")[0]})
        return out

    def stop(self):
        self.type("quit")
        try:
            self.p.wait(5)
        except subprocess.TimeoutExpired:
            self.p.kill()
            self.p.wait()


class Helpers:
    """What the helpers next to the players' games have told us, by address"""

    def __init__(self):
        self.lock = threading.Lock()
        self.seen = {}

    def note(self, ip, **what):
        with self.lock:
            if ip not in self.seen and len(self.seen) > 300:
                return
            h = self.seen.setdefault(ip, {"last": 0, "ready": "", "trouble": {}, "sent": {}, "busy": 0})
            h["last"] = time.time()
            if "ready" in what:
                h["ready"] = what["ready"]
            if "trouble" in what:
                h["trouble"] = {what["version"]: what["trouble"]}
            h["busy"] += what.get("busy", 0)
            if "sent" in what:
                h["sent"][what["sent"]] = what["bytes"]

    def problem(self, ip, version, files):
        """Why this player can't switch yet, or None when they can"""
        with self.lock:
            h = self.seen.get(ip)
            if h and h["ready"] == version:
                return None
            if not h:
                return ("their download helper never contacted the server. They probably started the game "
                        "without play.sh/play.bat, or something blocks "
                        f"TCP port {PORT}. (Address {ip})")
            ago = time.time() - h["last"]
            if version in h["trouble"]:
                return "their download failed: " + h["trouble"][version]
            if ago > 4 and not h["busy"]:
                return f"their download helper stopped: last heard from {ago:.0f} seconds ago"
            total = sum(f["size"] for f in files)
            sent = sum(h["sent"].get(f["sha"], 0) for f in files)
            return (f"still downloading when the {DOWNLOAD_TIME} seconds were over: about {sent / 1e6:.1f} of at most "
                    f"{total / 1e6:.1f} MB sent (slow connection?)")


class Server:
    def __init__(self):
        self.helpers = Helpers()
        self.busy = threading.Lock()
        self.next = None
        self.files = {}
        self.game = None                    # None: asleep, or just being restarted
        self.asleep = False
        self.changing = threading.RLock()   # starting, stopping, falling asleep, waking up

    def version(self):
        return os.path.basename(os.readlink(CURRENT))

    def point_to(self, version):
        tmp = CURRENT + ".new"
        if os.path.lexists(tmp):
            os.unlink(tmp)
        os.symlink(f"{VERSIONS}/{version}", tmp)
        os.replace(tmp, CURRENT)

    def manifest(self, version):
        if version not in self.files:
            self.files[version] = version_files(version)
        return self.files[version]

    def start_game(self, mapname=None, live=False):
        os.makedirs(f"{HOME}/{MOD}", exist_ok=True)
        with open(os.path.dirname(os.path.abspath(__file__)) + "/server.cfg") as f:
            settings = f.read()
        if "name" in config:
            settings += f'\nset sv_hostname "{config["name"]}"\n'
        for name, value in config.get("set", {}).items():      # (only for this mod)
            settings += f'set {name} "{value}"\n'
        with open(f"{HOME}/{MOD}/server.cfg", "w") as f:
            f.write(settings)
        self.game = Game(CURRENT, HOME, [
            "+set", "net_port", str(PORT), "+set", "mm_live", "1" if live else "0",
            "+exec", "server.cfg", "+map", mapname or config["map"]])

    def run(self):
        threading.Thread(target=self.web, daemon=True).start()
        threading.Thread(target=self.control, daemon=True).start()
        fails = 0
        while True:
            with self.changing:
                log("starting version", self.version())
                began = time.time()
                self.start_game()
            self.watch()
            if self.asleep:
                self.sleep()
                fails = 0
                continue
            fails = fails + 1 if time.time() - began < 20 else 0
            log("the game stopped by itself; starting it again")
            time.sleep(min(2 + 5 * fails, 60))

    def watch(self):
        """Returns when the game has stopped, or when it was put to sleep"""
        last_player = last_look = time.time()
        while True:
            time.sleep(0.5)
            with self.changing:
                if not self.game.alive():
                    return
            if not SLEEP_AFTER or time.time() - last_look < min(10, SLEEP_AFTER / 3):
                continue
            last_look = time.time()
            info = ask_port(b"getinfo")
            if not info or self.busy.locked() or not re.search(rb"\\g_humanplayers\\0(\\|$)", info):
                last_player = time.time()       # somebody is there (or we can't tell)
            elif time.time() - last_player >= SLEEP_AFTER:
                status = ask_port(b"getstatus")
                with self.changing:
                    if status and not self.busy.locked():
                        self.answers = {b"getinfo": info, b"getstatus": status}
                        self.asleep = True
                        self.game.stop()
                        self.game = None
                        return

    def sleep(self):
        """The game is off. Answer the server lists for it, until somebody joins."""
        log(f"nobody played for {SLEEP_AFTER} seconds: asleep until somebody joins")
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.bind(("0.0.0.0", PORT))
            while True:
                try:
                    data, who = s.recvfrom(2048)
                    if not data.startswith(OOB):
                        continue
                    words = data[4:].split()
                    if words[:1] == [b"getchallenge"]:      # the first step of joining
                        break
                    if words and words[0] in self.answers:
                        code = words[1] if len(words) > 1 else b""
                        if len(code) <= 128 and not re.search(rb'[\\";]', code):
                            s.sendto(self.answers[words[0]].replace(b"SLEEPER", code), who)
                except OSError:
                    time.sleep(0.1)
        log("somebody joins: waking up")
        with self.changing:
            self.asleep = False

    # ---- files and reports for the helpers ----

    def web(self):
        server = self

        class Handler(http.server.BaseHTTPRequestHandler):
            timeout = 20
            server_version = "quake"
            sys_version = ""

            def log_message(self, *a):
                pass

            def answer(self, code, body=b""):
                self.send_response(code)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def do_GET(self):
                ip = self.client_address[0]
                url = urllib.parse.urlsplit(self.path)
                q = dict(urllib.parse.parse_qsl(url.query))
                now, nxt = server.version(), server.next
                if url.path == "/list":
                    server.helpers.note(ip)
                    out = [f"version {now} {nxt or '-'}"]
                    for which, v in (("now", now), ("next", nxt)):
                        for f in server.manifest(v) if v else []:
                            out.append(f"{which} {f['sha']} {f['size']} {f['name']} /file/{v}/{f['name']}")
                    return self.answer(200, ("\n".join(out) + "\n").encode())
                if url.path == "/ready":
                    server.helpers.note(ip, ready=q.get("version", "")[:80])
                    return self.answer(200, b"ok\n")
                if url.path == "/trouble":
                    why = re.sub(r"[^ -~]", "?", q.get("why", "?"))[:300]
                    server.helpers.note(ip, trouble=why, version=q.get("version", "")[:80])
                    log("helper at", ip, "has trouble:", why)
                    return self.answer(200, b"ok\n")
                m = re.fullmatch(r"/file/([^/]+)/([^/]+)", url.path)
                if m and m[1] in (now, nxt):
                    for f in server.manifest(m[1]):
                        if f["name"] == m[2]:
                            return self.send(ip, f, f"{VERSIONS}/{m[1]}/{MOD}/{m[2]}")
                self.answer(404, b"not found\n")

            def send(self, ip, info, path):
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(info["size"]))
                self.end_headers()
                # (a small buffer, so "sent" is close to what has arrived)
                self.connection.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 65536)
                sent = 0
                server.helpers.note(ip, busy=1)
                try:
                    with open(path, "rb") as f:
                        while chunk := f.read(32768):
                            self.wfile.write(chunk)
                            sent += len(chunk)
                            server.helpers.note(ip, sent=info["sha"], bytes=sent)
                finally:
                    server.helpers.note(ip, busy=-1)

        class Web(http.server.ThreadingHTTPServer):
            daemon_threads = True

            def handle_error(self, request, client_address):
                pass        # someone hung up; their helper reports what went wrong

        Web((config.get("listen", "0.0.0.0"), PORT), Handler).serve_forever()

    # ---- updates ----

    def control(self):
        if os.path.exists(SOCKET):
            os.unlink(SOCKET)
        s = socket.socket(socket.AF_UNIX)
        s.bind(SOCKET)
        os.chmod(SOCKET, 0o600)
        s.listen(4)
        while True:
            c, _ = s.accept()
            threading.Thread(target=self.talk, args=(c,), daemon=True).start()

    def talk(self, c):
        with c, c.makefile("rw") as f:
            words = f.readline().split()

            def say(text):
                log(text)
                try:
                    f.write(text + "\n")
                    f.flush()
                except OSError:
                    pass
            try:
                if words[:1] == ["status"]:
                    self.tell_status(say)
                elif words[:1] == ["update"] and len(words) == 2:
                    if not self.busy.acquire(blocking=False):
                        say("FAILED: another update is still running")
                        return
                    try:
                        self.update(words[1], say)
                    finally:
                        self.next = None
                        self.busy.release()
                else:
                    say("FAILED: unknown command")
            except Exception as e:      # always give an answer
                say(f"FAILED: unexpected problem in the server program: {type(e).__name__}: {e}")

    def tell_status(self, say):
        say(f"version: {self.version()}")
        game = self.game
        if not game:
            say("players: 0 (asleep, wakes up when somebody joins)" if self.asleep else "the game is just starting")
            return
        players = game.players()
        if players is None:
            say("the game server doesn't answer")
            return
        say(f"players: {len(players)}")
        for p in players:
            h = self.helpers.seen.get(p["ip"])
            helper = f"helper seen {time.time() - h['last']:.0f} s ago" if h else "NO helper: can't get updates"
            say(f"  {p['name']} ({p['ip']}): {helper}")

    def test_version(self, version, mapname, say):
        """Start the new version next to the real one, with a copy of the match.
        Returns what's wrong, or None."""
        for f in self.manifest(version):
            path = f"{VERSIONS}/{version}/{MOD}/{f['name']}"
            try:
                bad = zipfile.ZipFile(path).testzip()
            except zipfile.BadZipFile:
                bad = "the whole file"
            if bad:
                return f"{f['name']} is damaged ({bad})"
        if not self.manifest(version):
            return "it has no files"
        if self.game:
            self.game.ask("live_switch test")
        with tempfile.TemporaryDirectory(dir=STATE) as home:
            os.makedirs(f"{home}/{MOD}")
            saved = f"{HOME}/{MOD}/live.txt"
            live = self.game is not None and os.path.exists(saved)
            if live:
                shutil.copy(saved, f"{home}/{MOD}/live.txt")
            test = Game(f"{VERSIONS}/{version}", home, [
                "+set", "net_ip", "127.0.0.1", "+set", "net_enabled", "1", "+set", "net_port", str(PORT + 39),
                "+set", "mm_live", "1" if live else "0", "+map", mapname], quiet=True)
            try:
                ok = test.wait(r"^-----------------------------------$", 0, 20) and test.ask("status", 10)
                text = [t for _, _, t in list(test.lines)]
                bad = [t for t in text if re.match(r"(ERROR|Can't find map|LIVE failed|VM_|Sys_Error|recursive error)", t)]
                if not ok or bad or not any("map: " + mapname in t for t in ok):
                    return "the new version doesn't start: " + (" / ".join(bad[-3:]) or " / ".join(text[-3:]))
            finally:
                test.stop()
        return None

    def update(self, version, say):
        old = self.version()
        if not VERSION_RE.fullmatch(version) or not os.path.isdir(f"{VERSIONS}/{version}/{MOD}"):
            return say(f"FAILED: there is no version {version}")
        if version == old:
            return say(f"FAILED: {version} is already being played")
        if self.asleep:
            say("the server is asleep: testing the new version...")
            wrong = self.test_version(version, config["map"], say)
            if wrong:
                return say(f"FAILED: {wrong}. The server stays on {old}.")
            with self.changing:
                if self.asleep:
                    self.point_to(version)
                    return say(f"DONE: {version} starts when somebody joins")
            say("somebody just woke the server up")
            time.sleep(4)
        game = self.game
        if not game:
            return say("FAILED: the game is just starting, try again in a few seconds")
        lines = game.ask("status")
        mapname = next((l.split()[1] for l in lines or [] if l.startswith("map: ")), None)
        if not mapname:
            return say("FAILED: the game server doesn't answer")

        say("testing the new version next to the match...")
        wrong = self.test_version(version, mapname, say)
        if wrong:
            return say(f"FAILED: {wrong}. Nobody noticed anything; the match goes on with {old}.")

        files = self.manifest(version)
        waiting = game.players()
        if waiting:
            self.next = version
            end = time.time() + DOWNLOAD_TIME
            while time.time() < end and any(self.helpers.problem(p["ip"], version, files) for p in waiting):
                time.sleep(0.1)
        # everybody who is in the game *now* has to have it
        players = game.players()
        if players is None:
            return say("FAILED: the game server stopped answering while the players were downloading")
        problems = [(p, self.helpers.problem(p["ip"], version, files)) for p in players]
        problems = [(p, why) for p, why in problems if why]
        if problems:
            say(f"FAILED: nobody switched; the match goes on with {old}.")
            for p, why in problems:
                say(f"  {p['name']}: {why}")
            return
        self.switch(game, old, version, mapname, players, say)

    def switch(self, game, old, version, mapname, players, say):
        game.type("live_count 0")
        time.sleep(0.15)        # let the players' games get ready (no loading screen)
        start, began = game.count, time.time()
        self.point_to(version)
        game.type("live_switch")
        answer = game.wait(r"^LIVE (saved|busy|failed)(.*)", start, 3)
        if not answer or answer[1][1] != "saved":
            self.point_to(old)
            return say("FAILED: couldn't save the match" + (answer[1][2] if answer else ": no answer") +
                       f". Nobody switched; the match goes on with {old}.")
        loaded = game.wait(r"^LIVE (loaded|failed.*)|^ERROR|^Can't find map", start, 15)
        if not loaded or not loaded[1][0].startswith("LIVE"):
            tail = " / ".join(t for _, _, t in list(game.lines)[-4:])
            self.point_to(old)
            if game.alive():
                game.type(f"set mm_live 1; map {mapname}")
            back = game.wait("^LIVE loaded", game.count, 15) if game.alive() else None
            if not back:
                with self.changing:
                    game.p.kill()       # first, or the new one can't have its port
                    game.p.wait()
                    self.start_game(mapname, live=True)
            return say(f"FAILED: the new version broke while starting, so the server is back on {old} with the "
                       f"same match. Players may have been disconnected and have to join again. ({tail})")
        if loaded[1][1] != "loaded":
            say("WARNING: the new version runs, but the match started over: " + loaded[1][0])
        say(f"the server switched to {version} in {loaded[0] - began:.2f} seconds")
        slow = False
        for p in players:
            back = game.wait(rf"^Client(Begin|Disconnect): {p['slot']}$", start, 15)
            if back and back[1][1] == "Begin":
                say(f"  {p['name']}: back in the game after {back[0] - began:.2f} seconds")
            else:
                slow = True
                say(f"  {p['name']}: " + ("lost the connection" if back else "not back after 15 seconds"))
        say(f"{'DONE, but not everyone made it' if slow else 'DONE'}: now playing {version}")


def client(words):
    s = socket.socket(socket.AF_UNIX)
    try:
        s.connect(SOCKET)
    except OSError as e:
        sys.exit(f"FAILED: the Quake service isn't running ({e})")
    f = s.makefile("rw")
    f.write(" ".join(words) + "\n")
    f.flush()
    done = False
    for line in f:
        print(line, end="", flush=True)
        done = done or line.startswith("DONE")
    sys.exit(0 if done or words[0] != "update" else 1)


if __name__ == "__main__":
    if sys.argv[1:] == ["run"]:
        Server().run()
    elif len(sys.argv) > 1:
        client(sys.argv[1:])
    else:
        print(__doc__)
