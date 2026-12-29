// pad_cursor.hpp - the pad on top of the iDrive Touch controller as a laptop's touchpad for Android Auto (nbt_knob): a
// cursor over the picture, and what is done with it as fingers on the phone's touch screen. Pure, host-tested
// (test_pad_cursor_host.cpp).
// SPDX-License-Identifier: GPL-3.0-only
//
// CAR-INPUT(touch-cursor): not tried in a car yet; the letters (C45) are known from an i3 only.
// The pad's messages: touchpad.hpp (C44: two samples of one finger every 80 ms; the lift comes late or not at all, so
// kSilenceMs without a sample is one).
//   finger moving           the cursor comes in the middle of the picture and moves by as much as the finger does
//                           (faster = further); gone after kHideMs without moving, then in the middle again
//   push                    a finger on the phone at the cursor while the knob is held; moved meanwhile: a drag
//   turn                    two fingers around the cursor, apart / together: zoom
//   the pad's right edge    up / down: one finger dragged at the cursor, the list under it scrolls (down = further down)
//   tilt, BACK              the cursor goes, the key does what it always does
// "focus": the cursor's place also goes to the phone as a finger on its touch pad (absolute positions), so the phone's
// own highlight can follow it.
// The phone gets what was put down lifted again in every case: finish().
#ifndef NBT_PAD_CURSOR_HPP
#define NBT_PAD_CURSOR_HPP
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>

namespace nbt {

class PadCursor {
public:
    enum { kW = 1280, kH = 480 };              // the picture, and the part of the phone's touch screen it shows (1:1)
    enum { kHideMs = 5000, kSilenceMs = 250 };
    enum Surface { kScreen = 3, kPad = 7 };    // InputEventIndication's fields
    enum Action { kDown = 0, kUp = 1, kMove = 2, kDown2 = 5, kUp2 = 6 };

    PadCursor() : speed_(100), focus_(false), barRight_(false) { clear(); }

    // speed in percent; focus: see above; barRight: Android Auto's bar is on the right (right-hand drive)
    void setup(int speed, bool focus, bool barRight) {
        speed_ = speed < 20 ? 20 : speed > 500 ? 500 : speed;
        focus_ = focus;
        barRight_ = barRight;
    }
    bool visible() const { return visible_; }
    bool pressed() const { return push_ || scroll_ == kScrolling || pinch_; }
    int x() const { return (int)(cx_ + 0.5); }
    int y() const { return (int)(cy_ + 0.5); }

    // one C44; what the phone gets is added to out, a line each ("T <surface> <action> <index> <n> <x> <y> [<x> <y>]")
    void feed(const uint8_t* d, size_t n, long long ms, std::string& out) {
        if (n < 13 || d[0] == seq_) return;    // the same message again
        seq_ = d[0];
        sample(d + 1, ms - 40, out);
        sample(d + 7, ms, out);
    }

    // the knob pushed / let go: true = it was the cursor's, not the phone's select key
    bool push(bool down, long long ms, std::string& out) {
        if (!down) {
            if (!push_) return false;
            push_ = false;
            line(out, kScreen, kUp, 0, 1, x(), y());
            moved_ = ms;
            return true;
        }
        if (!visible_) { quiet_ = ms + kQuietMs; return false; }
        if (push_) return true;
        endPinch(out);
        endScroll(out);
        padUp(out);        // a finger on both at once is nothing a car sends
        steps_ = 0;
        push_ = true;
        slop_ = kDragFrom;
        bx_ = lx_; by_ = ly_;
        line(out, kScreen, kDown, 0, 1, x(), y());
        moved_ = ms;
        return true;
    }

    // turned by delta (clockwise > 0): true = zoom at the cursor, not the phone's turn
    bool turn(int delta, long long ms, std::string& out) {
        if (!visible_) { quiet_ = ms + kQuietMs; return false; }
        moved_ = ms;
        if (push_ || !delta) return true;
        endScroll(out);
        const bool in = delta > 0;
        if (pinch_ && in != zoomIn_) endPinch(out);
        steps_ = steps_ * (zoomIn_ == in) + abs(delta);
        if (steps_ > kMaxSteps) steps_ = kMaxSteps;
        zoomIn_ = in;
        padUp(out);
        if (!pinch_) beginPinch(ms, out);
        return true;
    }

    // a tilt, BACK: the cursor goes, the key is the phone's
    void otherKey(long long ms, std::string& out) {
        quiet_ = ms + kQuietMs;
        if (visible_) hide(out);
    }

    // every ~20 ms: the zoom's fingers, a finger that left the pad, the 5 s
    void tick(long long ms, std::string& out) {
        if (pinch_ && ms - pinchAt_ >= kPinchMs) {
            pinchAt_ = ms;
            stepPinch(ms, out);
        }
        if (down_ && ms - last_ >= kSilenceMs) lift(out);
        if (visible_ && !push_ && !pinch_ && ms - moved_ >= kHideMs) hide(out);
    }

    // the cursor gone, everything it holds down let go
    void hide(std::string& out) {
        finish(out);
        visible_ = moving_ = false;
        bx_ = lx_; by_ = ly_;                  // a finger still on the pad has to move again for a new one
    }
    void finish(std::string& out) {
        endPinch(out);
        endScroll(out);
        padUp(out);
        if (push_) line(out, kScreen, kUp, 0, 1, x(), y());
        push_ = false;
        steps_ = 0;
    }

    // C45, the controller's own handwriting recognition: up to 6 letters, the best first, two in a message (as recorded
    // in an i3 by karoldob, Supra-iDrive6-Android-Auto pull request 1: number of letters, then twice its index, how sure
    // the controller is of it and the letter in UTF-16, then a counter). Text for the log; false: not such a message.
    static bool letters(const uint8_t* d, size_t n, char* text, size_t size) {
        if (n < 9 || size < 8) return false;
        size_t at = 0;
        text[0] = 0;
        for (int i = 0; i < 2; ++i) {
            const uint8_t* p = d + 1 + 4 * i;
            const unsigned c = (unsigned)p[2] << 8 | p[3];
            if (p[0] >= 6 || p[0] >= d[0]) continue;
            const int k = c > 32 && c < 127
                ? snprintf(text + at, size - at, "%s%u: '%c' (%u)", at ? ", " : "", p[0] + 1u, (char)c, (unsigned)p[1])
                : snprintf(text + at, size - at, "%s%u: U+%04X (%u)", at ? ", " : "", p[0] + 1u, c, (unsigned)p[1]);
            if (k < 0 || (size_t)k >= size - at) break;
            at += (size_t)k;
        }
        return at != 0;
    }

private:
    enum { kStart = 60,          // pad units (4064 across) a finger moves before it counts: one that only rests does not
           kDragFrom = 400,      // while the knob is pushed: pushing moves the finger on it
           kNoise = 12,          // less than this in 40 ms is a finger lying still
           kEdge = 3500,         // from here to the right: the scroll strip
           kScrollFrom = 150,
           kRawMax = 4095,
           kQuietMs = 800 };     // so long after the knob was turned, tilted or pushed without a cursor, a finger that
                                 // slides over the pad while the hand works the knob brings none up
    enum { kPinchMs = 20, kPinchHoldMs = 160, kNear = 40, kFar = 110, kMaxSteps = 12, kBar = 115 };
    enum Scroll { kNoScroll, kArmed, kScrolling };

    void clear() {
        visible_ = down_ = moving_ = push_ = pinch_ = zoomIn_ = padDown_ = false;
        scroll_ = kNoScroll;
        seq_ = -1;
        lx_ = ly_ = bx_ = by_ = slop_ = steps_ = padX_ = padY_ = 0;
        cx_ = kW / 2; cy_ = kH / 2; half_ = goal_ = px_ = sy_ = 0;
        last_ = moved_ = pinchAt_ = pinchStill_ = quiet_ = 0;
    }
    static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

    static void line(std::string& out, int surface, int action, int index, int n, int x0, int y0, int x1 = 0, int y1 = 0) {
        char b[80];
        if (n > 1) snprintf(b, sizeof(b), "T %d %d %d 2 %d %d %d %d\n", surface, action, index, x0, y0, x1, y1);
        else snprintf(b, sizeof(b), "T %d %d %d 1 %d %d\n", surface, action, index, x0, y0);
        out += b;
    }

    void sample(const uint8_t* s, long long ms, std::string& out) {
        if (s[4] > 1) return;                  // 0f ff 0f ff 0f 03: no position
        if (s[4]) { lift(out); return; }
        const int x = s[0] << 8 | s[1], y = s[2] << 8 | s[3];
        if (x > kRawMax || y > kRawMax) return;
        if (!down_ || s[5] || ms - last_ >= kSilenceMs) {   // a touch begins
            lift(out);
            down_ = true;
            lx_ = bx_ = x; ly_ = by_ = y;
            last_ = ms;
            scroll_ = x >= kEdge && !push_ ? kArmed : kNoScroll;
            return;
        }
        const int dx = x - lx_, dy = ly_ - y;   // on the screen: right, down
        if (!visible_ && ms < quiet_) {
            lx_ = bx_ = x; ly_ = by_ = y;
            last_ = ms;
            moving_ = false;
            return;
        }
        const double dt = ms > last_ ? (double)(ms - last_) : 40;
        lx_ = x; ly_ = y;
        last_ = ms;
        if (scroll_ != kNoScroll) { scrollBy(by_ - y, dy, ms, out); return; }
        if (!moving_) {
            if (abs(x - bx_) < kStart && abs(y - by_) < kStart) return;
            moving_ = true;
            if (!visible_) show();
            moved_ = ms;
        }
        if (push_ && slop_) {                  // pushed: only a real move is a drag
            if (abs(x - bx_) < slop_ && abs(y - by_) < slop_) return;
            slop_ = 0;
        }
        if (abs(dx) < kNoise && abs(dy) < kNoise) return;
        moved_ = ms;
        if (pinch_) return;                    // turning the knob moves the finger on it
        const double v = sqrt((double)dx * dx + (double)dy * dy) * 40 / dt;   // units in 40 ms
        const double gain = (0.15 + 0.30 * clamp((v - 20) / 300, 0, 1)) * speed_ / 100;
        cx_ = clamp(cx_ + dx * gain, 0, kW - 1);
        cy_ = clamp(cy_ + dy * gain, 0, kH - 1);
        if (push_) line(out, kScreen, kMove, 0, 1, this->x(), this->y());
        else if (focus_) padMove(out);
    }
    void show() {
        visible_ = true;
        cx_ = kW / 2; cy_ = kH / 2;
    }
    void lift(std::string& out) {
        down_ = moving_ = false;
        endScroll(out);
        padUp(out);
        // a finger off the pad does not let go of a pushed knob
    }

    // the scroll strip: total = the whole way down since the touch began, dy = this sample's
    void scrollBy(int total, int dy, long long ms, std::string& out) {
        if (push_ || pinch_) return;
        if (scroll_ == kArmed) {
            if (abs(total) < kScrollFrom) return;
            if (!visible_) show();
            scroll_ = kScrolling;
            sy_ = clamp(cy_, 40, kH - 40);
            line(out, kScreen, kDown, 0, 1, x(), (int)sy_);
            dy = total > 0 ? kScrollFrom + 50 : -kScrollFrom - 50;   // at once further than a tap may move
        } else if (abs(dy) < kNoise) return;
        moved_ = ms;
        const double to = sy_ - dy * 0.12 * speed_ / 100;            // finger down = the list's finger up
        if (to < 8 || to > kH - 8) {           // at the picture's edge: lifted, on from the other side
            line(out, kScreen, kUp, 0, 1, x(), (int)sy_);
            sy_ = to < 8 ? kH - 60 : 60;
            line(out, kScreen, kDown, 0, 1, x(), (int)sy_);
            return;
        }
        sy_ = to;
        line(out, kScreen, kMove, 0, 1, x(), (int)sy_);
    }
    void endScroll(std::string& out) {
        if (scroll_ == kScrolling) line(out, kScreen, kUp, 0, 1, x(), (int)sy_);
        scroll_ = kNoScroll;
    }

    // the zoom: two fingers side by side, their middle at the cursor, but clear of Android Auto's bar and the edge
    void pinchLine(std::string& out, int action, int index, int n) {
        line(out, kScreen, action, index, n, (int)(px_ - half_), y(), (int)(px_ + half_), y());
    }
    void beginPinch(long long ms, std::string& out) {
        px_ = clamp(cx_, kFar + (barRight_ ? 5 : kBar), kW - kFar - (barRight_ ? kBar : 5));
        half_ = goal_ = zoomIn_ ? kNear : kFar;
        pinch_ = true;
        pinchLine(out, kDown, 0, 1);
        pinchLine(out, kDown2, 1, 2);
        pinchAt_ = pinchStill_ = ms;
    }
    void stepPinch(long long ms, std::string& out) {
        if (half_ == goal_) {
            const double next = zoomIn_ ? goal_ * 1.25 : goal_ / 1.25;
            const bool room = next >= kNear - 1 && next <= kFar + 1;
            if (steps_ && room) { goal_ = next; --steps_; }
            else if (ms - pinchStill_ >= kPinchHoldMs || (steps_ && ms - pinchStill_ >= 60)) {
                endPinch(out);                 // still for a moment first: no fling
                if (steps_) beginPinch(ms, out);
                return;
            } else { pinchLine(out, kMove, 0, 2); return; }
        }
        const double by = goal_ > half_ ? 6 : -6;
        half_ = fabs(goal_ - half_) <= 6 ? goal_ : half_ + by;
        pinchStill_ = ms;
        pinchLine(out, kMove, 0, 2);
    }
    void endPinch(std::string& out) {
        if (!pinch_) return;
        pinch_ = false;
        pinchLine(out, kUp2, 1, 2);
        pinchLine(out, kUp, 0, 1);
    }

    // the cursor's place on the 240 x 240 touch pad Android Auto is told of
    void padMove(std::string& out) {
        const int x = this->x() * 239 / (kW - 1), y = this->y() * 239 / (kH - 1);
        if (padDown_ && x == padX_ && y == padY_) return;
        padX_ = x; padY_ = y;
        line(out, kPad, padDown_ ? kMove : kDown, 0, 1, x, y);
        padDown_ = true;
    }
    void padUp(std::string& out) {
        if (padDown_) line(out, kPad, kUp, 0, 1, padX_, padY_);
        padDown_ = false;
    }

    int speed_;
    bool focus_, barRight_;
    bool visible_, down_, moving_, push_, pinch_, zoomIn_, padDown_;
    Scroll scroll_;
    int seq_, lx_, ly_, bx_, by_, slop_, steps_, padX_, padY_;   // l: the last sample, b: where the touch began
    double cx_, cy_, half_, goal_, px_, sy_;
    long long last_, moved_, pinchAt_, pinchStill_, quiet_;
};

}   // namespace nbt
#endif
