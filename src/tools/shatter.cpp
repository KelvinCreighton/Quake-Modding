// Work out the pieces a breakable map falls apart into (see src/maps/breakable.py).
//
//   shatter MAP.bsp OUTPUT_FOLDER
//
// Every func_breakchunk in the finished .bsp is a section of the map. Each of its
// brushes is divided into irregular pieces: points are thrown into it, and every
// piece is the part closest to one point (a Voronoi diagram). What is on the
// outside of a piece (texture, light) is looked up in the .bsp, so a section
// that switches to pieces looks the same as before.
//
// Written: index.dat (all sections and how they touch), marks.dat (the triangles
// that bullet holes and blood can stick to), NNN.col (what you can bump into) and
// NNN.vis (what you can see) for each section, names.txt (the textures).
// The game reads these in bg_break.c and cg_break.c: keep the structs the same.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <numeric>
#include <set>
#include <string>
#include <tuple>
#include <vector>
using namespace std;

typedef vector<char> Bytes;
struct V { double x, y, z; };
static V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static V operator*(V a, double s) { return {a.x * s, a.y * s, a.z * s}; }
static double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static double len(V a) { return sqrt(dot(a, a)); }
struct Plane { V n; double d; };
struct Vert { V p; double s, t, r, g, b; };
typedef vector<V> Poly;

// ------------------------------------------------------------ the .bsp
static Bytes bsp;
template <class T> static const T *lump(int i, int *num) {
    const int *h = (const int *)(bsp.data() + 8 + 8 * i);
    *num = h[1] / (int)sizeof(T);
    return (const T *)(bsp.data() + h[0]);
}
struct DShader { char name[64]; int surf, contents; };
struct DPlane { float n[3], d; };
struct DModel { float mins[3], maxs[3]; int firstSurf, numSurf, firstBrush, numBrush; };
struct DBrush { int firstSide, numSides, shader; };
struct DSide { int plane, shader; };
struct DVert { float p[3], st[2], lm[2], n[3]; unsigned char c[4]; };
struct DSurf { int shader, fog, type, firstVert, numVerts, firstIndex, numIndexes, lm, lmx, lmy, lmw, lmh;
               float o[3], v[9]; int pw, ph; };
static const DShader *shaders; static const DPlane *planes; static const DModel *models;
static const DBrush *brushes; static const DSide *sides; static const DVert *verts; static const int *indexes;
static const DSurf *surfs; static const unsigned char *lights;

// ------------------------------------------------------------ the result
struct Face { Poly p; int mat = -1; vector<Vert> v; int other = -1; vector<int> covers; Plane pl; };
struct Piece {
    int chunk, id, brush, comp = 0;
    vector<Plane> planes;                // turned outwards
    vector<Face> faces;
    vector<Vert> extra; vector<int> extraMat; // triangles of lamps, cables: 3 per material
    V lo, hi, mid;
    vector<V> pts;
    set<int> near;
    V light;
};
static vector<Piece> pieces;
static vector<string> names;
static map<string, int> nameIds;
static int material(const string &n) {
    auto it = nameIds.find(n);
    if (it != nameIds.end()) return it->second;
    names.push_back(n);
    return nameIds[n] = (int)names.size() - 1;
}

static Poly bigPoly(Plane p) {
    V up = fabs(p.n.z) > .8 ? V{1, 0, 0} : V{0, 0, 1};
    V a = cross(up, p.n); a = a * (1 / len(a));
    V b = cross(p.n, a), o = p.n * p.d;
    double r = 8192;
    return {o - a * r - b * r, o + a * r - b * r, o + a * r + b * r, o - a * r + b * r};
}
// the part of w behind p
static Poly clip(const Poly &w, Plane p, double eps = .001) {
    Poly o;
    size_t n = w.size();
    for (size_t i = 0; i < n; i++) {
        V a = w[i], b = w[(i + 1) % n];
        double da = dot(a, p.n) - p.d, db = dot(b, p.n) - p.d;
        if (da <= eps) o.push_back(a);
        if ((da > eps && db < -eps) || (da < -eps && db > eps)) o.push_back(a + (b - a) * (da / (da - db)));
    }
    if (o.size() < 3) o.clear();
    return o;
}
static double area(const Poly &w) {
    V s{0, 0, 0};
    for (size_t i = 2; i < w.size(); i++) s = s + cross(w[i - 1] - w[0], w[i] - w[0]);
    return len(s) / 2;
}
static V middle(const Poly &w) {
    V s{0, 0, 0};
    for (V p : w) s = s + p;
    return s * (1. / w.size());
}
static uint32_t seed = 12345;
static double rnd() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.; }

// light on a map surface: what the engine would show (it makes the light 4 times
// as bright, and keeps the color when that is too much)
static void lightAt(const DSurf &s, double u, double v, double *c) {
    if (s.lm < 0) { c[0] = c[1] = c[2] = 255; return; }
    double x = min(max(u * 128 - .5, 0.), 126.99), y = min(max(v * 128 - .5, 0.), 126.99);
    int xi = (int)x, yi = (int)y;
    double fx = x - xi, fy = y - yi;
    const unsigned char *l = lights + s.lm * 128 * 128 * 3;
    for (int k = 0; k < 3; k++) {
        auto at = [&](int a, int b) { return (double)l[((yi + b) * 128 + xi + a) * 3 + k]; };
        c[k] = 4 * ((at(0, 0) * (1 - fx) + at(1, 0) * fx) * (1 - fy) + (at(0, 1) * (1 - fx) + at(1, 1) * fx) * fy);
    }
    double m = max(c[0], max(c[1], c[2]));
    if (m > 255) for (int k = 0; k < 3; k++) c[k] *= 255 / m;
}

struct Tri { V p[3]; V n; double d; const DSurf *s; const DVert *v[3]; };
static vector<Tri> tris;     // of the section we're working on
static bool weights(const Tri &t, V p, double *w) {
    V n = cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
    double a = dot(n, n);
    if (a < 1e-9) return false;
    w[0] = dot(n, cross(t.p[2] - t.p[1], p - t.p[1])) / a;
    w[1] = dot(n, cross(t.p[0] - t.p[2], p - t.p[2])) / a;
    w[2] = 1 - w[0] - w[1];
    return true;
}
static const Tri *triAt(V p, V n, double *w, double slack) {
    const Tri *best = nullptr; double bw[3], most = -slack;
    for (const Tri &t : tris) {
        if (dot(t.n, n) < .99 || fabs(dot(t.n, p) - t.d) > .3) continue;
        if (!weights(t, p, bw)) continue;
        double m = min(bw[0], min(bw[1], bw[2]));
        if (m > most) { most = m; best = &t; memcpy(w, bw, sizeof bw); }
    }
    return best;
}
static string shaderName(const DSurf &s) { return shaders[s.shader].name; }

static void lookUp(Face &f) {
    double w[3];
    const Tri *t = triAt(middle(f.p), f.pl.n, w, .02);
    for (size_t i = 0; !t && i < f.p.size(); i++)       // only a part of it can be seen
        t = triAt(middle(f.p) * .3 + f.p[i] * .7, f.pl.n, w, .001);
    if (!t) return;
    f.mat = material(shaderName(*t->s));
    for (V p : f.p) {
        Vert v; v.p = p; v.s = v.t = 0;
        weights(*t, p, w);
        double u = 0, l = 0, c[3];
        for (int k = 0; k < 3; k++) { v.s += w[k] * t->v[k]->st[0]; v.t += w[k] * t->v[k]->st[1]; }
        const Tri *q = triAt(p + (middle(f.p) - p) * .03, f.pl.n, w, .05);
        if (!q) { q = t; weights(*t, middle(f.p), w); }
        for (int k = 0; k < 3; k++) { u += w[k] * q->v[k]->lm[0]; l += w[k] * q->v[k]->lm[1]; }
        lightAt(*q->s, u, l, c);
        v.r = c[0]; v.g = c[1]; v.b = c[2];
        f.v.push_back(v);
    }
}

static int pieceCount(const double *dims, int *n) {      // same as piece_count() in breakable.py
    double most = max(dims[0], max(dims[1], dims[2]));
    bool small = dims[0] * dims[1] * dims[2] < 500000 && most <= 130;
    for (int k = 0; k < 3; k++) n[k] = max(1, (int)(dims[k] / (small ? 18 : 32) + .5));
    return n[0] * n[1] * n[2];
}

static void breakBrush(int chunk, int b, int &id) {
    const DBrush &br = brushes[b];
    if (!(shaders[br.shader].contents & 1)) return;      // not solid: playerclip and so on
    vector<Plane> pl; bool textured = false;
    for (int i = 0; i < br.numSides; i++) {
        const DSide &s = sides[br.firstSide + i];
        const DPlane &p = planes[s.plane];
        V n{p.n[0], p.n[1], p.n[2]};
        if (!strstr(shaders[s.shader].name, "common/")) textured = true;
        bool twice = false;
        for (Plane &q : pl) if (dot(q.n, n) > .99999 && fabs(q.d - p.d) < .01) twice = true;
        if (!twice) pl.push_back({n, p.d});
    }
    if (!textured) return;
    vector<Poly> sidesOf(pl.size());
    V lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
    for (size_t i = 0; i < pl.size(); i++) {
        Poly w = bigPoly(pl[i]);
        for (size_t k = 0; k < pl.size() && !w.empty(); k++) if (k != i) w = clip(w, pl[k]);
        sidesOf[i] = w;
        for (V p : w) {
            lo = {min(lo.x, p.x), min(lo.y, p.y), min(lo.z, p.z)};
            hi = {max(hi.x, p.x), max(hi.y, p.y), max(hi.z, p.z)};
        }
    }
    double dims[3] = {hi.x - lo.x, hi.y - lo.y, hi.z - lo.z};
    if (dims[0] <= 0) return;
    int n[3]; pieceCount(dims, n);
    // always the same pieces for the same brush, wherever the rest of the map goes
    seed = (uint32_t)(int)(lo.x * 7 + lo.y * 131 + lo.z * 1031 + dims[0] * 17) * 2654435761u + 99;
    vector<V> pts;
    for (int x = 0; x < n[0]; x++) for (int y = 0; y < n[1]; y++) for (int z = 0; z < n[2]; z++) {
        const double J = .7;
        V p{lo.x + dims[0] * (x + .5 + (n[0] > 1 ? (rnd() - .5) * J : 0)) / n[0],
            lo.y + dims[1] * (y + .5 + (n[1] > 1 ? (rnd() - .5) * J : 0)) / n[1],
            lo.z + dims[2] * (z + .5 + (n[2] > 1 ? (rnd() - .5) * J : 0)) / n[2]};
        bool in = true;
        for (Plane &q : pl) if (dot(q.n, p) > q.d - 1) in = false;
        if (in) pts.push_back(p);
    }
    if (pts.empty()) pts.push_back((lo + hi) * .5);
    vector<int> made(pts.size(), -1);
    int first = (int)pieces.size();
    for (size_t i = 0; i < pts.size(); i++) {
        Piece c; c.chunk = chunk; c.brush = b;
        vector<pair<Plane, int>> cut;                    // plane, the neighbour behind it (-1: outside)
        for (Plane &q : pl) cut.push_back({q, -1});
        for (size_t k = 0; k < pts.size(); k++) if (k != i) {
            V d = pts[k] - pts[i]; double l = len(d);
            if (l > 140) continue;
            V u = d * (1 / l);
            cut.push_back({{u, dot(u, (pts[k] + pts[i]) * .5)}, (int)k});
        }
        for (size_t a = 0; a < cut.size(); a++) {
            Poly w = cut[a].second < 0 ? sidesOf[a] : bigPoly(cut[a].first);
            for (size_t k = 0; k < cut.size() && !w.empty(); k++) if (k != a) w = clip(w, cut[k].first);
            Poly tidy;
            for (V p : w) if (tidy.empty() || (len(p - tidy.back()) > .05 && len(p - tidy[0]) > .05)) tidy.push_back(p);
            if (tidy.size() < 3 || area(tidy) < .5) continue;
            Face f; f.p = tidy; f.pl = cut[a].first; f.other = cut[a].second;
            c.planes.push_back(f.pl);
            c.faces.push_back(f);
        }
        if (c.faces.size() < 4) continue;
        c.lo = {1e9, 1e9, 1e9}; c.hi = {-1e9, -1e9, -1e9};
        for (Face &f : c.faces) for (V p : f.p) {
            c.lo = {min(c.lo.x, p.x), min(c.lo.y, p.y), min(c.lo.z, p.z)};
            c.hi = {max(c.hi.x, p.x), max(c.hi.y, p.y), max(c.hi.z, p.z)};
            c.pts.push_back(p);
        }
        c.mid = middle(c.pts);
        c.id = id++;
        made[i] = (int)pieces.size();
        pieces.push_back(c);
    }
    for (int i = first; i < (int)pieces.size(); i++)
        for (Face &f : pieces[i].faces) {
            if (f.other < 0) { lookUp(f); continue; }
            f.other = made[f.other];
            if (f.other >= 0) { pieces[i].near.insert(f.other); pieces[f.other].near.insert(i); }
        }
}

// how far apart two pieces are (below 0: one is in the other). Good enough for boxy shapes.
static double gap(const Piece &a, const Piece &b) {
    double most = -1e9;
    for (int turn = 0; turn < 2; turn++) {
        const Piece &p = turn ? b : a, &q = turn ? a : b;
        for (const Plane &pl : p.planes) {
            double m = 1e9;
            for (V v : q.pts) m = min(m, dot(pl.n, v) - pl.d);
            most = max(most, m);
            if (most > .6) return most;
        }
    }
    return most;
}

// a curved surface as triangles
static void curve(const DSurf &s, vector<Vert> &out) {
    const int N = 4;
    for (int py = 0; py + 2 < s.ph; py += 2) for (int px = 0; px + 2 < s.pw; px += 2) {
        Vert g[N + 1][N + 1];
        for (int a = 0; a <= N; a++) for (int b = 0; b <= N; b++) {
            double u = (double)a / N, v = (double)b / N;
            double bu[3] = {(1 - u) * (1 - u), 2 * u * (1 - u), u * u}, bv[3] = {(1 - v) * (1 - v), 2 * v * (1 - v), v * v};
            Vert r{}; double lu = 0, lv = 0, c[3];
            for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) {
                const DVert &d = verts[s.firstVert + (py + k) * s.pw + px + i];
                double w = bu[i] * bv[k];
                r.p = r.p + V{d.p[0], d.p[1], d.p[2]} * w;
                r.s += d.st[0] * w; r.t += d.st[1] * w; lu += d.lm[0] * w; lv += d.lm[1] * w;
            }
            lightAt(s, lu, lv, c); r.r = c[0]; r.g = c[1]; r.b = c[2];
            g[a][b] = r;
        }
        for (int a = 0; a < N; a++) for (int b = 0; b < N; b++)
            for (Vert v : {g[a][b], g[a + 1][b], g[a + 1][b + 1], g[a][b], g[a + 1][b + 1], g[a][b + 1]}) out.push_back(v);
    }
}

// ------------------------------------------------------------ files
struct Out {
    Bytes d;
    template <class T> void put(T v) { d.insert(d.end(), (char *)&v, (char *)&v + sizeof v); }
    void align() { while (d.size() % 4) d.push_back(0); }
    void save(const string &path) {
        FILE *f = fopen(path.c_str(), "wb");
        if (!f || fwrite(d.data(), 1, d.size(), f) != d.size()) { perror(path.c_str()); exit(1); }
        fclose(f);
    }
};
static short unit(double v) { return (short)lround(v * 8); }
static void putVert(Out &o, const Vert &v, double s0, double t0) {
    o.put(unit(v.p.x)); o.put(unit(v.p.y)); o.put(unit(v.p.z));
    o.put((short)max(-32000., min(32000., round((v.s - s0) * 1024))));
    o.put((short)max(-32000., min(32000., round((v.t - t0) * 1024))));
    for (double c : {v.r, v.g, v.b}) o.put((unsigned char)max(0., min(255., c)));
    o.put((unsigned char)255);
    o.put((short)0);
}

int main(int argc, char **argv) {
    if (argc != 3) { fprintf(stderr, "usage: shatter MAP.bsp OUTPUT_FOLDER\n"); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END); bsp.resize(ftell(f)); rewind(f);
    if (fread(bsp.data(), 1, bsp.size(), f) != bsp.size()) return 1;
    fclose(f);
    string dir = string(argv[2]) + "/";
    int n, numModels, numEnt, numMarks = 0;
    shaders = lump<DShader>(1, &n); planes = lump<DPlane>(2, &n); models = lump<DModel>(7, &numModels);
    brushes = lump<DBrush>(8, &n); sides = lump<DSide>(9, &n); verts = lump<DVert>(10, &n);
    indexes = lump<int>(11, &n); surfs = lump<DSurf>(13, &n); lights = lump<unsigned char>(14, &n);
    const char *et = lump<char>(0, &numEnt);
    string ents(et, numEnt);
    vector<int> chunkModel;
    for (size_t a = 0; (a = ents.find('{', a)) != string::npos;) {
        size_t b = ents.find('}', a);
        string e = ents.substr(a, b - a); a = b;
        size_t m = e.find("\"model\" \"*");
        if (e.find("\"func_breakchunk\"") != string::npos && m != string::npos)
            chunkModel.push_back(atoi(e.c_str() + m + 10));
    }
    int num = (int)chunkModel.size();
    if (!num) { fprintf(stderr, "no func_breakchunk in this map\n"); return 1; }
    for (int i = 0; i < num; i++) if (chunkModel[i] != chunkModel[0] + i) { fprintf(stderr, "sections aren't in a row\n"); return 1; }

    vector<int> firstPiece;
    Out marks; vector<int> marksFirst;
    material("inside");
    for (int c = 0; c < num; c++) {
        const DModel &m = models[chunkModel[c]];
        firstPiece.push_back((int)pieces.size());
        marksFirst.push_back(numMarks);
        tris.clear();
        for (int i = m.firstSurf; i < m.firstSurf + m.numSurf; i++) {
            const DSurf &s = surfs[i];
            if (s.type != 1 && s.type != 3) continue;
            for (int k = 0; k + 2 < s.numIndexes; k += 3) {
                Tri t; t.s = &s;
                for (int j = 0; j < 3; j++) {
                    t.v[j] = &verts[s.firstVert + indexes[s.firstIndex + k + j]];
                    t.p[j] = {t.v[j]->p[0], t.v[j]->p[1], t.v[j]->p[2]};
                }
                t.n = cross(t.p[2] - t.p[0], t.p[1] - t.p[0]);
                double l = len(t.n);
                if (l < .01) continue;
                t.n = t.n * (1 / l);
                // (the sky, and things that say so, don't take marks)
                if (!(shaders[s.shader].surf & (0x4 | 0x10 | 0x20 | 0x80))) {
                    for (int j = 0; j < 3; j++) for (int q = 0; q < 3; q++) marks.put(t.v[j]->p[q]);
                    marks.put((float)t.n.x); marks.put((float)t.n.y); marks.put((float)t.n.z);
                    numMarks++;
                }
                if (s.type != 1) continue;
                V avg{t.v[0]->n[0], t.v[0]->n[1], t.v[0]->n[2]};
                if (dot(avg, t.n) < 0) t.n = t.n * -1;
                t.d = dot(t.n, t.p[0]);
                tris.push_back(t);
            }
        }
        int id = 0;
        for (int b = m.firstBrush; b < m.firstBrush + m.numBrush; b++) breakBrush(c, b, id);
        if (id > 255 || !id) { fprintf(stderr, "section %d has %d pieces\n", c, id); return 1; }
        // lamps, cables and so on: each loose part belongs to the piece it's on
        vector<vector<Vert>> parts; vector<vector<int>> partMat;
        for (int i = m.firstSurf; i < m.firstSurf + m.numSurf; i++) {
            const DSurf &s = surfs[i];
            vector<Vert> v;
            if (s.type == 2) curve(s, v);
            else if (s.type == 3) for (int k = 0; k < s.numIndexes; k++) {
                const DVert &d = verts[s.firstVert + indexes[s.firstIndex + k]];
                double cl[3] = {(double)d.c[0], (double)d.c[1], (double)d.c[2]};
                double mx = max(cl[0], max(cl[1], cl[2])) * 4, sc = mx > 255 ? 4 * 255 / mx : 4;
                v.push_back({{d.p[0], d.p[1], d.p[2]}, d.st[0], d.st[1], cl[0] * sc, cl[1] * sc, cl[2] * sc});
            } else continue;
            int mat = material(shaderName(s));
            // join triangles that share a corner
            for (size_t k = 0; k + 2 < v.size(); k += 3) {
                int home = -1;
                for (size_t p = 0; p < parts.size(); p++) {
                    if (partMat[p].empty()) continue;
                    bool touch = false;
                    for (Vert &a : parts[p]) for (int j = 0; j < 3; j++) if (len(a.p - v[k + j].p) < 1) touch = true;
                    if (!touch) continue;
                    if (home < 0) { home = (int)p; continue; }
                    parts[home].insert(parts[home].end(), parts[p].begin(), parts[p].end());
                    partMat[home].insert(partMat[home].end(), partMat[p].begin(), partMat[p].end());
                    parts[p].clear(); partMat[p].clear();
                }
                if (home < 0) { home = (int)parts.size(); parts.push_back({}); partMat.push_back({}); }
                for (int j = 0; j < 3; j++) parts[home].push_back(v[k + j]);
                partMat[home].push_back(mat);
            }
        }
        for (size_t p = 0; p < parts.size(); p++) {
            int best = -1; double bd = 1e18;
            for (int i = firstPiece[c]; i < (int)pieces.size(); i++) for (Vert &v : parts[p]) {
                Piece &q = pieces[i];
                V d{max(max(q.lo.x - v.p.x, v.p.x - q.hi.x), 0.), max(max(q.lo.y - v.p.y, v.p.y - q.hi.y), 0.),
                    max(max(q.lo.z - v.p.z, v.p.z - q.hi.z), 0.)};
                double l = dot(d, d) + len(v.p - q.mid) * .01;
                if (l < bd) { bd = l; best = i; }
            }
            if (best < 0) continue;
            pieces[best].extra.insert(pieces[best].extra.end(), parts[p].begin(), parts[p].end());
            pieces[best].extraMat.insert(pieces[best].extraMat.end(), partMat[p].begin(), partMat[p].end());
        }
    }
    int total = (int)pieces.size();

    // which pieces of different brushes touch
    map<tuple<int, int, int>, vector<int>> grid;
    auto cells = [&](const Piece &p, auto fn) {
        const double G = 64;
        for (int x = (int)floor((p.lo.x - 1) / G); x <= (int)floor((p.hi.x + 1) / G); x++)
            for (int y = (int)floor((p.lo.y - 1) / G); y <= (int)floor((p.hi.y + 1) / G); y++)
                for (int z = (int)floor((p.lo.z - 1) / G); z <= (int)floor((p.hi.z + 1) / G); z++) fn(make_tuple(x, y, z));
    };
    for (int i = 0; i < total; i++) cells(pieces[i], [&](tuple<int, int, int> k) { grid[k].push_back(i); });
    for (int i = 0; i < total; i++) {
        Piece &a = pieces[i];
        set<int> others;
        cells(a, [&](tuple<int, int, int> k) { for (int o : grid[k]) if (o > i && pieces[o].brush != a.brush) others.insert(o); });
        for (int o : others) {
            Piece &b = pieces[o];
            if (b.lo.x > a.hi.x + .5 || b.hi.x < a.lo.x - .5 || b.lo.y > a.hi.y + .5 || b.hi.y < a.lo.y - .5
                || b.lo.z > a.hi.z + .5 || b.hi.z < a.lo.z - .5) continue;
            if (gap(a, b) < .5) { a.near.insert(o); b.near.insert(i); }
        }
    }
    // a hidden side shows when one of the pieces against it is gone
    for (Piece &p : pieces) for (Face &fc : p.faces) {
        if (fc.other >= 0 || fc.mat >= 0) continue;
        for (int o : p.near) {
            if (pieces[o].brush == p.brush) continue;
            bool front = false;
            for (V v : pieces[o].pts) if (dot(v, fc.pl.n) - fc.pl.d > .5) front = true;
            if (!front) continue;
            Poly w = fc.p;                               // does it cover (part of) this side?
            for (const Plane &q : pieces[o].planes) if (dot(q.n, fc.pl.n) > -.9 && !w.empty()) w = clip(w, {q.n, q.d + .3});
            if (!w.empty() && area(w) > 2) fc.covers.push_back(o);
        }
    }

    // the light inside: like the nearest outside of the same piece, else of its neighbours
    vector<char> known(total, 0);
    for (int i = 0; i < total; i++) {
        V s{0, 0, 0}; int k = 0;
        for (Face &fc : pieces[i].faces) for (Vert &v : fc.v) { s = s + V{v.r, v.g, v.b}; k++; }
        if (k) { pieces[i].light = s * (1. / k); known[i] = 1; }
    }
    for (bool more = true; more;) {
        more = false;
        vector<char> next = known;
        for (int i = 0; i < total; i++) if (!known[i]) {
            V s{0, 0, 0}; int k = 0;
            for (int o : pieces[i].near) if (known[o]) { s = s + pieces[o].light; k++; }
            if (k) { pieces[i].light = s * (.95 / k); next[i] = 1; more = true; }
        }
        known = next;
    }
    for (int i = 0; i < total; i++) {
        if (!known[i]) pieces[i].light = {60, 60, 60};
        V &l = pieces[i].light;
        double m = max(l.x, max(l.y, l.z));
        if (m < 40) l = l + V{40 - m, 40 - m, 40 - m};
    }

    // parts of a section that don't touch each other (in that section), and islands
    vector<int> up(total), island(total);
    auto root = [&](int a) { while (up[a] != a) a = up[a] = up[up[a]]; return a; };
    iota(up.begin(), up.end(), 0);
    for (int i = 0; i < total; i++) for (int o : pieces[i].near) up[root(i)] = root(o);
    map<int, int> islandSize;
    for (int i = 0; i < total; i++) { island[i] = root(i); islandSize[island[i]]++; }
    iota(up.begin(), up.end(), 0);
    for (int i = 0; i < total; i++) for (int o : pieces[i].near) if (pieces[o].chunk == pieces[i].chunk) up[root(i)] = root(o);

    Out index, comps, links;
    int numComps = 0, numLinks = 0, maxCol = 0, maxVis = 0; size_t sumCol = 0, sumVis = 0;
    vector<Out> col(num), vis(num);
    vector<array<int, 4>> head;
    for (int c = 0; c < num; c++) {
        int a = firstPiece[c], b = c + 1 < num ? firstPiece[c + 1] : total;
        map<int, int> ids; vector<int> size, isl;
        for (int i = a; i < b; i++) {
            int r = root(i);
            if (!ids.count(r)) { int k = (int)ids.size(); ids[r] = k; size.push_back(0); isl.push_back(islandSize[island[i]]); }
            pieces[i].comp = ids[r]; size[ids[r]]++;
        }
        head.push_back({numComps, (int)size.size(), 0, 0});
        for (size_t k = 0; k < size.size(); k++) { comps.put(size[k]); comps.put(isl[k]); }
        numComps += (int)size.size();
    }
    auto code = [&](int i) { return (unsigned short)(pieces[i].chunk << 8 | pieces[i].id); };
    for (int c = 0; c < num; c++) {
        int a = firstPiece[c], b = c + 1 < num ? firstPiece[c + 1] : total;
        head[c][2] = numLinks;
        Out planesO, nearO, polysO, coversO, vertsO, piecesO;
        int np = 0, nn = 0, npoly = 0, nc = 0, nv = 0;
        for (int i = a; i < b; i++) {
            Piece &p = pieces[i];
            piecesO.put(unit(p.lo.x)); piecesO.put(unit(p.lo.y)); piecesO.put(unit(p.lo.z));
            piecesO.put(unit(p.hi.x)); piecesO.put(unit(p.hi.y)); piecesO.put(unit(p.hi.z));
            piecesO.put((unsigned short)np); piecesO.put((unsigned short)p.planes.size());
            piecesO.put((unsigned short)nn); piecesO.put((unsigned short)p.near.size());
            for (Plane &q : p.planes) { planesO.put((float)q.n.x); planesO.put((float)q.n.y); planesO.put((float)q.n.z); planesO.put((float)q.d); np++; }
            for (int o : p.near) {
                nearO.put(code(o)); nn++;
                if (pieces[o].chunk != c) { links.put((short)p.id); links.put((short)p.comp); links.put(code(o)); links.put((short)pieces[o].comp); numLinks++; }
            }
            auto poly = [&](const vector<Vert> &v, int mat, const vector<int> &cov, int shared = 0) {
                if (v.size() < 3) return;
                double s0 = 1e9, t0 = 1e9;
                for (const Vert &q : v) { s0 = min(s0, q.s); t0 = min(t0, q.t); }
                polysO.put((unsigned short)nv); polysO.put((unsigned short)nc);
                polysO.put((unsigned short)mat); polysO.put((unsigned char)min<size_t>(v.size(), 10));
                polysO.put((unsigned char)min<size_t>(cov.size(), 255)); polysO.put((unsigned char)p.id);
                polysO.put((unsigned char)shared);
                polysO.put((short)0);             // (in the game every struct is a multiple of 4 bytes)
                for (size_t k = 0; k < v.size() && k < 10; k++) { putVert(vertsO, v[k], floor(s0), floor(t0)); nv++; }
                for (size_t k = 0; k < cov.size() && k < 255; k++) { coversO.put(code(cov[k])); nc++; }
                npoly++;
            };
            for (Face &fc : p.faces) {
                if (fc.mat >= 0) { poly(fc.v, fc.mat, {}); continue; }
                if (fc.other >= 0 && fc.other < i) continue;   // the other piece has it already
                // the inside: a texture straight on, whichever way the side faces most
                vector<Vert> v;
                double ax = fabs(fc.pl.n.x), ay = fabs(fc.pl.n.y), az = fabs(fc.pl.n.z);
                double shade = az > ax && az > ay ? (fc.pl.n.z > 0 ? .8 : .55) : ax > ay ? .7 : .62;
                V l = p.light;
                if (fc.other >= 0) l = (l + pieces[fc.other].light) * .5;
                for (V q : fc.p) {
                    double s = ax >= ay && ax >= az ? q.y : q.x, t = az > ax && az > ay ? q.y : q.z;
                    v.push_back({q, s / 64, t / 64, l.x * shade, l.y * shade, l.z * shade});
                }
                poly(v, 0, fc.other >= 0 ? vector<int>{fc.other} : fc.covers, fc.other >= 0);
            }
            for (size_t k = 0; k < p.extraMat.size(); k++)
                poly({p.extra[k * 3], p.extra[k * 3 + 1], p.extra[k * 3 + 2]}, p.extraMat[k], {});
        }
        head[c][3] = numLinks - head[c][2];
        if (nv > 65535 || nc > 65535 || np > 65535 || nn > 65535) { fprintf(stderr, "section %d is too big\n", c); return 1; }
        nearO.align(); coversO.align(); piecesO.align(); polysO.align(); vertsO.align();
        Out &o = col[c];
        o.put(b - a); o.put(np); o.put(nn); o.put(0);
        for (Out *q : {&piecesO, &planesO, &nearO}) o.d.insert(o.d.end(), q->d.begin(), q->d.end());
        Out &w = vis[c];
        w.put(npoly); w.put(nv); w.put(nc); w.put(0);
        for (Out *q : {&polysO, &coversO, &vertsO}) w.d.insert(w.d.end(), q->d.begin(), q->d.end());
        maxCol = max(maxCol, (int)o.d.size()); maxVis = max(maxVis, (int)w.d.size());
        sumCol += o.d.size(); sumVis += w.d.size();
        char name[32];
        snprintf(name, sizeof name, "%03d.col", c); o.save(dir + name);
        snprintf(name, sizeof name, "%03d.vis", c); w.save(dir + name);
    }
    index.put(0x314b5242);        // "BRK1"
    index.put(num); index.put(chunkModel[0]); index.put(numComps); index.put(numLinks); index.put(numMarks);
    index.put((int)names.size()); index.put(total);
    for (int c = 0; c < num; c++) {
        const DModel &m = models[chunkModel[c]];
        for (int k = 0; k < 3; k++) index.put(m.mins[k]);
        for (int k = 0; k < 3; k++) index.put(m.maxs[k]);
        index.put((c + 1 < num ? firstPiece[c + 1] : total) - firstPiece[c]);
        for (int k = 0; k < 4; k++) index.put(head[c][k]);
        index.put(marksFirst[c]); index.put((c + 1 < num ? marksFirst[c + 1] : numMarks) - marksFirst[c]);
        index.put((int)col[c].d.size()); index.put((int)vis[c].d.size());
    }
    index.d.insert(index.d.end(), comps.d.begin(), comps.d.end());
    index.d.insert(index.d.end(), links.d.begin(), links.d.end());
    index.save(dir + "index.dat"); marks.save(dir + "marks.dat");
    FILE *nf = fopen((dir + "names.txt").c_str(), "w");
    for (string &s : names) fprintf(nf, "%s\n", s.c_str());
    fclose(nf);
    vector<int> big;
    for (auto &k : islandSize) big.push_back(k.second);
    sort(big.rbegin(), big.rend());
    printf("shatter: %d sections, %d pieces, %d textures; %d links, %d parts, %d mark triangles\n", num, total, (int)names.size(), numLinks, numComps, numMarks);
    printf("shatter: collision %d KB (most %d), looks %d KB (most %d); islands:", (int)(sumCol >> 10), maxCol, (int)(sumVis >> 10), maxVis);
    for (size_t i = 0; i < big.size() && i < 24; i++) printf(" %d", big[i]);
    printf(" (%d)\n", (int)big.size());
}
