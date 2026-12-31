// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.h"
#include <algorithm>
#include <cmath>
namespace ym {
static ImU32 Rgba(int r, int g, int b, float a = 1) { return IM_COL32(r, g, b, int(std::clamp(a, 0.f, 1.f) * 255)); }
static float Smooth(float a, float b, float x) {
    x = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return x * x * (3 - 2 * x);
}
struct KindName {
    const char *id, *pl, *en;
};
static const KindName kKinds[] = {{"BOSS", "Bossowie", "Bosses"},
                                  {"HUNTER", "Tropiciele", "Hunters"},
                                  {"NIGHTMARE", "Koszmary", "Nightmares"},
                                  {"PERSON", "Postacie", "People"},
                                  {"KEY", "Klucze", "Keys"},
                                  {"BADGE", "Odznaki", "Badges"},
                                  {"LAMP", "Lampy", "Lamps"},
                                  {"DOOR", "Drzwi", "Doors"},
                                  {"NOTE", "Notatki", "Notes"},
                                  {"INSIGHT", "Wgląd", "Insight"},
                                  {"WEAPON", "Broń", "Weapons"},
                                  {"ATTIRE", "Ubiór", "Attire"},
                                  {"TOOL", "Narzędzia", "Tools"},
                                  {"RUNE", "Runy", "Runes"},
                                  {"GEM", "Krwawe klejnoty", "Blood gems"},
                                  {"STONE", "Kamienie krwi", "Blood stones"},
                                  {"ECHOES", "Tętnienia krwi", "Blood echoes"},
                                  {"VIAL", "Fiolki i pociski", "Vials and bullets"},
                                  {"SUPPLY", "Zapasy", "Supplies"},
                                  {"RITUAL", "Materiały rytualne", "Ritual materials"}};
static std::string KindLabel(const std::string &id, bool pl) {
    for (const auto &k : kKinds)
        if (id == k.id) return pl ? k.pl : k.en;
    return id;
}

void MapView::Locate(const Player &p) {
    Spot s;
    if (p.valid) {
        s.group = d_.GroupAt(p.block, p.x, p.z);
        if (s.group >= 0) {
            const Group &g = d_.groups[s.group];
            s.on = true;
            s.page = g.page;
            s.x = g.ox - p.z;
            s.y = g.oy - p.x;
            s.h = p.y;
            s.floor = d_.FloorAt(s.group, s.x, s.y, s.h);
            s.level = s.floor < 0 ? 0 : d_.below[s.floor].rank;
            // The character's yaw points backwards; the map's x is -z and its y is -x of the world.
            s.dx = std::cos(p.yaw);
            s.dy = std::sin(p.yaw);
        }
    }
    me_ = s;
}
void MapView::SetPage(int page) {
    page_ = std::clamp(page, 0, int(d_.pages.size()) - 1);
    follow_ = false;
    auto_level_ = false;
    level_ = 0;
    Fit();
}
void MapView::Fit() {
    const Page &p = d_.pages[page_];
    const float w = size_.x > 0 ? size_.x / ui_ : 2560, h = 1440;
    cx_ = gx_ = (p.x0 + p.x1) * .5f;
    cy_ = gy_ = (p.y0 + p.y1) * .5f;
    zoom_ = goal_zoom_ = std::min(w / (p.x1 - p.x0), h / (p.y1 - p.y0)) * .97f;
    follow_ = false;
}
void MapView::Open(const Player &p) {
    Locate(p);
    want_close = false;
    dragging_ = menu_ = still_ = false;
    pad_ = {};
    vx_ = vy_ = vz_ = repeat_ = 0;
    held_ = 0;
    if (me_.on) {
        page_ = me_.page;
        cx_ = gx_ = me_.x;
        cy_ = gy_ = me_.y;
        zoom_ = goal_zoom_ = 4.2f;
        follow_ = auto_level_ = true;
        level_ = me_.level;
    }
}
int MapView::MaxLevel() const {
    int m = 0;
    for (const Below &b : d_.below)
        if (b.page == page_) m = std::max(m, b.rank);
    return m;
}
void MapView::Image(ImDrawList *l, const Sprite &s, ImVec2 a, ImVec2 b, ImU32 c) const {
    const Texture &t = d_.textures[s.tex];
    l->AddImage(textures[s.tex], a, b, {s.x / t.w, s.y / t.h}, {(s.x + s.w) / t.w, (s.y + s.h) / t.h}, c);
}
void MapView::Icon(ImDrawList *l, const char *n, ImVec2 c, float h, ImU32 col) const {
    if (const Sprite *s = d_.Find(n)) {
        const float w = h * s->w / s->h;
        Image(l, *s, {c.x - w / 2, c.y - h / 2}, {c.x + w / 2, c.y + h / 2}, col);
    }
}
ImVec2 MapView::Measure(float px, const std::string &t) const {
    return font->CalcTextSizeA(px, FLT_MAX, 0, t.c_str(), t.c_str() + t.size());
}
void MapView::Text(ImDrawList *l, ImVec2 p, float px, ImU32 c, const std::string &t, float ax, float ay,
                   float halo) const {
    px = std::max(8.f, std::round(px));
    const ImVec2 m = Measure(px, t);
    p.x = std::round(p.x - m.x * ax);
    p.y = std::round(p.y - m.y * ay);
    const float a = float(c >> 24) / 255;
    const char *b = t.c_str(), *e = b + t.size();
    if (halo > 0)
        for (int ring = 2; ring >= 1; --ring) {
            const float r = ring * std::max(1.f, px * .045f) * halo;
            const ImU32 k = Rgba(8, 10, 12, a * (ring == 2 ? .22f : .55f));
            for (int i = 0; i < 8; ++i)
                l->AddText(font, px, {p.x + std::cos(i * .7854f) * r, p.y + std::sin(i * .7854f) * r}, k, b, e);
        }
    l->AddText(font, px, p, c, b, e);
}
void MapView::Input() {
    ImGuiIO &io = ImGui::GetIO();
    const float k = zoom_ * ui_;
    const float panel_x = size_.x - 430 * ui_;
    const bool on_panel = (panel_ || menu_) && io.MousePos.x > panel_x;
    if (io.MouseWheel != 0 && !on_panel) {
        const float z0 = goal_zoom_;
        goal_zoom_ = std::clamp(goal_zoom_ * std::pow(1.22f, io.MouseWheel), MinZoom(), 14.f);
        // What is under the pointer stays there; while following, the hunter does.
        if (!follow_ && io.MousePos.x > -1e6f) {
            const float ox = (io.MousePos.x - size_.x * .5f) / ui_, oy = (io.MousePos.y - size_.y * .5f) / ui_;
            gx_ += ox * (1 / z0 - 1 / goal_zoom_);
            gy_ += oy * (1 / z0 - 1 / goal_zoom_);
        }
    }
    if (ImGui::IsMouseClicked(0) && !on_panel) dragging_ = true;
    if (!ImGui::IsMouseDown(0)) dragging_ = false;
    if (dragging_ && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        follow_ = false;
        cx_ -= io.MouseDelta.x / k;
        cy_ -= io.MouseDelta.y / k;
        gx_ = cx_;
        gy_ = cy_;
    }
    const float step = 900 * io.DeltaTime / zoom_;
    auto pan = [&](ImGuiKey a, float x, float y) {
        if (ImGui::IsKeyDown(a)) {
            follow_ = false;
            gx_ += x * step;
            gy_ += y * step;
        }
    };
    pan(ImGuiKey_LeftArrow, -1, 0);
    pan(ImGuiKey_RightArrow, 1, 0);
    pan(ImGuiKey_UpArrow, 0, -1);
    pan(ImGuiKey_DownArrow, 0, 1);
    auto hit = [](ImGuiKey a) { return ImGui::IsKeyPressed(a, false); };
    if (hit(ImGuiKey_Escape)) want_close = true;
    if (hit(ImGuiKey_Space)) Center();
    if (hit(ImGuiKey_Q)) {
        auto_level_ = false;
        level_ = std::max(0, level_ - 1);
    }
    if (hit(ImGuiKey_E)) {
        auto_level_ = false;
        level_ = std::min(MaxLevel(), level_ + 1);
    }
    if (hit(ImGuiKey_Tab)) SetPage((page_ + 1) % int(d_.pages.size()));
    if (hit(ImGuiKey_F)) Fit();
    if (hit(ImGuiKey_V)) sea_ = !sea_;
    if (hit(ImGuiKey_G)) {
        panel_ = !panel_;
        menu_ = false;
        row_ = 0;
    }
}
float MapView::MinZoom() const {
    const Page &p = d_.pages[page_];
    return std::min(1440 / (p.y1 - p.y0), size_.x / ui_ / (p.x1 - p.x0)) * .8f;
}
void MapView::Center() {
    if (!me_.on) return;
    page_ = me_.page;
    follow_ = auto_level_ = true;
    goal_zoom_ = std::max(goal_zoom_, 4.2f);
}
// The last device used: any press; the mouse only when really moved, the sticks only past their dead zone.
void MapView::Device() {
    const ImGuiIO &io = ImGui::GetIO();
    bool keys = io.MouseWheel != 0;
    for (int b = 0; b < 3; ++b) keys |= ImGui::IsMouseClicked(b);
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_GamepadStart && !keys; ++k)
        keys = ImGui::IsKeyPressed(ImGuiKey(k), false);
    moved_ = moved_ * std::exp(-6 * io.DeltaTime) + std::fabs(io.MouseDelta.x) + std::fabs(io.MouseDelta.y);
    if (moved_ > 14 * ui_) keys = true;
    if (pad_.used) {
        by_pad_ = true;
        moved_ = 0;
        dragging_ = false;
    } else if (keys)
        by_pad_ = false;
    // With the gamepad the pointer is the middle of the screen and the map moves under it; in a list there is none.
    pointer_ = !by_pad_          ? io.MousePos
               : panel_ || menu_ ? ImVec2{-FLT_MAX, -FLT_MAX}
                                 : ImVec2{size_.x * .5f, size_.y * .5f};
}
// The buttons of the original Map of Yharnam: left stick, right stick up/down zoom, d-pad floors, L3 centre,
// R1 the Nightmare, R3 the dungeons, L1 map menu, R2 points, circle back, View close.
void MapView::PadInput() {
    const float dt = ImGui::GetIO().DeltaTime;
    const auto hit = [&](uint32_t b) { return (pad_.pressed & b) != 0; };
    const bool list = panel_ || menu_;
    if (pad_.toggle) {
        want_close = true;
        return;
    }
    if (hit(PadL3)) {
        still_ = true;
        vx_ = vy_ = 0;
    } // pressing a stick also tilts it: no movement of that
    if (pad_.lx == 0 && pad_.ly == 0) still_ = false;
    const bool push = !list && !still_ && (pad_.lx != 0 || pad_.ly != 0);
    const float mx = Glide(vx_, push ? pad_.lx * 1500 : 0, dt) / zoom_,
                my = Glide(vy_, push ? pad_.ly * 1500 : 0, dt) / zoom_;
    if (push || std::hypot(vx_, vy_) > 1) {
        if (push) follow_ = false;
        if (!follow_) {
            cx_ += mx;
            cy_ += my;
            gx_ = cx_;
            gy_ = cy_;
        }
    } else
        vx_ = vy_ = 0;
    if (const float z = Glide(vz_, pad_.down & PadR3 ? 0 : -pad_.ry * 1.9f, dt); std::fabs(z) > 1e-6f) {
        const float f = std::exp(z), lo = MinZoom();
        zoom_ = std::clamp(zoom_ * f, std::min(lo, zoom_), 14.f);
        goal_zoom_ = std::clamp(goal_zoom_ * f, lo, 14.f);
    }
    if (hit(PadRT) && !list) {
        panel_ = true;
        row_ = 0;
        return;
    }
    if (hit(PadLB) && !menu_) {
        menu_ = true;
        panel_ = false;
        row_ = 0;
        return;
    }
    if (hit(PadRB) && menu_) {
        menu_ = false;
        panel_ = true;
        row_ = 0;
        return;
    }
    if (list) { // up and down go on while held
        const int n = Rows(), dir = (pad_.down & PadDown) || pad_.ly > .45f  ? 1
                                    : (pad_.down & PadUp) || pad_.ly < -.45f ? -1
                                                                             : 0;
        int go = hit(PadDown) ? 1 : hit(PadUp) ? -1 : 0;
        if (dir != held_) {
            held_ = dir;
            repeat_ = .38f;
            if (!go) go = dir;
        } else if (dir && (repeat_ -= dt) <= 0) {
            repeat_ += .085f;
            go = dir;
        }
        if (go) row_ = (row_ + go + n) % n;
        if (hit(PadLT)) row_ = std::max(0, row_ - 5);
        if (hit(PadRT)) row_ = std::min(n - 1, row_ + 5);
        if (hit(PadB)) {
            panel_ = menu_ = false;
            held_ = 0;
        } else if (hit(PadA))
            Choose(row_);
        return;
    }
    held_ = 0;
    if (hit(PadB)) want_close = true;
    if (hit(PadL3)) Center();
    if (hit(PadUp)) {
        auto_level_ = false;
        level_ = std::max(0, level_ - 1);
    }
    if (hit(PadDown)) {
        auto_level_ = false;
        level_ = std::min(MaxLevel(), level_ + 1);
    }
    if (hit(PadRB)) SetPage(page_ == 1 ? 0 : 1);
    if (hit(PadR3)) SetPage(page_ == 2 ? 0 : 2);
}
void MapView::Draw(const Player &player) {
    ImGuiIO &io = ImGui::GetIO();
    size_ = io.DisplaySize;
    ui_ = std::max(.4f, std::min(size_.y / 1440, size_.x / 1920));
    tips_.clear();
    Locate(player);
    Device();
    Input();
    PadInput();
    pad_ = {};
    if (follow_ && me_.on) {
        if (page_ != me_.page) {
            page_ = me_.page;
            cx_ = me_.x;
            cy_ = me_.y;
        }
        gx_ = me_.x;
        gy_ = me_.y;
    }
    if (auto_level_) level_ = me_.on && me_.page == page_ ? me_.level : 0;
    const Page &p = d_.pages[page_];
    gx_ = std::clamp(gx_, p.x0, p.x1);
    gy_ = std::clamp(gy_, p.y0, p.y1);
    if (!follow_) {
        cx_ = std::clamp(cx_, p.x0, p.x1);
        cy_ = std::clamp(cy_, p.y0, p.y1);
    }
    const float e = 1 - std::exp(-14 * std::min(io.DeltaTime, .1f));
    cx_ += (gx_ - cx_) * e;
    cy_ += (gy_ - cy_) * e;
    zoom_ += (goal_zoom_ - zoom_) * e;
    ImDrawList *l = ImGui::GetBackgroundDrawList();
    Sheet(l);
    Signs(l);
    Names(l);
    Hunter(l);
    Frame(l);
    if (panel_ || menu_) Panel(l);
    Hints(l);
    Tip(l);
}
void MapView::Sheet(ImDrawList *l) {
    if (const Sprite *t = d_.Find("TABLE")) {
        const float s = 512 * ui_;
        l->AddImage(textures[t->tex], {0, 0}, size_, {0, 0}, {size_.x / s, size_.y / s});
    }
    const Page &p = d_.pages[page_];
    const ImVec2 a = At(p.x0, p.y0), b = At(p.x1, p.y1);
    for (int i = 6; i >= 1; --i) {
        const float g = i * 7 * ui_;
        l->AddRectFilled({a.x - g, a.y - g + 6 * ui_}, {b.x + g, b.y + g + 6 * ui_}, Rgba(0, 0, 0, .09f), g);
    }
    l->AddImage(textures[sea_ ? p.sea : p.paper], a, b);
    if (level_ > 0) { // a lower floor: the rest steps back
        l->AddRectFilled({std::max(a.x, 0.f), std::max(a.y, 0.f)}, {std::min(b.x, size_.x), std::min(b.y, size_.y)},
                         Rgba(7, 10, 14, .5f));
        for (const Below &q : d_.below) {
            if (q.page != page_ || q.rank != level_ || q.state > 1) continue;
            const ImVec2 c = At(q.x0, q.y0), d = At(q.x1, q.y1);
            if (d.x < 0 || d.y < 0 || c.x > size_.x || c.y > size_.y) continue;
            Image(l, q.s, c, d);
        }
    }
    for (const Link &q : d_.links) {
        if (q.page != page_) continue; // the ways between lands
        const ImVec2 c = At(q.ax, q.ay), d = At(q.bx, q.by);
        const float dx = d.x - c.x, dy = d.y - c.y, len = std::hypot(dx, dy), gap = 15 * ui_;
        if (len < gap) continue;
        for (float s = gap; s < len - gap; s += gap) {
            const ImVec2 o{c.x + dx * s / len, c.y + dy * s / len};
            if (!Visible(o, 4)) continue;
            l->AddCircleFilled(o, 3.1f * ui_, Rgba(6, 8, 10, .55f), 10);
            l->AddCircleFilled(o, 1.9f * ui_, Rgba(214, 208, 186, .8f), 10);
        }
    }
}
void MapView::Signs(ImDrawList *l) {
    const ImVec2 mouse = pointer_;
    float best = FLT_MAX; // the nearest sign under the pointer has the word
    auto put = [&](const char *n, ImVec2 c, float h, float alpha, const std::string &tip) {
        if (alpha <= 0 || !Visible(c, h)) return;
        const float far = std::hypot(mouse.x - c.x, mouse.y - c.y);
        const bool over = !tip.empty() && far < h * (by_pad_ ? .7f : .5f);
        Icon(l, n, c, over ? h * 1.14f : h, Rgba(255, 255, 255, alpha));
        if (over && far < best) {
            best = far;
            tips_.push_back({{c.x, c.y + h * .55f}, tip});
        }
    };
    const float near = Smooth(2.2f, 3.2f, zoom_);
    for (const Sign &s : d_.signs) {
        if (d_.groups[s.group].page != page_) continue;
        const ImVec2 c = At(s.x, s.y);
        if (s.kind == 0)
            put("LADDER", c, 30 * ui_, near * .95f, {});
        else if (s.kind == 1)
            put("LIFT", c, 34 * ui_, near * .95f, {});
        else
            put("WAY", c, 46 * ui_, Smooth(.7f, 1.2f, zoom_), s.name);
    }
    for (const Mark &m : d_.marks) {
        if (!shown_.count(m.kind) || d_.groups[m.group].page != page_) continue;
        const ImVec2 c = At(m.x, m.y);
        if (!Visible(c, 40)) continue;
        const int f = d_.FloorAt(m.group, m.x, m.y, m.h);
        const int lv = f < 0 ? 0 : d_.below[f].rank;
        put(("PT_" + d_.kinds[m.kind]).c_str(), c, (26 + 14 * Smooth(1.2f, 4, zoom_)) * ui_, lv == level_ ? 1 : .38f,
            m.text.empty() ? KindLabel(d_.kinds[m.kind], pl_) : m.text);
    }
    for (const Lamp &q : d_.lamps) {
        if (d_.groups[q.group].page != page_) continue;
        const ImVec2 c = At(q.x, q.y);
        const float h = (38 + 16 * Smooth(1.2f, 4.5f, zoom_)) * ui_;
        put("LAMP", c, h, 1, q.name);
        const float a = Smooth(4.6f, 5.6f, zoom_);
        if (a > 0 && Visible(c, 300)) Text(l, {c.x, c.y + h * .56f}, 23 * ui_, Rgba(206, 218, 232, a), q.name, .5f, 0);
    }
}
void MapView::Names(ImDrawList *l) {
    for (const Name &n : d_.names) {
        if (n.page != page_) continue;
        const float a =
            n.near_only ? Smooth(1.9f, 2.6f, zoom_) * (1 - Smooth(7, 9, zoom_)) : 1 - Smooth(7, 9, zoom_) * .6f;
        const ImVec2 c = At(n.x, n.y);
        if (a <= 0 || !Visible(c, 500)) continue;
        // Whole pixel sizes: each size of the letters is made once.
        const float px = std::round((n.near_only ? 27.f : 30 + 16 * Smooth(.8f, 4, zoom_)) * ui_);
        float y = c.y;
        const std::string land = "LAND_" + std::to_string(n.place);
        const float la = 1 - Smooth(2.0f, 3.0f, zoom_);
        if (n.place > 0 && !n.near_only && la > 0 && d_.Find(land))
            Icon(l, land.c_str(), {c.x, c.y - (px * .5f + 44 * ui_)}, 104 * ui_, Rgba(255, 255, 255, la));
        Text(l, {c.x, y}, px, Rgba(236, 228, 204, a), n.text, .5f, .5f, 1.25f);
    }
}
void MapView::Hunter(ImDrawList *l) {
    if (!me_.on || me_.page != page_) return;
    ImVec2 c = At(me_.x, me_.y);
    const Sprite *s = d_.Find("HUNTER");
    if (!s) return;
    const Texture &t = d_.textures[s->tex];
    const float m = 60 * ui_;
    const bool out = !Visible(c, -m);
    float dx = me_.dx, dy = me_.dy;
    if (out) { // off the screen: at its edge, pointing to the hunter
        const float vx = c.x - size_.x * .5f, vy = c.y - size_.y * .5f,
                    k = std::min((size_.x * .5f - m) / std::max(1.f, std::fabs(vx)),
                                 (size_.y * .5f - m) / std::max(1.f, std::fabs(vy)));
        c = {size_.x * .5f + vx * k, size_.y * .5f + vy * k};
        const float n = std::hypot(vx, vy);
        dx = vx / n;
        dy = vy / n;
    }
    const float h = 84 * ui_, w = h * s->w / s->h;
    const float pulse = .5f + .5f * std::sin(float(ImGui::GetTime()) * 2.6f);
    for (int i = 5; i >= 1; --i) l->AddCircleFilled(c, (15 + i * 7 + pulse * 4) * ui_, Rgba(196, 22, 24, .055f), 48);
    const float ox[4] = {-w / 2, w / 2, w / 2, -w / 2}, oy[4] = {-h * .61f, -h * .61f, h * .39f, h * .39f};
    ImVec2 q[4]; // turns about its ring
    for (int i = 0; i < 4; ++i) q[i] = {c.x - ox[i] * dy - oy[i] * dx, c.y + ox[i] * dx - oy[i] * dy};
    const ImVec2 u0{s->x / t.w, s->y / t.h}, u1{(s->x + s->w) / t.w, (s->y + s->h) / t.h};
    for (int pass = 0; pass < 2; ++pass) {
        ImVec2 r[4];
        for (int i = 0; i < 4; ++i) r[i] = pass ? q[i] : ImVec2{q[i].x + 2 * ui_, q[i].y + 3 * ui_};
        l->AddImageQuad(textures[s->tex], r[0], r[1], r[2], r[3], u0, {u1.x, u0.y}, u1, {u0.x, u1.y},
                        pass ? IM_COL32_WHITE : Rgba(0, 0, 0, .5f));
    }
}
void MapView::Frame(ImDrawList *l) {
    // Darker edges, the header with the land, the compass rose and the keys.
    const float v = 170 * ui_;
    const ImU32 k = Rgba(4, 6, 9, .72f), o = Rgba(4, 6, 9, 0);
    l->AddRectFilledMultiColor({0, 0}, {size_.x, v}, k, k, o, o);
    l->AddRectFilledMultiColor({0, size_.y - v}, size_, o, o, k, k);
    std::string title, sub;
    if (me_.on && me_.page == page_) title = d_.PlaceAt(me_.group, me_.x, me_.y, me_.h);
    if (title.empty())
        title = page_ == 0   ? "Yharnam"
                : page_ == 1 ? (pl_ ? "Koszmar Tropiciela" : "Hunter's Nightmare")
                             : (pl_ ? "Lochy Kielicha" : "Chalice Dungeons");
    if (level_ > 0)
        sub = (pl_ ? "Niższe piętro " : "Lower floor ") + std::to_string(level_);
    else if (!me_.on)
        sub = pl_ ? "Pozycja tropiciela nieznana" : "Hunter's position unknown";
    else
        sub = pl_ ? "Najwyższe piętro" : "Top floor";
    const float tp = 54 * ui_, hx = 46 * ui_, hy = 34 * ui_, hh = 126 * ui_;
    if (const Sprite *s = d_.Find("HEADER")) {
        const float w = std::max(hh * s->w / s->h, Measure(tp, title).x * 1.7f + 90 * ui_);
        Image(l, *s, {hx, hy}, {hx + w, hy + hh});
    }
    Text(l, {hx + 40 * ui_, hy + 12 * ui_}, tp, Rgba(240, 233, 212), title);
    Text(l, {hx + 42 * ui_, hy + 78 * ui_}, 26 * ui_, Rgba(172, 184, 192), sub);
    Icon(l, "ROSE", {size_.x - (panel_ || menu_ ? 560 : 128) * ui_, size_.y - 200 * ui_}, 210 * ui_,
         Rgba(255, 255, 255, .92f));
}
// One gamepad button as on an Xbox controller, on the original's blank disc and key. Returns its width.
float MapView::Glyph(ImDrawList *l, uint32_t b, float x, float y, float h, bool draw) const {
    const auto disc = [&](const char *n) {
        if (draw) Icon(l, n, {x + h / 2, y}, h);
        return h;
    };
    const auto letter = [&](const char *t, ImU32 c, float s = .62f) {
        if (draw) Text(l, {x + h / 2, y}, h * s, c, t, .5f, .5f, 0);
    };
    const auto stick = [&](const char *t, ImU32 c) {
        disc("PAD");
        if (draw) l->AddCircle({x + h / 2, y}, h * .30f, Rgba(232, 226, 208, .75f), 24, std::max(1.f, h * .045f));
        letter(t, c, .42f);
    };
    const ImU32 pale = Rgba(236, 231, 214);
    switch (b) {
    case PadA:
        disc("PAD");
        letter("A", Rgba(118, 200, 92));
        return h;
    case PadB:
        disc("PAD");
        letter("B", Rgba(232, 86, 78));
        return h;
    case PadX:
        disc("PAD");
        letter("X", Rgba(96, 150, 232));
        return h;
    case PadY:
        disc("PAD");
        letter("Y", Rgba(238, 196, 70));
        return h;
    case PadUp: return disc("PAD_UP");
    case PadDown: return disc("PAD_DOWN");
    case PadL3:
    case PadR3: {
        stick(b == PadL3 ? "L" : "R", pale);
        if (draw) {
            const float t = y - h * .55f, r = h * .13f;
            l->AddTriangleFilled({x + h / 2 - r, t - r * .6f}, {x + h / 2 + r, t - r * .6f}, {x + h / 2, t + r * .8f},
                                 pale);
        }
        return h;
    } // pressed: an arrow onto it
    case PadLeft: stick("L", pale); return h;
    case PadRight: stick("R", pale); return h; // here: the sticks themselves
    default: break;
    }
    const char *t = b == PadLB ? "LB" : b == PadRB ? "RB" : b == PadLT ? "LT" : "RT";
    const bool trigger = b == PadLT || b == PadRT;
    const float w = h * 1.34f, k = h * (trigger ? .44f : .36f);
    if (draw) {
        const ImVec2 a{x, y - k}, c{x + w, y + k};
        const float r = h * (trigger ? .36f : .24f);
        const ImDrawFlags f = trigger      ? ImDrawFlags_RoundCornersTop
                              : b == PadLB ? ImDrawFlags_RoundCornersTopLeft | ImDrawFlags_RoundCornersBottomRight
                                           : ImDrawFlags_RoundCornersTopRight | ImDrawFlags_RoundCornersBottomLeft;
        l->AddRectFilled({a.x, a.y + 2 * ui_}, {c.x, c.y + 2 * ui_}, Rgba(0, 0, 0, .5f), r, f);
        l->AddRectFilled(a, c, Rgba(26, 27, 29), r, f);
        l->AddRect(a, c, Rgba(150, 146, 132, .95f), r, f, std::max(1.f, h * .05f));
        Text(l, {x + w / 2, y}, h * .5f, pale, t, .5f, .5f, 0);
    }
    return w;
}
void MapView::Hints(ImDrawList *l) {
    struct Hint {
        const char *key;
        uint32_t b1, b2;
        const char *text;
    };
    std::vector<Hint> v;
    const auto t = [&](const char *pl, const char *en) { return pl_ ? pl : en; };
    if (!by_pad_)
        v = {{"Esc", 0, 0, t("Zamknij", "Close")},
             {pl_ ? "Spacja" : "Space", 0, 0, t("Do tropiciela", "To the hunter")},
             {"Q / E", 0, 0, t("Piętro", "Floor")},
             {"Tab", 0, 0, t("Arkusz", "Sheet")},
             {"F", 0, 0, t("Cały arkusz", "Whole sheet")},
             {"G", 0, 0, t("Punkty", "Points")},
             {"V", 0, 0, t("Morze", "Sea")}};
    else if (panel_ || menu_) {
        v = {{nullptr, PadB, 0, t("Wstecz", "Back")},
             {nullptr, PadA, 0, t("Wybierz", "Select")},
             {nullptr, PadUp, PadDown, t("Lista", "List")}};
        if (panel_) {
            v.push_back({nullptr, PadLT, PadRT, t("Szybciej", "Faster")});
            v.push_back({nullptr, PadLB, 0, t("Menu mapy", "Map menu")});
        } else
            v.push_back({nullptr, PadRB, 0, t("Punkty", "Points")});
    } else
        v = {{nullptr, PadB, 0, t("Zamknij", "Close")},
             {nullptr, PadLeft, 0, t("Przesuń", "Move")},
             {nullptr, PadRight, 0, t("Zbliżenie", "Zoom")},
             {nullptr, PadL3, 0, t("Do tropiciela", "To the hunter")},
             {nullptr, PadUp, PadDown, t("Piętro", "Floor")},
             {nullptr, PadRB, 0, page_ == 1 ? "Yharnam" : t("Koszmar", "Nightmare")},
             {nullptr, PadR3, 0, page_ == 2 ? t("Powierzchnia", "Surface") : t("Lochy", "Dungeons")},
             {nullptr, PadRT, 0, t("Punkty", "Points")},
             {nullptr, PadLB, 0, t("Menu mapy", "Map menu")}};
    const Sprite *key = d_.Find("KEY");
    const float room = size_.x - ((panel_ || menu_ ? 430 : 0) + 92) * ui_;
    float s = ui_;
    for (int pass = 0; pass < 2; ++pass) { // measured first: on a narrow screen the row shrinks to fit
        const float ts = 24 * s, gh = 48 * s, y = size_.y - 50 * ui_;
        float x = 46 * ui_;
        for (const Hint &h : v) {
            float w;
            if (h.key) {
                w = std::max(38 * s, Measure(ts, h.key).x + 22 * s);
                if (pass && key) Image(l, *key, {x, y - 19 * s}, {x + w, y + 19 * s});
                if (pass) Text(l, {x + w / 2, y}, ts * .92f, Rgba(232, 226, 208), h.key, .5f, .5f, 0);
            } else {
                w = Glyph(l, h.b1, x, y, gh, pass);
                if (h.b2) w += 3 * s + Glyph(l, h.b2, x + w + 3 * s, y, gh, pass);
            }
            x += w + (h.key ? 12 : 9) * s;
            if (pass) Text(l, {x, y}, ts, Rgba(200, 204, 204), h.text, 0, .5f, .8f);
            x += Measure(ts, h.text).x + (h.key ? 34 : 28) * s;
        }
        if (!pass && x - 46 * ui_ > room) s *= room / (x - 46 * ui_);
    }
}
int MapView::Rows() const { return menu_ ? 2 : int(d_.kinds.size()) + 1; }
void MapView::Choose(int row) {
    if (menu_) {
        if (row == 0) {
            Fit();
            menu_ = false;
        } else
            sea_ = !sea_;
        return;
    }
    if (row == 0) {
        if (shown_.size() == d_.kinds.size())
            shown_.clear();
        else
            for (size_t q = 0; q < d_.kinds.size(); ++q) shown_.insert(int(q));
    } else if (const int k = row - 1; !shown_.erase(k))
        shown_.insert(k);
}
void MapView::Panel(ImDrawList *l) {
    const float w = 430 * ui_, x0 = size_.x - w;
    const ImVec2 mouse = by_pad_ ? ImVec2{-FLT_MAX, -FLT_MAX} : ImGui::GetIO().MousePos;
    if (const Sprite *s = d_.Find("PLATE")) {
        const float t = 512 * ui_;
        l->AddImage(textures[s->tex], {x0, 0}, size_, {0, 0}, {w / t, size_.y / t}, Rgba(255, 255, 255, .96f));
    }
    l->AddLine({x0, 0}, {x0, size_.y}, Rgba(150, 140, 112, .7f), 2 * ui_);
    Text(l, {x0 + w / 2, 46 * ui_}, 36 * ui_, Rgba(240, 233, 212),
         menu_ ? (pl_ ? "Menu mapy" : "Map menu")
         : pl_ ? "Punkty na mapie"
               : "Points of interest",
         .5f, .5f);
    if (const Sprite *s = d_.Find("FILIGREE")) {
        const float fw = w * .86f, fh = fw * s->h / s->w;
        Image(l, *s, {x0 + (w - fw) / 2, 74 * ui_}, {x0 + (w + fw) / 2, 74 * ui_ + fh});
    }
    const float row = std::min(58 * ui_, (size_.y - 170 * ui_) / float(d_.kinds.size() + 1));
    float y = 132 * ui_;
    int chosen = -1;
    for (int i = 0; i < Rows(); ++i, y += row) {
        const bool over = mouse.x > x0 && mouse.y >= y - row / 2 && mouse.y < y + row / 2, here = by_pad_ && i == row_;
        if (over || here)
            l->AddRectFilled({x0 + 8 * ui_, y - row / 2}, {size_.x - 8 * ui_, y + row / 2},
                             Rgba(150, 160, 170, here ? .2f : .13f), 4 * ui_);
        if (here)
            l->AddRect({x0 + 8 * ui_, y - row / 2}, {size_.x - 8 * ui_, y + row / 2}, Rgba(206, 190, 142, .85f),
                       4 * ui_, 0, 1.6f * ui_);
        if (over && ImGui::IsMouseClicked(0)) chosen = i;
        if (menu_) {
            Text(l, {x0 + 40 * ui_, y}, 25 * ui_, Rgba(232, 226, 208),
                 i == 0 ? (pl_ ? "Cały arkusz" : "Whole sheet")
                 : pl_  ? "Morze"
                        : "Sea",
                 0, .5f, .7f);
            if (i == 1)
                Text(l, {size_.x - 34 * ui_, y}, 22 * ui_, Rgba(172, 184, 192),
                     sea_  ? (pl_ ? "tak" : "on")
                     : pl_ ? "nie"
                           : "off",
                     1, .5f, .7f);
            continue;
        }
        const bool all = i == 0;
        const int k = i - 1;
        int n = 0;
        if (!all)
            for (const Mark &m : d_.marks)
                n += m.kind == k && d_.groups[m.group].page == page_; // the first row: all of them
        const bool on = all ? shown_.size() == d_.kinds.size() : shown_.count(k) > 0;
        const float a = on ? 1 : .45f;
        if (!all) Icon(l, ("PT_" + d_.kinds[k]).c_str(), {x0 + 52 * ui_, y}, row * .82f, Rgba(255, 255, 255, a));
        Text(l, {x0 + 92 * ui_, y}, 25 * ui_, Rgba(232, 226, 208, on ? 1 : .6f),
             all ? (pl_ ? "Wszystkie" : "All") : KindLabel(d_.kinds[k], pl_), 0, .5f, .7f);
        if (!all) Text(l, {size_.x - 34 * ui_, y}, 22 * ui_, Rgba(172, 184, 192, a), std::to_string(n), 1, .5f, .7f);
    }
    if (chosen >= 0) Choose(chosen);
}
void MapView::Tip(ImDrawList *l) {
    if (!tips_.empty()) {
        const auto &[p, t] = tips_.back();
        const float px = 26 * ui_;
        const ImVec2 m = Measure(px, t);
        const float w = m.x + 44 * ui_, h = m.y + 24 * ui_;
        ImVec2 a{std::clamp(p.x - w / 2, 8.f, std::max(8.f, size_.x - w - 8)),
                 std::min(p.y + 8 * ui_, size_.y - h - 8)};
        l->AddRectFilled(a, {a.x + w, a.y + h}, Rgba(12, 15, 19, .93f), 3 * ui_);
        l->AddRect(a, {a.x + w, a.y + h}, Rgba(150, 140, 112, .75f), 3 * ui_, 0, 1.5f * ui_);
        l->AddText(font, std::round(px), {std::round(a.x + 22 * ui_), std::round(a.y + 12 * ui_)}, Rgba(238, 231, 210),
                   t.c_str());
    }
    if (Visible(pointer_, 0) && !(by_pad_ && follow_)) Icon(l, "CURSOR", pointer_, 46 * ui_);
}
} // namespace ym
