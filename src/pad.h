// SPDX-License-Identifier: GPL-3.0-or-later
// A gamepad as the map uses it: dead zones, presses, and what was already held when the map opened.
// No SDL in here; the button numbers are SDL_GamepadButton's, the axes SDL_GamepadAxis's.
#pragma once
#include <cmath>
#include <cstdint>
namespace ym {
enum : uint32_t {
    PadA = 1u << 0,
    PadB = 1u << 1,
    PadX = 1u << 2,
    PadY = 1u << 3,
    PadView = 1u << 4,
    PadL3 = 1u << 7,
    PadR3 = 1u << 8,
    PadLB = 1u << 9,
    PadRB = 1u << 10,
    PadUp = 1u << 11,
    PadDown = 1u << 12,
    PadLeft = 1u << 13,
    PadRight = 1u << 14,
    PadLT = 1u << 30,
    PadRT = 1u << 31
};
struct PadFrame {
    bool used = false, toggle = false;
    float lx = 0, ly = 0, rx = 0, ry = 0;
    uint32_t pressed = 0, down = 0;
};
// Round dead zone, then a curve: slow and exact near the centre, full speed at the edge.
struct Stick {
    float x = 0, y = 0;
};
inline Stick Shape(float x, float y, float inner = .16f, float outer = .96f, float curve = 1.7f) {
    const float m = std::hypot(x, y);
    if (m <= inner) return {};
    const float t = std::fmin(1.f, (m - inner) / (outer - inner)), k = std::pow(t, curve) / m;
    return {x * k, y * k};
}
// A speed that eases to its target. The way covered is the exact integral: the same at any frame rate.
inline float Glide(float &v, float target, float dt, float k = 13) {
    const float e = std::exp(-k * dt), d = target * dt + (v - target) * (1 - e) / k;
    v = target + (v - target) * e;
    return d;
}
class PadReader {
public:
    void Open(uint32_t held, const float *a) { // held now: nothing of it counts until it is let go
        *this = {};
        for (int i = 0; i < 6; ++i) ax_[i] = a[i];
        down_ = held & 0x3fffffffu;
        if (a[4] > .3f) down_ |= PadLT;
        if (a[5] > .3f) down_ |= PadRT;
        stale_ = down_;
        wait_[0] = Len(0) > kRest;
        wait_[1] = Len(2) > kRest;
    }
    void Button(int b, bool on) {
        if (b >= 0 && b < 30) Set(1u << b, on);
    }
    void Axis(int a, float v) {
        if (a < 0 || a > 5) return;
        ax_[a] = v;
        if (a >= 4) {
            const uint32_t bit = a == 4 ? PadLT : PadRT;
            if (v > .45f)
                Set(bit, true);
            else if (v < .25f)
                Set(bit, false);
        } else if (Len(a & 2) < kRest)
            wait_[a >> 1] = false;
    }
    PadFrame Take() {
        PadFrame f;
        f.pressed = pressed_;
        f.toggle = toggle_;
        f.down = down_ & ~stale_;
        pressed_ = 0;
        toggle_ = false;
        if (!wait_[0]) {
            const Stick s = Shape(ax_[0], ax_[1]);
            f.lx = s.x;
            f.ly = s.y;
        }
        if (!wait_[1]) {
            const Stick s = Shape(ax_[2], ax_[3]);
            f.rx = s.x;
            f.ry = s.y;
        }
        f.used = f.pressed || f.toggle || f.down || f.lx != 0 || f.ly != 0 || f.rx != 0 || f.ry != 0;
        return f;
    }

private:
    static constexpr float kRest = .16f;
    float ax_[6]{};
    uint32_t down_ = 0, stale_ = 0, pressed_ = 0;
    bool wait_[2]{}, toggle_ = false;
    float Len(int a) const { return std::hypot(ax_[a], ax_[a + 1]); }
    void Set(uint32_t b, bool on) {
        if (on == ((down_ & b) != 0)) return;
        if (on) {
            down_ |= b;
            if (b == PadView)
                toggle_ = true;
            else
                pressed_ |= b;
            return;
        }
        down_ &= ~b;
        stale_ &= ~b;
    }
};
} // namespace ym
