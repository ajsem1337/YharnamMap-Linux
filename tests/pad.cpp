// SPDX-License-Identifier: GPL-3.0-or-later
// The gamepad's reader and the map's movement, without a window, a GPU or a controller.
#include "../src/map_view.h"
#include <cstdio>
#include <functional>
#include <random>
using namespace ym;
static int bad = 0;
static void Is(bool ok, const char *what, double a = 0, double b = 0) {
    std::printf("%s  %s  (%.4g, %.4g)\n", ok ? "ok  " : "FAIL", what, a, b);
    bad += !ok;
}
struct Rig {
    MapData &d;
    MapView v;
    Rig(MapData &m) : d(m), v(m, true) {
        v.textures.assign(m.textures.size(), (ImTextureID)1);
        v.font = ImGui::GetIO().Fonts->Fonts[0];
        Frame({}, .001f);
        v.Open({true, 402653184, 16.3f, -9.4f, 103.5f, 0});
        Frame({}, .001f);
    }
    void Frame(PadFrame f, float dt) {
        ImGuiIO &io = ImGui::GetIO();
        io.DisplaySize = {3440, 1440};
        io.DeltaTime = dt;
        ImGui::NewFrame();
        f.used = f.used || f.pressed || f.lx != 0 || f.ly != 0 || f.ry != 0;
        v.Pad(f);
        v.Draw({true, 402653184, 16.3f, -9.4f, 103.5f, 0});
        ImGui::Render();
    }
    void Hit(uint32_t b) {
        PadFrame f;
        f.pressed = b;
        Frame(f, .016f);
        Frame({}, .016f);
    }
};
int main() {
    MapData d;
    if (!d.Load("data", "polpl")) {
        puts(d.error.c_str());
        return 1;
    }
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.Fonts->AddFontDefault();
    // dead zone and curve
    Is(Shape(.1f, .1f).x == 0, "a resting stick gives nothing");
    const Stick s = Shape(.17f, 0);
    Is(s.x > 0 && s.x < .002f, "no jump at the dead zone's edge", s.x);
    const Stick q = Shape(.6f, .6f);
    Is(std::fabs(q.x - q.y) < 1e-6f, "the direction is kept", q.x, q.y);
    Is(std::fabs(std::hypot(Shape(1, 1).x, Shape(1, 1).y) - 1) < 1e-5f, "a corner is not faster than full",
       std::hypot(Shape(1, 1).x, Shape(1, 1).y));
    // the reader
    {
        PadReader r;
        const float a[6] = {.9f, 0, 0, 0, 1, 0};
        r.Open(PadR3 | PadUp, a);
        PadFrame f = r.Take();
        Is(!f.used && f.lx == 0, "held at opening: nothing");
        r.Button(8, false);
        r.Button(11, false);
        r.Axis(0, .7f);
        r.Axis(4, .1f);
        f = r.Take();
        Is(!f.used, "let go after opening: nothing");
        r.Axis(0, 0);
        r.Axis(0, .9f);
        r.Axis(4, .9f);
        f = r.Take();
        Is(f.lx > .5f && f.pressed == PadLT, "used anew: counts", f.lx);
        r.Axis(4, .35f);
        r.Axis(4, .6f);
        f = r.Take();
        Is(!f.pressed, "a trembling trigger is one press");
        r.Button(8, true);
        f = r.Take();
        Is(f.pressed == PadR3, "R3 counts at once");
        r.Button(8, false);
        r.Button(4, true);
        f = r.Take();
        Is(f.toggle && !f.pressed, "View closes");
        r.Button(4, false);
        f = r.Take();
        Is(!f.pressed && !f.toggle, "and nothing after");
        r.Button(1, true);
        r.Button(1, false);
        f = r.Take();
        Is(f.pressed == PadB, "a tap between two frames is not lost");
    }
    // one second of the stick, then half a second of rest, at different frame rates
    const auto run = [&](std::function<float()> dt, float lx, float ry) {
        Rig r(d);
        r.v.SetCenter(r.v.CenterX(), r.v.CenterY());
        const float x = r.v.CenterX();
        double t = 0;
        while (t < 1 - 1e-6) {
            const float h = float(std::min<double>(dt(), 1 - t));
            PadFrame f;
            f.lx = lx;
            f.ry = ry;
            r.Frame(f, h);
            t += h;
        }
        for (t = 0; t < .5 - 1e-6;) {
            const float h = float(std::min<double>(dt(), .5 - t));
            r.Frame({}, h);
            t += h;
        }
        return std::pair{r.v.CenterX() - x, r.v.Zoom()};
    };
    std::mt19937 g(1);
    const auto ref = run([] { return 1 / 60.f; }, .5f, 0);
    Is(ref.first > 50, "the stick moves the map", ref.first);
    for (float fps : {20.f, 30.f, 144.f, 240.f}) {
        const auto x = run([&] { return 1 / fps; }, .5f, 0);
        char n[64];
        std::snprintf(n, 64, "same way at %.0f fps as at 60", fps);
        Is(std::fabs(x.first / ref.first - 1) < .005, n, x.first, ref.first);
    }
    {
        const auto x = run([&] { return std::uniform_real_distribution<float>(.004f, .05f)(g); }, .5f, 0);
        Is(std::fabs(x.first / ref.first - 1) < .005, "same way with uneven frames", x.first, ref.first);
    }
    {
        const float a = run([] { return 1 / 30.f; }, 0, -.6f).second, b = run([] { return 1 / 240.f; }, 0, -.6f).second;
        Is(std::fabs(a / b - 1) < .005 && a > 4.3f, "same zoom at 30 and 240 fps, stick up is nearer", a, b);
    }
    // every function
    {
        Rig r(d);
        auto &v = r.v;
        Is(v.Following(), "opens on the hunter");
        PadFrame f;
        f.lx = 1;
        for (int i = 0; i < 30; ++i) r.Frame(f, .016f);
        Is(!v.Following() && v.ByPad(), "stick lets go of the hunter, pad hints");
        f = {};
        f.lx = .4f;
        f.pressed = PadL3;
        r.Frame(f, .016f);
        f.pressed = 0;
        r.Frame(f, .016f);
        Is(v.Following(), "L3 centres although the stick is tilted by the press");
        r.Frame({}, .016f);
        const int l = v.Level();
        r.Hit(PadDown);
        Is(v.Level() == l + 1, "d-pad down: floor below", v.Level());
        r.Hit(PadUp);
        Is(v.Level() == l, "d-pad up: floor above", v.Level());
        r.Hit(PadRB);
        Is(v.PageNow() == 1, "RB: Nightmare");
        r.Hit(PadRB);
        Is(v.PageNow() == 0, "RB: back to Yharnam");
        r.Hit(PadR3);
        Is(v.PageNow() == 2, "R3: dungeons");
        r.Hit(PadR3);
        Is(v.PageNow() == 0, "R3: surface");
        r.Hit(PadRT);
        Is(v.PanelOpen(), "RT: points");
        r.Hit(PadA);
        Is(v.Shown() == d.kinds.size(), "A: all on", v.Shown());
        r.Hit(PadA);
        r.Hit(PadDown);
        r.Hit(PadA);
        Is(v.Shown() == 1, "the first kind on", v.Shown());
        r.Hit(PadB);
        Is(!v.PanelOpen() && !v.want_close, "B: closes the list only");
        r.Hit(PadLB);
        r.Hit(PadUp);
        Is(v.Row() == 4, "LB menu: up wraps round", v.Row());
        r.Hit(PadDown);
        r.Hit(PadDown);
        r.Hit(PadA);
        Is(!v.Sea(), "A: sea off");
        r.Hit(PadB);
        const float x = v.CenterX();
        v.SetList(List::Points);
        f = {};
        f.lx = 1;
        for (int i = 0; i < 20; ++i) r.Frame(f, .016f);
        Is(v.CenterX() == x, "the map rests under a list");
        r.Hit(PadB);
        io.AddKeyEvent(ImGuiKey_F, true);
        r.Frame({}, .016f);
        Is(!v.ByPad(), "a key: keyboard hints");
        io.AddKeyEvent(ImGuiKey_F, false);
        r.Hit(PadY);
        Is(v.ByPad(), "a button: pad hints");
        io.AddMousePosEvent(100, 100);
        r.Frame({}, .016f);
        r.Hit(PadY);
        io.AddMousePosEvent(102, 100);
        r.Frame({}, .016f);
        Is(v.ByPad(), "a mouse nudged by 2 px changes nothing");
        for (int i = 0; i < 5; ++i) {
            io.AddMousePosEvent(110.f + i * 10, 100);
            r.Frame({}, .016f);
        }
        Is(!v.ByPad(), "a mouse moved: keyboard hints");
        io.AddKeyEvent(ImGuiKey_Escape, true);
        r.Frame({}, .016f);
        Is(v.want_close, "Esc closes");
        io.AddKeyEvent(ImGuiKey_Escape, false);
        v.want_close = false;
        r.Hit(PadB);
        Is(v.want_close, "B closes");
    }
    // lamps, travel, beacons, markers
    {
        Rig r(d);
        auto &v = r.v;
        r.Hit(PadY);
        Is(v.Listing() == List::Lamps, "Y: the lamps, also when none can be told");
        r.Hit(PadA);
        Is(v.Asking() == Ask::None && v.want_travel < 0, "nothing to choose in an empty list");
        r.Hit(PadB);
        size_t lit = 0;
        for (const Lamp &l : d.lamps) lit += l.flag % 20 == 0;
        v.progress.Lamps([&](uint32_t f) { return int(f % 20 == 0 || f == 9401 || f % 1000 >= 700); });
        lit = 0;
        for (size_t i = 0; i < d.lamps.size(); ++i) lit += v.progress.Lamp(i) == 1;
        r.Hit(PadY);
        const float x = v.CenterX(), y = v.CenterY();
        r.Hit(PadDown);
        for (int i = 0; i < 60; ++i) r.Frame({}, .016f);
        Is(lit > 5 && (v.CenterX() != x || v.CenterY() != y), "the map goes to the lamp chosen in the list",
           double(lit));
        r.Hit(PadA);
        Is(v.Asking() == Ask::Travel, "A: asks");
        r.Hit(PadA);
        Is(v.want_travel < 0 && v.Asking() == Ask::None, "no travel while the game does not offer it");
        r.Hit(PadA);
        v.travel = TravelState::Boss;
        r.Hit(PadA);
        Is(v.want_travel < 0, "nor in a boss fight");
        v.travel = TravelState::Ready;
        r.Hit(PadA);
        r.Hit(PadB);
        Is(v.want_travel < 0 && v.Asking() == Ask::None && v.PanelOpen(), "B: no travel, back to the list");
        const int row = v.Row();
        r.Hit(PadA);
        r.Hit(PadA);
        int n = -1, want = -1;
        for (size_t i = 0; i < d.lamps.size(); ++i)
            if (v.progress.Lamp(i) == 1 && ++n == row) want = int(i);
        Is(v.want_travel == want && want >= 0, "A, A: travel to the lamp of that row", v.want_travel, want);
        v.want_travel = -1;
        v.Busy("...");
        r.Hit(PadB);
        r.Hit(PadA);
        Is(!v.want_close && v.pins.beacons.empty(), "no input during the travel");
        v.Busy("");
        const Lamp &q = d.lamps[want];
        v.SetPage(d.groups[q.group].page);
        v.SetZoom(4);
        v.SetCenter(q.x, q.y);
        r.Hit(PadA);
        Is(v.Asking() == Ask::Travel, "A on a lit lamp of the map: asks");
        r.Hit(PadB);
        for (int i = 0; i < 6; ++i) {
            v.SetCenter(q.x + 60 + i * 30, q.y);
            r.Hit(PadA);
        }
        Is(v.pins.beacons.size() == 5, "A elsewhere: beacons, five at most", double(v.pins.beacons.size()));
        v.SetCenter(q.x + 60, q.y);
        r.Hit(PadA);
        Is(v.pins.beacons.size() == 4, "A on a beacon takes it away", double(v.pins.beacons.size()));
        r.Hit(PadX);
        Is(v.Asking() == Ask::Stamp, "X: choose a seal");
        r.Hit(PadLeft);
        r.Hit(PadA);
        Is(v.pins.markers.size() == 1 && v.pins.markers[0].stamp == 9 &&
               std::fabs(v.pins.markers[0].x - q.x - 60) < .01f,
           "left wraps round, A places it there", v.pins.markers.empty() ? 0 : v.pins.markers[0].x, q.x + 60);
        r.Hit(PadX);
        Is(v.pins.markers.empty(), "X on a marker takes it away");
        PadFrame f;
        f.pressed = PadX;
        r.Frame(f, .016f);
        f = {};
        f.lx = 1;
        const float cx = v.CenterX();
        for (int i = 0; i < 20; ++i) r.Frame(f, .016f);
        Is(v.CenterX() == cx && v.pins.stamp == 0, "the stick chooses once, the map rests", v.pins.stamp);
        r.Hit(PadB);
        Is(v.pins.markers.empty() && !v.want_close, "B: no marker, the map stays");
        // the mouse: a click acts, a drag moves
        io.AddMousePosEvent(1720, 720);
        for (int i = 0; i < 6; ++i) {
            io.AddMousePosEvent(1700.f + i * 4, 720);
            r.Frame({}, .016f);
        }
        const auto button = [&](int b, bool on) {
            io.AddMouseButtonEvent(b, on);
            r.Frame({}, .016f);
        };
        v.SetCenter(q.x + 900, q.y);
        const size_t had = v.pins.beacons.size();
        button(0, true);
        for (int i = 0; i < 6; ++i) {
            io.AddMousePosEvent(1720.f + i * 20, 720);
            r.Frame({}, .016f);
        }
        button(0, false);
        Is(v.pins.beacons.size() == had && v.CenterX() < q.x + 899, "a drag moves the map and places nothing");
        button(0, true);
        button(0, false);
        Is(v.pins.beacons.size() == had + 1, "a click places a beacon");
        button(1, true);
        button(1, false);
        Is(v.Asking() == Ask::Stamp, "a right click: a marker");
        const auto key = [&](ImGuiKey k) {
            io.AddKeyEvent(k, true);
            r.Frame({}, .016f);
            io.AddKeyEvent(k, false);
            r.Frame({}, .016f);
        };
        key(ImGuiKey_RightArrow);
        key(ImGuiKey_Enter);
        Is(v.pins.markers.size() == 1 && v.pins.markers[0].stamp == 1, "arrow and Enter choose it", v.pins.stamp);
        key(ImGuiKey_L);
        key(ImGuiKey_Escape);
        Is(!v.PanelOpen() && !v.want_close, "Esc: closes the list first");
        r.Hit(PadLB);
        r.Hit(PadUp);
        r.Hit(PadA);
        r.Hit(PadB);
        Is(!v.pins.beacons.empty(), "remove all: B keeps them");
        r.Hit(PadA);
        r.Hit(PadA);
        Is(v.pins.beacons.empty() && v.pins.markers.empty(), "remove all: A, A removes them");
    }
    std::printf("%d failed\n", bad);
    return bad != 0;
}
