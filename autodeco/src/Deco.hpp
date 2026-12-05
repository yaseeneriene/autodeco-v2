#pragma once
// ---------------------------------------------------------------------------
//  Deco.hpp - the decoration engine.
//  Pure C++ (no Geometry Dash / cocos dependency) so the exact same code drives
//  the live preview in the popup AND the objects that get placed in the level.
//
//  Everything is built from ONE decoration shape (a soft dot by default) that is
//  stretched / rotated / tinted. All colours are ADDITIVE ("blending") colour
//  channels, which is how most glow work in Geometry Dash is done: soft layers
//  stack into light instead of muddy overlap.
// ---------------------------------------------------------------------------
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace deco {

constexpr float U  = 30.f;                 // one grid cell in editor units
constexpr float PI = 3.14159265358979f;

// z-layers (values of object key 24). Everything stays BEHIND the player layer
// so gameplay readability is never affected.
enum Z : int { B4 = -3, B3 = -1, B2 = 1, B1 = 3 };

// rgb 0..255, a = opacity 0..1. blend=true -> additive "glow" channel, false -> solid opaque colour.
struct Rgba  { float r, g, b, a; bool blend = true; };
// What a piece is made of. Everything except K_DOT is a REAL game object (block / spike) placed with
// the "No Touch" flag (object key 121) so it is pure decoration and can never hurt or block the player.
enum Kind : int { K_DOT = 0, K_BLOCK = 1, K_SPIKE = 2, K_MINI = 3 };
struct Piece { float x, y, w, h, rot; int col, z, zo; int kind = K_DOT; };  // w across, h along "up", rot clockwise deg

struct Params {
    float    density = 1.f;                // 0.2 .. 2
    float    size    = 1.f;                // 0.6 .. 1.6
    float    hue     = 0.f;                // 0 .. 360
    uint32_t seed    = 1;
    size_t   cap     = 6000;               // hard cap on generated pieces
};

struct Result {
    std::vector<Rgba>  palette;
    std::vector<Piece> pieces;
    bool capped = false;
};

// ---------------------------------------------------------------- grid ------
class Grid {
public:
    void add(int x, int y) {
        if (!m_set.insert(key(x, y)).second) return;
        m_list.push_back({x, y});
        if (m_list.size() == 1) { minX = maxX = x; minY = maxY = y; }
        minX = std::min(minX, x); maxX = std::max(maxX, x);
        minY = std::min(minY, y); maxY = std::max(maxY, y);
    }
    bool   has(int x, int y) const { return m_set.count(key(x, y)) > 0; }
    bool   empty() const { return m_list.empty(); }
    size_t size()  const { return m_list.size(); }
    const std::vector<std::pair<int,int>>& list() const { return m_list; }
    int minX = 0, maxX = 0, minY = 0, maxY = 0;
private:
    static int64_t key(int x, int y) { return (int64_t(x) << 32) ^ int64_t(uint32_t(y)); }
    std::unordered_set<int64_t> m_set;
    std::vector<std::pair<int,int>> m_list;
};

// A merged run of exposed block faces. dir: 0 top, 1 bottom, 2 left, 3 right.
// horizontal (dir<2):  x from a..b at y = c.   vertical: y from a..b at x = c.
struct Run { float a, b, c; int dir; };

inline std::vector<Run> computeRuns(const Grid& g) {
    std::map<int, std::vector<int>> top, bot, lef, rig;
    for (auto& p : g.list()) {
        int x = p.first, y = p.second;
        if (!g.has(x, y + 1)) top[y].push_back(x);
        if (!g.has(x, y - 1)) bot[y].push_back(x);
        if (!g.has(x - 1, y)) lef[x].push_back(y);
        if (!g.has(x + 1, y)) rig[x].push_back(y);
    }
    std::vector<Run> runs;
    auto merge = [&](std::map<int, std::vector<int>>& m, int dir) {
        for (auto& kv : m) {
            auto& v = kv.second;
            std::sort(v.begin(), v.end());
            size_t i = 0;
            while (i < v.size()) {
                size_t j = i;
                while (j + 1 < v.size() && v[j + 1] == v[j] + 1) ++j;
                float a = v[i] * U, b = (v[j] + 1) * U, c = 0;
                int k = kv.first;
                if (dir == 0) c = (k + 1) * U;
                else if (dir == 1) c = k * U;
                else if (dir == 2) c = k * U;
                else c = (k + 1) * U;
                runs.push_back({a, b, c, dir});
                i = j + 1;
            }
        }
    };
    merge(top, 0); merge(bot, 1); merge(lef, 2); merge(rig, 3);
    return runs;
}

inline void normalOf(int dir, float& nx, float& ny) {
    switch (dir) {
        case 0: nx = 0;  ny = 1;  break;
        case 1: nx = 0;  ny = -1; break;
        case 2: nx = -1; ny = 0;  break;
        default: nx = 1; ny = 0;  break;
    }
}
inline float rad(float deg) { return deg * PI / 180.f; }

// ------------------------------------------------------------- context ------
struct Ctx {
    const Grid&   g;
    const Params& p;
    std::mt19937  rng;
    Result        out;
    std::vector<Run> runs;
    float S, D;                              // size & density multipliers
    float bx0, by0, bx1, by1;                // structure bounds (units)

    Ctx(const Grid& grid, const Params& prm) : g(grid), p(prm), rng(prm.seed), S(prm.size), D(prm.density) {
        runs = computeRuns(g);
        bx0 = g.minX * U; bx1 = (g.maxX + 1) * U;
        by0 = g.minY * U; by1 = (g.maxY + 1) * U;
    }

    float rnd() { return std::uniform_real_distribution<float>(0.f, 1.f)(rng); }
    float rr(float a, float b) { return a + (b - a) * rnd(); }
    bool  chance(float pr) { return rnd() < pr; }
    int   pick(int n) { return std::min(n - 1, int(rnd() * n)); }

    void addK(int kind, float x, float y, float w, float h, float rot, int col, int z, int zo) {
        if (out.pieces.size() >= p.cap) { out.capped = true; return; }
        if (w < 0.8f || h < 0.8f) return;
        rot = std::fmod(rot, 360.f); if (rot < 0) rot += 360.f;
        out.pieces.push_back({x, y, w, h, rot, col, z, zo, kind});
    }
    void add(float x, float y, float w, float h, float rot, int col, int z, int zo = 0) {
        addK(K_DOT, x, y, w, h, rot, col, z, zo);
    }
    // a real block object, centred at x,y, w x h units
    void blk(float x, float y, float w, float h, float rot, int col, int z, int zo) {
        addK(K_BLOCK, x, y, w, h, rot, col, z, zo);
    }
    // a real spike object standing on base point (bx,by), pointing theta degrees clockwise from up
    void spike(float bx, float by, float theta, float w, float h, int col, int z, int zo, bool mini = false) {
        addK(mini ? K_MINI : K_SPIKE, bx + std::sin(rad(theta)) * h * .5f, by + std::cos(rad(theta)) * h * .5f,
             w, h, theta, col, z, zo);
    }
    // a "thorn": solid dark spike with a glowing coloured outline copy on top
    void thorn(float bx, float by, float theta, float w, float h, int dark, int line, int zo = 0, bool mini = false) {
        spike(bx, by, theta, w, h, dark, B2, 10 + zo, mini);
        spike(bx, by, theta, w * .86f, h * .9f, line, B1, 11 + zo, mini);
    }
    void dot(float x, float y, float d, int col, int z, int zo = 0) { add(x, y, d, d, 0, col, z, zo); }
    void hline(float x0, float x1, float y, float t, int col, int z, int zo = 0) {
        add((x0 + x1) * .5f, y, t, x1 - x0, 90.f, col, z, zo);
    }
    void vline(float x, float y0, float y1, float t, int col, int z, int zo = 0) {
        add(x, (y0 + y1) * .5f, t, y1 - y0, 0.f, col, z, zo);
    }
    // capsule from point to point
    void line(float x0, float y0, float x1, float y1, float t, int col, int z, int zo = 0) {
        float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.8f) return;
        add((x0 + x1) * .5f, (y0 + y1) * .5f, t, len, std::atan2(dx, dy) * 180.f / PI, col, z, zo);
    }
    // shaft anchored at its base, pointing theta degrees clockwise from "up"
    void ray(float bx, float by, float theta, float w, float h, int col, int z, int zo = 0) {
        add(bx + std::sin(rad(theta)) * h * .5f, by + std::cos(rad(theta)) * h * .5f, w, h, theta, col, z, zo);
    }
    // 4-point sparkle (two crossed lens shapes + hot centre + optional bloom)
    void spark(float x, float y, float len, float th, float rot, int col, int glow, int z, int zo = 0) {
        add(x, y, th, len, rot, col, z, zo + 1);
        add(x, y, th, len, rot + 90.f, col, z, zo + 1);
        dot(x, y, th * 2.4f, col, z, zo + 2);
        if (glow >= 0) dot(x, y, len * 1.0f, glow, B3, zo);
    }
    bool solidAt(float x, float y) const { return g.has(int(std::floor(x / U)), int(std::floor(y / U))); }
    bool clearAt(float x, float y, float r) const {
        return !solidAt(x, y) && !solidAt(x + r, y) && !solidAt(x - r, y) && !solidAt(x, y + r) && !solidAt(x, y - r);
    }
    bool nearStructure(float x, float y, int cr) const {
        int cx = int(std::floor(x / U)), cy = int(std::floor(y / U));
        for (int dx = -cr; dx <= cr; ++dx)
            for (int dy = -cr; dy <= cr; ++dy)
                if (g.has(cx + dx, cy + dy)) return true;
        return false;
    }
};


// helpers shared by the generators -------------------------------------------------
inline void cellsOf(Ctx& c, std::vector<std::pair<int,int>>& out) { out = c.g.list(); }

// =====================================================================
//  1. NEON TILES - every block becomes a dark tile with a glowing neon frame,
//     magenta cores, bloom rings and light-tube edges with antenna spikes
//     palette: 0 panel(solid) 1 neon 2 bloom 3 magenta 4 white
// =====================================================================
inline void genNeonTiles(Ctx& c) {
    const float S = c.S;
    for (auto& p : c.g.list()) {
        float cx = (p.first + .5f) * U, cy = (p.second + .5f) * U;
        c.blk(cx, cy, .86f * U, .86f * U, 0, 0, B1, 2);
        c.blk(cx, cy, .86f * U, .86f * U, 0, 1, B1, 3);
        c.blk(cx, cy, 1.14f * U, 1.14f * U, 0, 2, B3, 0);
        float r = c.rnd();
        if (r < .24f * c.D)       { c.blk(cx, cy, .40f * U, .40f * U, 45, 3, B1, 4); c.blk(cx, cy, .16f * U, .16f * U, 45, 4, B1, 5); }
        else if (r < .46f * c.D)  c.blk(cx, cy, .20f * U, .20f * U, 45, 4, B1, 5);
    }
    for (auto& r : c.runs) {
        float len = r.b - r.a, nx, ny; bool horiz = r.dir < 2;
        normalOf(r.dir, nx, ny);
        auto seg = [&](float t, float ext, int col, int z, int zo, float off) {
            if (horiz) c.hline(r.a - ext, r.b + ext, r.c + ny * off, t, col, z, zo);
            else       c.vline(r.c + nx * off, r.a - ext, r.b + ext, t, col, z, zo);
        };
        seg(22 * S, 8 * S, 2, B3, 1, 3 * S);
        seg(3.4f * S, 2 * S, 4, B1, 6, 1);
        for (int e = 0; e < 2; ++e) {
            float s = e ? r.b : r.a;
            float px = horiz ? s : r.c, py = horiz ? r.c : s;
            c.blk(px, py, 9 * S, 9 * S, 45, 4, B1, 7);
            c.dot(px, py, 34 * S, 2, B3, 1);
        }
        if (r.dir == 0) {                         // antenna spikes + dashes
            int n = int(len / U + .5f);
            for (int i = 0; i < n; ++i) {
                float x = r.a + U * i + 15;
                if (c.chance(.55f * c.D)) c.thorn(x, r.c, 0, 8 * S, c.rr(12, 30) * S, 0, 1, 0, true);
                if (c.chance(.30f * c.D)) c.hline(x - 12, x + 12, r.c + 9 * S, 2.6f * S, 3, B1, 6);
            }
        }
    }
}

// =====================================================================
//  2. THORN CROWN - dense rows of dark spikes with glowing violet edges,
//     fanned and staggered; hanging fangs below, thorns on the sides
//     palette: 0 obsidian(solid) 1 violet edge 2 violet glow 3 hot pink 4 pale
// =====================================================================
inline void genThorns(Ctx& c) {
    const float S = c.S;
    for (auto& r : c.runs) {
        float len = r.b - r.a, nx, ny, mid = (r.a + r.b) * .5f;
        normalOf(r.dir, nx, ny); bool horiz = r.dir < 2;
        // base bar the thorns grow from
        if (horiz) {
            c.blk(mid, r.c + ny * 3 * S, len, 7 * S, 0, 0, B1, 8);
            c.hline(r.a, r.b, r.c + ny * 6.5f * S, 2.4f * S, 1, B1, 9);
            c.hline(r.a - 6, r.b + 6, r.c + ny * 8 * S, 16 * S, 2, B3, 0);
        } else {
            c.blk(r.c + nx * 3 * S, mid, 7 * S, len, 0, 0, B1, 8);
            c.vline(r.c + nx * 6.5f * S, r.a, r.b, 2.4f * S, 1, B1, 9);
            c.vline(r.c + nx * 8 * S, r.a - 6, r.b + 6, 16 * S, 2, B3, 0);
        }
        int n = int(len / U + .5f);
        float baseAng = std::atan2(nx, ny) * 180.f / PI;       // outward direction
        for (int i = 0; i < n; ++i) {
            float s0 = r.a + U * i;
            for (int k = 0; k < 2; ++k) {                      // two thorns per cell, staggered
                float s = s0 + (k ? 22.f : 8.f) + c.rr(-2, 2);
                bool big = (k == 0) ^ (i % 2 == 1);
                float h = (big ? c.rr(26, 44) : c.rr(13, 24)) * S * (r.dir == 0 ? 1.f : (r.dir == 1 ? .8f : .7f));
                float w = (big ? c.rr(13, 17) : c.rr(9, 12)) * S;
                float t = (s - mid) / std::max(len * .5f, 15.f);        // -1..1 along the run -> fan outwards
                float fan = std::clamp(t, -1.f, 1.f) * 9.f + c.rr(-5, 5);
                if (!horiz) fan = c.rr(-12, 12);
                float bx = horiz ? s : r.c + nx * 4 * S, by = horiz ? r.c + ny * 4 * S : s;
                if (!c.chance(std::min(1.f, .9f * c.D))) continue;
                c.thorn(bx, by, baseAng + fan, w, h, 0, big ? 1 : 2, k + i % 3);
                if (big && c.chance(.5f * c.D)) {
                    float ang = rad(baseAng + fan);
                    c.dot(bx + std::sin(ang) * h, by + std::cos(ang) * h, 5 * S, 3, B1, 14);
                    c.dot(bx + std::sin(ang) * h, by + std::cos(ang) * h, 18 * S, 2, B3, 2);
                }
            }
        }
    }
    for (auto& p : c.g.list()) {                         // faint dark rune inset on ~1/3 of the blocks
        if (!c.chance(.3f * c.D)) continue;
        float cx = (p.first + .5f) * U, cy = (p.second + .5f) * U;
        c.blk(cx, cy, .62f * U, .62f * U, 45, 0, B1, 3);
        c.blk(cx, cy, .62f * U, .62f * U, 45, 1, B1, 4);
        c.dot(cx, cy, 6 * S, 3, B1, 5);
    }
}

// =====================================================================
//  3. FORTRESS PLATES - nested steel plates, gold inlay, rivets, crenellated
//     battlements on top, pillars on the sides, hanging gold fangs below
//     palette: 0 steel dark(solid) 1 steel mid(solid) 2 gold 3 gold glow 4 rivet
// =====================================================================
inline void genFortress(Ctx& c) {
    const float S = c.S;
    for (auto& p : c.g.list()) {
        float cx = (p.first + .5f) * U, cy = (p.second + .5f) * U;
        c.blk(cx, cy, .95f * U, .95f * U, 0, 1, B1, 2);
        c.blk(cx, cy, .70f * U, .70f * U, 0, 0, B1, 3);
        c.blk(cx, cy, .36f * U, .36f * U, 45, 1, B1, 4);
        if (c.chance(.75f)) c.blk(cx, cy, .70f * U, .70f * U, 0, 2, B1, 5);
        if (c.chance(.5f * c.D)) c.blk(cx, cy, .16f * U, .16f * U, 45, 2, B1, 6);
        for (int sx = -1; sx <= 1; sx += 2)
            for (int sy = -1; sy <= 1; sy += 2)
                if (c.chance(.55f)) c.blk(cx + sx * .385f * U, cy + sy * .385f * U, .09f * U, .09f * U, 45, 4, B1, 7);
    }
    for (auto& r : c.runs) {
        float len = r.b - r.a, nx, ny, mid = (r.a + r.b) * .5f;
        normalOf(r.dir, nx, ny);
        int n = int(len / U + .5f);
        if (r.dir == 0) {
            c.blk(mid, r.c + 4 * S, len + 8 * S, 8 * S, 0, 1, B1, 8);
            c.hline(r.a - 4, r.b + 4, r.c + 8.5f * S, 2.2f * S, 2, B1, 9);
            for (int i = 0; i < n; ++i) {                          // merlons
                float x = r.a + U * i + 15;
                c.blk(x, r.c + 17 * S, 15 * S, 16 * S, 0, 0, B1, 8);
                c.blk(x, r.c + 17 * S, 15 * S, 16 * S, 0, 2, B1, 9);
                if (i % 3 == 1) c.thorn(x, r.c + 25 * S, 0, 8 * S, c.rr(12, 20) * S, 0, 2, 0, true);
                c.dot(x, r.c + 12 * S, 30 * S, 3, B3, 0);
            }
        } else if (r.dir == 1) {
            c.blk(mid, r.c - 4 * S, len + 6 * S, 7 * S, 0, 1, B1, 8);
            for (int i = 0; i < n; ++i)
                if (c.chance(.8f)) c.thorn(r.a + U * i + 15, r.c - 6 * S, 180, 9 * S, c.rr(10, 22) * S, 0, 2, 0, true);
        } else {
            c.blk(r.c + nx * 5 * S, mid, 9 * S, len + 4, 0, 1, B1, 8);
            c.vline(r.c + nx * 10 * S, r.a, r.b, 2.2f * S, 2, B1, 9);
            for (int i = 0; i < n; ++i) {
                float y = r.a + U * i + 15;
                c.blk(r.c + nx * 5 * S, y, 6 * S, 6 * S, 45, 4, B1, 10);
                c.dot(r.c + nx * 10 * S, y, 24 * S, 3, B3, 0);
            }
        }
    }
}

// =====================================================================
//  4. CRYSTAL SPIRES - towering spike clusters, icicles, faceted insets
//     palette: 0 deep(solid) 1 ice 2 blue 3 white 4 glow
// =====================================================================
inline void genSpires(Ctx& c) {
    const float S = c.S;
    for (auto& r : c.runs) {
        float len = r.b - r.a, nx, ny, mid = (r.a + r.b) * .5f;
        normalOf(r.dir, nx, ny); bool horiz = r.dir < 2;
        float baseAng = std::atan2(nx, ny) * 180.f / PI;
        if (horiz) { c.blk(mid, r.c + ny * 3 * S, len + 4, 6 * S, 0, 0, B1, 8); c.hline(r.a, r.b, r.c + ny * 6.2f * S, 2.2f * S, 1, B1, 9); }
        else       { c.blk(r.c + nx * 3 * S, mid, 6 * S, len + 4, 0, 0, B1, 8); c.vline(r.c + nx * 6.2f * S, r.a, r.b, 2.2f * S, 1, B1, 9); }
        float s = r.a + 6;
        while (s < r.b - 4) {
            bool tall = c.chance(.38f) && r.dir != 2 && r.dir != 3;
            float bx = horiz ? s : r.c + nx * 4 * S, by = horiz ? r.c + ny * 4 * S : s;
            float k = (r.dir == 0 ? 1.f : (r.dir == 1 ? .75f : .6f));
            if (tall) {
                float H = c.rr(52, 88) * S * k, Wd = c.rr(15, 20) * S, a = c.rr(-9, 9);
                c.thorn(bx, by, baseAng + a, Wd, H, 0, 1, 0);
                c.thorn(bx - 9 * S, by, baseAng - c.rr(10, 18), Wd * .7f, H * .58f, 0, 2, 1);
                c.thorn(bx + 9 * S, by, baseAng + c.rr(10, 18), Wd * .7f, H * .5f, 0, 2, 2);
                float ang = rad(baseAng + a);
                c.ray(bx, by, baseAng + a, 2.6f * S, H * .75f, 3, B1, 15);              // bright core
                c.dot(bx + std::sin(ang) * H, by + std::cos(ang) * H, 6 * S, 3, B1, 16);
                c.dot(bx + std::sin(ang) * H * .5f, by + std::cos(ang) * H * .5f, 32 * S, 4, B3, 0);
                s += c.rr(26, 40);
            } else {
                float H = c.rr(14, 34) * S * k;
                c.thorn(bx, by, baseAng + c.rr(-24, 24), c.rr(8, 13) * S, H, 0, c.chance(.5f) ? 1 : 2, 3, true);
                s += c.rr(10, 17);
            }
        }
    }
    for (auto& p : c.g.list()) {                          // faceted inset on some blocks
        if (!c.chance(.4f * c.D)) continue;
        float cx = (p.first + .5f) * U, cy = (p.second + .5f) * U;
        c.blk(cx, cy, .70f * U, .70f * U, 45, 0, B1, 3);
        c.blk(cx, cy, .70f * U, .70f * U, 45, 2, B1, 4);
        c.blk(cx, cy, .28f * U, .28f * U, 45, 1, B1, 5);
    }
    int sp = int(c.g.size() * .7f * c.D) + 3;                 // frost glints
    for (int i = 0; i < sp; ++i) {
        float x = c.rr(c.bx0 - 60, c.bx1 + 60), y = c.rr(c.by0 - 50, c.by1 + 130);
        if (c.clearAt(x, y, 14) && c.nearStructure(x, y, 3)) c.spark(x, y, c.rr(12, 28) * S, 2.4f * S, 0, 3, 4, B2, 20);
    }
}

// =====================================================================
//  5. GILDED TRIM - gold rails, rhombus gems, mini-spike filigree, chandelier
//     pendants and framed panels on a checkerboard of blocks
//     palette: 0 black-gold(solid) 1 gold 2 pale gold 3 amber glow 4 rose
// =====================================================================
inline void genGilded(Ctx& c) {
    const float S = c.S;
    for (auto& p : c.g.list()) {
        float cx = (p.first + .5f) * U, cy = (p.second + .5f) * U;
        if (((p.first + p.second) & 1) == 0) {
            c.blk(cx, cy, .82f * U, .82f * U, 0, 0, B1, 2);
            c.blk(cx, cy, .82f * U, .82f * U, 0, 1, B1, 3);
            c.blk(cx, cy, .32f * U, .32f * U, 45, 0, B1, 4);
            c.blk(cx, cy, .32f * U, .32f * U, 45, 1, B1, 5);
            c.blk(cx, cy, .1f * U, .1f * U, 45, 2, B1, 6);
        } else if (c.chance(.5f * c.D)) {
            c.blk(cx, cy, .2f * U, .2f * U, 45, 4, B1, 6);
        }
    }
    for (auto& r : c.runs) {
        float len = r.b - r.a, nx, ny, mid = (r.a + r.b) * .5f;
        normalOf(r.dir, nx, ny);
        int n = int(len / U + .5f);
        if (r.dir == 0) {
            c.blk(mid, r.c + 4 * S, len + 6 * S, 8 * S, 0, 0, B1, 8);
            c.hline(r.a - 3, r.b + 3, r.c + 8 * S, 2.4f * S, 1, B1, 9);
            c.hline(r.a - 6, r.b + 6, r.c + 9 * S, 16 * S, 3, B3, 0);
            for (int i = 0; i < n; ++i) {
                float x = r.a + U * i + 15; bool big = (i % 2 == 0);
                float sz = (big ? .36f : .24f) * U * S, yy = r.c + (big ? 21.f : 17.f) * S;
                c.blk(x, yy, sz, sz, 45, 0, B1, 10);
                c.blk(x, yy, sz, sz, 45, 1, B1, 11);
                c.blk(x, yy, sz * .38f, sz * .38f, 45, 2, B1, 12);
                c.dot(x, yy, sz * 2.3f, 3, B3, 0);
                c.thorn(x + 15, r.c + 7 * S, 0, 8 * S, 15 * S, 0, 1, 0, true);
                if (big && c.chance(.5f * c.D)) c.spark(x, yy + sz * 1.0f + 8, 15 * S, 2.4f * S, 0, 2, -1, B1, 14);
            }
        } else if (r.dir == 1) {
            for (int i = 0; i < n; ++i) {
                if (!c.chance(.85f)) continue;
                float x = r.a + U * i + 15, y = r.c - 3;
                float L1 = c.rr(8, 18) * S;
                c.line(x, y, x, y - L1, 2.2f * S, 1, B1, 9);
                float d = .17f * U * S; y -= L1 + d * .6f;
                for (int k = 0; k < 3; ++k) {
                    c.blk(x, y, d, d, 45, 0, B1, 10); c.blk(x, y, d, d, 45, 1, B1, 11);
                    d *= .72f; y -= d * 1.15f;
                }
                c.thorn(x, y + d * .5f, 180, 6 * S, 11 * S, 0, 2, 0, true);
            }
        } else {
            for (int i = 0; i < n; ++i) {
                float y = r.a + U * i + 15, sz = .22f * U * S;
                c.blk(r.c + nx * 11 * S, y, sz, sz, 45, 0, B1, 10); c.blk(r.c + nx * 11 * S, y, sz, sz, 45, 1, B1, 11);
                c.thorn(r.c + nx * 3 * S, y, std::atan2(nx, 0.f) * 180.f / PI, 7 * S, 11 * S, 0, 1, 0, true);
            }
        }
    }
}

// =====================================================================
//  6. CIRCUIT TILES - dark PCB tiles with chips, via pads and neon traces
//     palette: 0 board(solid) 1 trace 2 node 3 glow 4 amber
// =====================================================================
inline void genCircuit(Ctx& c) {
    const float S = c.S;
    for (auto& p : c.g.list()) {
        float cx = (p.first + .5f) * U, cy = (p.second + .5f) * U;
        c.blk(cx, cy, .88f * U, .88f * U, 0, 0, B1, 2);
        float r = c.rnd();
        if (r < .20f * c.D) {                                   // chip with pins
            c.blk(cx, cy, .52f * U, .34f * U, 0, 0, B1, 3);
            c.blk(cx, cy, .52f * U, .34f * U, 0, 1, B1, 4);
            for (int k = -1; k <= 1; ++k) { c.blk(cx - .31f * U, cy + k * .1f * U, 4 * S, 3 * S, 0, 2, B1, 5); c.blk(cx + .31f * U, cy + k * .1f * U, 4 * S, 3 * S, 0, 2, B1, 5); }
        } else if (r < .55f * c.D) {                           // via pad
            c.blk(cx, cy, .26f * U, .26f * U, 0, 1, B1, 4);
            c.blk(cx, cy, .1f * U, .1f * U, 0, 2, B1, 5);
        }
    }
    for (auto& r : c.runs) {
        float len = r.b - r.a, nx, ny; bool horiz = r.dir < 2;
        normalOf(r.dir, nx, ny);
        if (horiz) { c.hline(r.a, r.b, r.c + ny * 5 * S, 2.4f * S, 1, B1, 1); c.hline(r.a - 6, r.b + 6, r.c + ny * 5 * S, 13 * S, 3, B3, 0); }
        else       { c.vline(r.c + nx * 5 * S, r.a, r.b, 2.4f * S, 1, B1, 1); c.vline(r.c + nx * 5 * S, r.a - 6, r.b + 6, 13 * S, 3, B3, 0); }
        int starts = std::max(1, int(len / U * .9f * c.D));
        for (int i = 0; i < starts; ++i) {
            if (!c.chance(.8f)) continue;
            float s = c.rr(r.a + 8, r.b - 8);
            float px = horiz ? s : r.c + nx * 6 * S, py = horiz ? r.c + ny * 6 * S : s;
            float dx = nx, dy = ny; int steps = 2 + c.pick(4); bool amber = c.chance(.2f);
            for (int k = 0; k < steps; ++k) {
                float L = c.rr(24, 82) * S, qx = px + dx * L, qy = py + dy * L;
                if (!c.clearAt(qx, qy, 8) || !c.clearAt((px + qx) * .5f, (py + qy) * .5f, 8)) break;
                c.line(px, py, qx, qy, 2.8f * S, amber ? 4 : 1, B1, 2);
                if (c.chance(.25f)) { float ox = -dy * 6 * S, oy = dx * 6 * S; c.line(px + ox, py + oy, qx + ox, qy + oy, 2.2f * S, 1, B1, 1); }
                c.blk(px, py, 5 * S, 5 * S, 45, 2, B1, 3);
                px = qx; py = qy; float t = dx;
                if (c.chance(.5f)) { dx = -dy; dy = t; } else { dx = dy; dy = -t; }
            }
            c.blk(px, py, 11 * S, 11 * S, 0, 0, B1, 4);       // solder pad
            c.blk(px, py, 11 * S, 11 * S, 0, amber ? 4 : 2, B1, 5);
            c.dot(px, py, 28 * S, 3, B3, 0);
        }
    }
}

inline void genEmber(Ctx& c) {
    const float S = c.S;
    for (auto& p : c.g.list()) {                    // cracked, glowing tiles
        if (!c.chance(.3f * c.D)) continue;
        float cx = (p.first + .5f) * U, cy = (p.second + .5f) * U;
        c.blk(cx, cy, .8f * U, .8f * U, 0, 5, B1, 2);
        c.blk(cx, cy, .8f * U, .8f * U, 0, 3, B1, 3);
    }
    for (auto& r : c.runs) {
        float len = r.b - r.a, mid = (r.a + r.b) * .5f, nx, ny;
        normalOf(r.dir, nx, ny);
        if (r.dir == 0) {
            for (int i = 0, cn = int(len / U + .5f); i < cn; ++i)          // charred thorns under the embers
                if (c.chance(.55f * c.D))
                    c.thorn(r.a + U * i + 15 + c.rr(-6, 6), r.c, c.rr(-8, 8), 10 * S, c.rr(14, 30) * S, 5, 2, 0, c.chance(.4f));
            c.add(mid, r.c + 10 * S, len + 50 * S, 46 * S, 0, 4, B3, 0);
            c.hline(r.a, r.b, r.c + 1, 3.6f * S, 1, B1, 2);
            c.hline(r.a - 4, r.b + 4, r.c + 2, 11 * S, 2, B1, 1);
            int cells = int(len / U + .5f);
            for (int i = 0; i < cells; ++i) {
                float x0 = r.a + U * i;
                if (c.chance(std::min(1.f, .8f * c.D))) {
                    float h = c.rr(30, 112) * S, th = c.rr(-9, 9);
                    int col = h < 55 * S ? 1 : (h < 85 * S ? 2 : 3);
                    c.ray(x0 + c.rr(3, 27), r.c + 4, th, c.rr(3, 5.6f) * S, h, col, B1, 3);
                }
                int sparks = int(c.rr(0.5f, 2.6f) * c.D);
                for (int k = 0; k < sparks; ++k) {
                    float hy = c.rr(36, 175), x = x0 + c.rr(-16, 46);
                    int col = hy < 70 ? 1 : (hy < 110 ? 2 : 3);
                    c.dot(x, r.c + hy * S, c.rr(3, 7.5f) * S, col, B1, 4);
                    if (hy < 80 && c.chance(.4f)) c.dot(x, r.c + hy * S, 4 * S, 0, B1, 5);
                }
            }
        } else if (r.dir == 1) {
            c.add(mid, r.c - 14 * S, len + 40 * S, 34 * S, 0, 4, B3, 0);
            c.hline(r.a, r.b, r.c - 1, 3 * S, 2, B1, 2);
        } else {
            c.add(r.c + nx * 12 * S, mid, 34 * S, len + 30 * S, 0, 4, B3, 0);
            c.vline(r.c + nx * 1, r.a, r.b, 2.8f * S, 3, B1, 2);
        }
    }
}


// ---------------------------------------------------------------- styles ----
using GenFn = void(*)(Ctx&);
struct Style { const char* name; const char* tag; std::vector<Rgba> palette; GenFn gen; };

inline const std::vector<Style>& styles() {
    static const std::vector<Style> s = {
        {"Neon Tiles",      "cyber tiles & tubes",  {{12,16,30,1,false},{0,225,255,.9f},{0,110,255,.25f},{255,50,190,.9f},{255,255,255,1}}, genNeonTiles},
        {"Thorn Crown",     "obsidian spikes",      {{14,10,24,1,false},{170,90,255,.9f},{120,50,255,.22f},{255,80,170,.9f},{230,210,255,1}}, genThorns},
        {"Fortress Plates", "steel, gold, battlements", {{20,26,42,1,false},{50,64,98,1,false},{255,200,80,.9f},{255,170,40,.2f},{255,240,200,1}}, genFortress},
        {"Crystal Spires",  "ice spikes & facets",  {{12,20,52,1,false},{120,230,255,.9f},{70,140,255,.55f},{240,252,255,1},{110,200,255,.18f}}, genSpires},
        {"Gilded Trim",     "gold gems & filigree", {{30,22,10,1,false},{255,205,70,.95f},{255,245,205,1},{255,160,40,.18f},{255,110,120,.7f}}, genGilded},
        {"Circuit Tiles",   "PCB chips & traces",   {{8,22,20,1,false},{40,255,170,.9f},{210,255,235,1},{20,255,160,.16f},{255,205,60,.9f}}, genCircuit},
        {"Ember Rise",      "molten sparks",        {{255,235,170,1},{255,195,40,.95f},{255,105,20,.8f},{225,35,20,.5f},{255,70,10,.09f},{28,10,6,1,false}}, genEmber},
    };
    return s;
}

// ----------------------------------------------------------------- colour ---
inline Rgba hueShift(Rgba c, float deg) {
    if (std::fabs(deg) < .01f) return c;
    float r = c.r / 255.f, g = c.g / 255.f, b = c.b / 255.f;
    float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn, h = 0;
    if (d > 1e-5f) {
        if (mx == r) h = std::fmod((g - b) / d, 6.f);
        else if (mx == g) h = (b - r) / d + 2.f;
        else h = (r - g) / d + 4.f;
        h *= 60.f; if (h < 0) h += 360.f;
    }
    float s = mx <= 0 ? 0 : d / mx, v = mx;
    h = std::fmod(h + deg, 360.f); if (h < 0) h += 360.f;
    float C = v * s, X = C * (1 - std::fabs(std::fmod(h / 60.f, 2.f) - 1)), m = v - C, rr = 0, gg = 0, bb = 0;
    int sec = int(h / 60.f);
    switch (sec) { case 0: rr = C; gg = X; break; case 1: rr = X; gg = C; break; case 2: gg = C; bb = X; break;
                   case 3: gg = X; bb = C; break; case 4: rr = X; bb = C; break; default: rr = C; bb = X; }
    return {(rr + m) * 255.f, (gg + m) * 255.f, (bb + m) * 255.f, c.a, c.blend};
}

inline Result generate(int styleIdx, const Grid& g, const Params& p) {
    const auto& st = styles()[std::clamp(styleIdx, 0, int(styles().size()) - 1)];
    Result res;
    if (g.empty()) { for (auto c : st.palette) res.palette.push_back(hueShift(c, p.hue)); return res; }
    Ctx ctx(g, p);
    st.gen(ctx);
    res = std::move(ctx.out);
    for (auto c : st.palette) res.palette.push_back(hueShift(c, p.hue));
    // draw order inside a z-layer: lower zo first
    return res;
}

// --------------------------------------------------------- object strings ---
inline std::string f3(float v) { char b[48]; std::snprintf(b, sizeof b, "%.3f", v); return b; }

struct Shape { int id = 1; float w = 30.f, h = 30.f; };      // object id + native size (units)
struct Shapes { Shape k[4]; };                               // indexed by Kind

inline std::string buildObjectString(const Result& res, const Shapes& sh, int baseChannel, float trigX, float trigY) {
    std::string s; s.reserve(res.pieces.size() * 100 + 500);
    // 1) colour triggers that define the colour channels (additive or solid)
    for (size_t i = 0; i < res.palette.size(); ++i) {
        auto& c = res.palette[i];
        s += "1,899,2," + f3(trigX) + ",3," + f3(trigY + float(i) * 30.f)
           + ",36,1,10,0,17," + std::string(c.blend ? "1" : "0") + ",23," + std::to_string(baseChannel + int(i))
           + ",7," + std::to_string(int(std::lround(std::clamp(c.r, 0.f, 255.f))))
           + ",8," + std::to_string(int(std::lround(std::clamp(c.g, 0.f, 255.f))))
           + ",9," + std::to_string(int(std::lround(std::clamp(c.b, 0.f, 255.f))))
           + ",35," + f3(c.a) + ";";
    }
    // 2) pieces. key 121 = "No Touch": pure decoration, can never kill or block the player.
    for (auto& p : res.pieces) {
        const Shape& sp = sh.k[std::clamp(p.kind, 0, 3)];
        int ch = baseChannel + p.col;
        s += "1," + std::to_string(sp.id) + ",2," + f3(p.x) + ",3," + f3(p.y)
           + ",6," + f3(p.rot) + ",128," + f3(p.w / sp.w) + ",129," + f3(p.h / sp.h)
           + ",21," + std::to_string(ch) + ",22," + std::to_string(ch)
           + ",24," + std::to_string(p.z) + ",25," + std::to_string(p.zo) + ",121,1;";
    }
    return s;
}

} // namespace deco
