// Host test of pad_cursor.hpp: the controller's pad as a laptop's touchpad, what the phone gets for it.
//   g++ -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_pad_cursor_host.cpp -o /tmp/tpc && /tmp/tpc
// SPDX-License-Identifier: GPL-3.0-only
#include "pad_cursor.hpp"
#include "../cursor_shm.h"
#include <string.h>
#include <vector>

using nbt::PadCursor;
static int bad = 0, count = 0;
static void check(const char* what, bool ok) { ++count; if (!ok) { ++bad; printf("FAIL %s\n", what); } }

struct Ev { int surface, action, index, n, x[2], y[2]; };
struct Car {
    PadCursor c;
    long long t;
    uint8_t seq;
    std::string all;
    std::vector<Ev> ev;
    Car() : t(100000), seq(0) {}
    void take(const std::string& s) {
        all += s;
        for (size_t at = 0; at < s.size();) {
            const size_t e = s.find('\n', at);
            Ev v; memset(&v, 0, sizeof(v));
            const int k = sscanf(s.substr(at, e - at).c_str(), "T %d %d %d %d %d %d %d %d", &v.surface, &v.action, &v.index, &v.n, &v.x[0], &v.y[0], &v.x[1], &v.y[1]);
            check("a whole line", k == 4 + 2 * v.n);
            ev.push_back(v);
            at = e + 1;
        }
    }
    void wait(int ms) { for (int i = 0; i < ms; i += 20) { t += 20; std::string o; c.tick(t, o); take(o); } }
    static void put(uint8_t* p, int x, int y, int up, int first) { p[0] = (uint8_t)(x >> 8); p[1] = (uint8_t)x; p[2] = (uint8_t)(y >> 8); p[3] = (uint8_t)y; p[4] = (uint8_t)up; p[5] = (uint8_t)first; }
    void msg(int x0, int y0, int x1, int y1, bool first) {
        uint8_t d[13];
        d[0] = ++seq;
        put(d + 1, x0, y0, 0, first); put(d + 7, x1, y1, 0, 0);
        wait(80);
        std::string o; c.feed(d, 13, t, o); take(o);
    }
    void stroke(int xa, int ya, int xb, int yb, int msgs) {   // a finger down, a line; it stays on the pad
        for (int i = 0; i < msgs; ++i) {
            const int n = 2 * msgs - 1, a = 2 * i, b = a + 1;
            msg(xa + (xb - xa) * a / n, ya + (yb - ya) * a / n, xa + (xb - xa) * b / n, ya + (yb - ya) * b / n, i == 0);
        }
    }
    bool push(bool down) { std::string o; const bool r = c.push(down, t, o); take(o); return r; }
    bool turn(int d) { std::string o; const bool r = c.turn(d, t, o); take(o); return r; }
    void key() { std::string o; c.otherKey(t, o); take(o); }
    // every finger put down is lifted, moves only in between, all on the screen
    bool clean() const {
        int fingers = 0, pad = 0;
        for (size_t i = 0; i < ev.size(); ++i) {
            const Ev& e = ev[i];
            for (int k = 0; k < e.n; ++k) if (e.x[k] < 0 || e.y[k] < 0 || e.x[k] >= 1280 || e.y[k] >= 480) return false;
            if (e.surface == 7) {
                if (e.x[0] > 239 || e.y[0] > 239 || fingers) return false;
                if (e.action == 0) { if (pad++) return false; } else if (!pad) return false;
                if (e.action == 1) pad = 0;
                continue;
            }
            if (pad) return false;
            if (e.action == 0) { if (fingers || e.n != 1) return false; fingers = 1; }
            else if (e.action == 5) { if (fingers != 1 || e.n != 2 || e.index != 1) return false; fingers = 2; }
            else if (e.action == 6) { if (fingers != 2 || e.n != 2) return false; fingers = 1; }
            else if (e.action == 1) { if (fingers != 1 || e.n != 1) return false; fingers = 0; }
            else if (e.n != fingers) return false;
        }
        return !fingers && !pad;
    }
};

int main() {
    {   Car k; check("hidden at first", !k.c.visible());
        check("hidden: push and turn are the phone's", !k.push(true) && !k.push(false) && !k.turn(1) && k.all.empty()); }
    {   Car k; k.stroke(2000, 2000, 2010, 2015, 8);
        check("a finger that only rests: nothing", !k.c.visible() && k.all.empty()); }
    {   Car k; k.stroke(1500, 2000, 2500, 2000, 4);
        check("moved right: right of the middle, same height", k.c.visible() && k.c.x() > 700 && k.c.y() == 240 && k.all.empty());
        k.wait(4000); check("still there after 4 s", k.c.visible());
        k.wait(1200); check("gone after 5 s", !k.c.visible());
        k.stroke(1500, 2000, 1500, 2200, 2);
        check("again in the middle, up on the pad = up", k.c.visible() && k.c.x() == 640 && k.c.y() < 240 && k.c.y() > 150); }
    {   Car k; k.stroke(1500, 2000, 1700, 2000, 2);
        for (int i = 0; i < 80; ++i) k.msg(1700 + i % 3, 2000, 1701, 2000 + i % 2, false);
        check("a finger resting on the pad for 6 s: gone all the same", !k.c.visible()); }
    {   Car a, b; a.stroke(1000, 2000, 2000, 2000, 2); b.stroke(1000, 2000, 2000, 2000, 12);
        check("faster goes further", a.c.x() > b.c.x() + 40 && b.c.x() > 740); }
    {   Car k; for (int i = 0; i < 6; ++i) k.stroke(500, 500, 3400, 3900, 3);
        check("stays in the picture", k.c.x() == 1279 && k.c.y() == 0); }
    {   Car k; k.stroke(1500, 2000, 2000, 2000, 3); const int x = k.c.x();
        check("push: the cursor's", k.push(true) && k.c.pressed()); k.msg(2010, 2020, 2100, 2050, false); k.wait(100); check("let go", k.push(false));
        check("one tap at the cursor, not moved by the push", k.ev.size() == 2 && k.ev[0].action == 0 && k.ev[1].action == 1 && k.ev[0].x[0] == x && k.ev[1].x[0] == x && k.ev[0].surface == 3 && k.clean()); }
    {   Car k; k.stroke(1500, 2000, 2000, 2000, 3); k.push(true); k.msg(2200, 2000, 2500, 2000, false); k.msg(2700, 2000, 2900, 2000, false); k.push(false);
        check("pushed and moved: a drag", k.ev.size() >= 4 && k.ev.back().x[0] > k.ev[0].x[0] + 50 && k.clean()); }
    {   Car k; k.stroke(1500, 2000, 1800, 2000, 2); k.turn(2); k.wait(1000);
        const Ev &a = k.ev[1], &z = k.ev[k.ev.size() - 2];
        check("turn right: two fingers apart around the cursor", a.action == 5 && z.action == 6 && z.x[1] - z.x[0] > 1.4 * (a.x[1] - a.x[0]) && abs((z.x[0] + z.x[1]) / 2 - k.c.x()) <= 1 && k.clean());
        k.ev.clear(); k.turn(-2); k.wait(1000);
        const Ev &c = k.ev[1], &y = k.ev[k.ev.size() - 2];
        check("turn left: together", y.x[1] - y.x[0] < 0.75 * (c.x[1] - c.x[0]) && k.clean());
        k.turn(9); k.wait(4000); check("many steps: more than one pinch, all lifted", k.clean());
        k.turn(1); k.wait(60); k.turn(-1); k.wait(1000); check("turned back meanwhile", k.clean());
        k.turn(3); k.wait(60); k.push(true); k.push(false); k.wait(500); check("pushed meanwhile", k.clean());
        k.turn(3); k.wait(60); k.key(); k.wait(500); check("tilted meanwhile: gone", k.clean() && !k.c.visible()); }
    {   Car k; k.stroke(1500, 2000, 1800, 2000, 2); for (int i = 0; i < 5; ++i) { k.wait(3000); k.turn(1); }
        k.wait(3000); check("each turn starts the 5 s again", k.c.visible()); }
    {   Car k; for (int i = 0; i < 6; ++i) k.stroke(3000, 2000, 500, 2000, 3);
        check("left edge", k.c.x() == 0); k.turn(3); k.wait(1000);
        bool off = true; for (size_t i = 0; i < k.ev.size(); ++i) off &= k.ev[i].x[0] >= 115;
        check("zoom keeps off Android Auto's bar", off && k.clean()); }
    {   Car k; k.stroke(3800, 3500, 3800, 2000, 6); k.wait(400);
        int lo = 999, hi = 0; for (size_t i = 0; i < k.ev.size(); ++i) { if (k.ev[i].y[0] < lo) lo = k.ev[i].y[0]; if (k.ev[i].y[0] > hi) hi = k.ev[i].y[0]; }
        check("the right edge down: the list's finger goes up", k.c.visible() && k.c.x() == 640 && k.c.y() == 240 && hi == 240 && lo < 80 && k.clean());
        k.ev.clear(); for (int i = 0; i < 3; ++i) k.stroke(3800, 3500, 3800, 300, 6);
        k.wait(400); check("a long way: lifted at the edge and on", k.clean());
        k.ev.clear(); k.stroke(3800, 2000, 3810, 2060, 5); k.wait(400); check("a finger resting at the edge: nothing", k.ev.empty()); }
    {   Car k; k.c.setup(100, true, false); k.stroke(1500, 2000, 2500, 2000, 4);
        check("focus: the place on the touch pad", !k.ev.empty() && k.ev[0].surface == 7 && k.ev.back().x[0] == k.c.x() * 239 / 1279);
        k.push(true); k.push(false); check("focus: a tap on the screen, the pad's finger up first", k.clean());
        k.msg(2600, 2000, 2900, 2000, false); k.wait(400); check("focus: lifted when the pad is silent", k.clean()); }
    {   Car k; k.turn(1); k.stroke(1500, 2000, 2500, 2000, 3); check("no cursor while the knob is turned", !k.c.visible());
        k.wait(900); k.stroke(1500, 2000, 2500, 2000, 3); check("but after it", k.c.visible()); }
    {   Car k; k.stroke(1500, 2000, 1800, 2000, 2); k.push(true); std::string o; k.c.hide(o); k.take(o);
        check("the page goes while pushed: lifted", k.clean() && !k.push(false)); }
    {   char t[80];   // recorded in an i3
        const uint8_t a[] = { 4, 0, 0x3e, 0, 0x41, 1, 0x23, 0, 0x74, 0 }, b[] = { 5, 4, 0x2b, 0, 0x6b, 0x0f, 0, 0, 0, 0x0e }, e[] = { 0, 0, 0, 0, 0, 0x0f, 0, 0, 0, 0x0c },
                      p[] = { 4, 2, 0x21, 1, 0x44, 3, 0x21, 1, 0x42, 1 };
        check("letters: A, t", PadCursor::letters(a, 10, t, 80) && !strcmp(t, "1: 'A' (62), 2: 't' (35)"));
        check("letters: the last one", PadCursor::letters(b, 10, t, 80) && !strcmp(t, "5: 'k' (43)"));
        check("letters: beyond ASCII", PadCursor::letters(p, 10, t, 80) && !strcmp(t, "3: U+0144 (33), 4: U+0142 (33)"));
        check("letters: none", !PadCursor::letters(e, 10, t, 80) && !PadCursor::letters(a, 5, t, 80)); }
    {   const uint32_t w = nbt_cursor_word(NBT_CURSOR_PRESSED, 1279, 479);
        check("the shared word", nbt_cursor_look(w) == 2 && nbt_cursor_x(w) == 1279 && nbt_cursor_y(w) == 479 && !nbt_cursor_word(0, 5, 5)); }
    printf("%d checks, %d failed\n", count, bad);
    return bad != 0;
}
