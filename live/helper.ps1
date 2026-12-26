# Gets new versions of the mod from the server you joined, while you play.
# play.bat starts it; you never have to. (Same as helper.sh, for Windows.)
#   helper.ps1 once ADDRESS    get what the server plays right now, then stop
#                           (1 = can't reach it, 2 = didn't get every file)
#   helper.ps1 loop ADDRESS    keep doing that, and the next version, until the game ends
# It only ever adds .pk3 files to home\MOD\ (-Mod, else shatteredvoid), and only if they're complete.
param([string]$Mode = "once", [string]$Address = "", [string]$Game = "ioquake3.x86_64", [string]$Mod = "shatteredvoid")
$ErrorActionPreference = "Stop"
Set-Location (Split-Path -Parent $PSScriptRoot)
$Dir = Join-Path (Get-Location).Path "home/$Mod"
if (-not $Address.Contains(":")) { $Address = $Address + ":27960" }
$Url = "http://$Address"
$Limit = 3MB            # bytes per second, so the download can't make your game stutter
$script:Done = ""
$script:Reached = 1
$Have = @{}             # checksums of files the game can find
New-Item -ItemType Directory -Force $Dir | Out-Null
if ($Mode -eq "loop") { $Host.UI.RawUI.WindowTitle = "Quake download helper (closes by itself)" }

function Say($Text) { Write-Host ((Get-Date -Format "HH:mm:ss") + " " + $Text) }

function Open-Url($Path, $Timeout) {
    $request = [System.Net.HttpWebRequest]::Create($Url + $Path)
    $request.Proxy = $null
    $request.Timeout = $Timeout
    $request.ReadWriteTimeout = $Timeout
    return $request.GetResponse()
}

function Ask($Path) {
    $response = Open-Url $Path 4000
    try {
        $reader = New-Object System.IO.StreamReader($response.GetResponseStream())
        return $reader.ReadToEnd()
    } finally { $response.Close() }
}

function Get-Sha($File) { return (Get-FileHash -Algorithm SHA256 -LiteralPath $File).Hash.ToLower() }

function Trouble($Version, $Why) {
    Say "problem: $Why"
    try {
        Ask ("/trouble?version=" + [uri]::EscapeDataString($Version) + "&why=" + [uri]::EscapeDataString($Why)) | Out-Null
    } catch { }
}

function Get-File($Sha, $Size, $Name, $Path, $Version) {
    if ($Name -notmatch '^[A-Za-z0-9_-]+\.pk3$' -or $Sha -notmatch '^[0-9a-f]{64}$') { return $false }
    if ($Have.ContainsKey($Sha) -and (Test-Path -LiteralPath $Have[$Sha])) { return $true }
    $base = $Name.Substring(0, $Name.Length - 4)
    $part = Join-Path $Dir ($base + ".part")
    $target = Join-Path $Dir ($base + "." + $Sha.Substring(0, 8) + ".pk3")
    try {
        $response = Open-Url $Path 10000
        try {
            $in = $response.GetResponseStream()
            $out = [System.IO.File]::Create($part)
            try {
                $buffer = New-Object byte[] 65536
                $total = 0
                $clock = [System.Diagnostics.Stopwatch]::StartNew()
                while (($n = $in.Read($buffer, 0, $buffer.Length)) -gt 0) {
                    $out.Write($buffer, 0, $n)
                    $total += $n
                    $early = 1000 * $total / $Limit - $clock.ElapsedMilliseconds
                    if ($early -gt 5) { Start-Sleep -Milliseconds ([int]$early) }
                }
            } finally { $out.Close() }
        } finally { $response.Close() }
        if ((Get-Sha $part) -ne $Sha) {
            Trouble $Version "$Name arrived damaged ($total of $Size bytes)"
            return $false
        }
        Move-Item -Force -LiteralPath $part -Destination $target
    } catch {
        Trouble $Version ($Name + ": " + $_.Exception.Message)
        return $false
    }
    $Have[$Sha] = $target
    Say "got $Name ($Size bytes)"
    return $true
}

function Check($Loop) {      # one round
    $lines = (Ask "/list") -split "`n"
    $first = $lines[0].Trim() -split " "
    if ($first[0] -ne "version") { throw "strange answer from $Url" }
    $script:Reached = 2
    $now = $first[1]
    $next = $first[2]
    if ($script:Done -eq "$now $next") { return }
    foreach ($line in $lines) {
        $f = $line.Trim() -split " "
        if ($f.Count -ne 5) { continue }
        $version = $now
        if ($f[0] -eq "next") {
            if (-not $Loop) { continue }
            $version = $next
        }
        if (-not (Get-File $f[1] $f[2] $f[3] $f[4] $version)) { throw "couldn't get every file" }
    }
    if ($Loop -and $next -ne "-") {
        Ask ("/ready?version=" + [uri]::EscapeDataString($next)) | Out-Null
        Say "ready for $next"
    }
    $script:Done = "$now $next"
}

foreach ($file in @(Get-ChildItem -Path $Dir, "mods/$Mod" -Filter "*.pk3" -ErrorAction SilentlyContinue)) {
    $Have[(Get-Sha $file.FullName)] = $file.FullName
}
if ($Mode -eq "once") {
    try { Check $false } catch {
        Write-Host "Couldn't get the latest version from ${Address}: $($_.Exception.Message)"
        exit $script:Reached
    }
    exit 0
}
# the game takes a moment to start; after that, stop when it's gone
for ($i = 0; $i -lt 30 -and -not (Get-Process -Name $Game -ErrorAction SilentlyContinue); $i++) { Start-Sleep 1 }
while (Get-Process -Name $Game -ErrorAction SilentlyContinue) {
    try { Check $true } catch { Say $_.Exception.Message }
    Start-Sleep 1
}
