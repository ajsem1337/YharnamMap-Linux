// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.h"
#include "ui.h"
#include <algorithm>
#include <cmath>
namespace ym {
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
    dragging_ = pressed_ = still_ = nav_ = false;
    ask_ = Ask::None;
    busy_.clear();
    notice_left_ = 0;
    if (list_ == List::Menu || list_ == List::Lamps) list_ = List::None;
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
    pointer_ = !by_pad_              ? io.MousePos
               : list_ != List::None ? ImVec2{-FLT_MAX, -FLT_MAX}
                                     : ImVec2{size_.x * .5f, size_.y * .5f};
}
void MapView::Draw(const Player &player) {
    ImGuiIO &io = ImGui::GetIO();
    size_ = io.DisplaySize;
    ui_ = std::max(.4f, std::min(size_.y / 1440, size_.x / 1920));
    tips_.clear();
    Locate(player);
    Device();
    if (busy_.empty()) {
        Input();
        PadInput();
    }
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
    PinsOn(l);
    Hunter(l);
    Frame(l);
    if (list_ != List::None) Panel(l);
    if (busy_.empty()) Hints(l);
    Tip(l);
    if (ask_ != Ask::None) Question(l);
    Banner(l);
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
    l->AddImage(textures[pins.sea ? p.sea : p.paper], a, b);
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
    for (size_t i = 0; i < d_.marks.size(); ++i) {
        const ym::Mark &m = d_.marks[i];
        const MarkState &st = progress.Mark(i);
        if (!shown_.count(m.kind) || d_.groups[m.group].page != page_ || !st.here || (st.done && pins.hide_done))
            continue;
        const ImVec2 c = At(m.x, m.y);
        if (!Visible(c, 40)) continue;
        const int f = d_.FloorAt(m.group, m.x, m.y, m.h);
        const int lv = f < 0 ? 0 : d_.below[f].rank;
        const float h = (26 + 14 * Smooth(1.2f, 4, zoom_)) * ui_, alpha = lv == level_ ? 1 : .38f;
        const std::string what = m.text.empty() ? KindLabel(d_.kinds[m.kind], pl_) : m.text, how = Status(i);
        put(("PT_" + d_.kinds[m.kind]).c_str(), c, h,
            alpha * (st.done    ? .42f
                     : st.later ? .62f
                                : 1),
            how.empty() ? what : what + "\n" + how);
        if (st.done) { // a tick on it
            const ImVec2 t[3] = {
                {c.x - h * .02f, c.y + h * .22f}, {c.x + h * .16f, c.y + h * .40f}, {c.x + h * .48f, c.y - h * .06f}};
            l->AddPolyline(t, 3, Rgba(8, 10, 12, alpha * .9f), 0, h * .20f);
            l->AddPolyline(t, 3, Rgba(178, 214, 128, alpha), 0, h * .10f);
        }
    }
    for (size_t i = 0; i < d_.lamps.size(); ++i) {
        const Lamp &q = d_.lamps[i];
        const bool unlit = progress.Lamp(i) == 0;
        if (d_.groups[q.group].page != page_ || (unlit && pins.hide_unlit)) continue;
        const ImVec2 c = At(q.x, q.y);
        const float h = (38 + 16 * Smooth(1.2f, 4.5f, zoom_)) * ui_, a = Smooth(4.6f, 5.6f, zoom_);
        put("LAMP", c, h, unlit ? .4f : 1, unlit ? q.name + (pl_ ? "\nNieodkryta" : "\nNot lit yet") : q.name);
        if (a > 0 && Visible(c, 300))
            Text(l, {c.x, c.y + h * .56f}, 23 * ui_, Rgba(206, 218, 232, unlit ? a * .5f : a), q.name, .5f, 0);
    }
}
// Off the screen: the place at its edge, and the way there.
ImVec2 MapView::AtEdge(ImVec2 c, float m, float &dx, float &dy) const {
    const float vx = c.x - size_.x * .5f, vy = c.y - size_.y * .5f, n = std::max(1.f, std::hypot(vx, vy));
    const float k = std::min((size_.x * .5f - m) / std::max(1.f, std::fabs(vx)),
                             (size_.y * .5f - m) / std::max(1.f, std::fabs(vy)));
    dx = vx / n;
    dy = vy / n;
    return {size_.x * .5f + vx * k, size_.y * .5f + vy * k};
}
void MapView::PinsOn(ImDrawList *l) {
    const Target over = Under(kBeacon | kMarker);
    for (int i = 0; i < int(pins.markers.size()); ++i) {
        const Pin &p = pins.markers[i];
        const ImVec2 c = At(p.x, p.y);
        if (p.page != page_ || !Visible(c, 60)) continue;
        const bool on = over.kind == kMarker && over.i == i;
        Icon(l, ("SEAL_" + std::to_string(p.stamp)).c_str(), c, (on ? 58 : 50) * ui_,
             Rgba(255, 255, 255, p.level == level_ ? 1 : .55f));
    }
    for (int i = 0; i < int(pins.beacons.size()); ++i) {
        const Pin &p = pins.beacons[i];
        if (p.page != page_) continue;
        ImVec2 c = At(p.x, p.y);
        const float m = 64 * ui_;
        if (Visible(c, -m * .5f)) {
            const float h = (over.kind == kBeacon && over.i == i ? 170 : 150) * ui_; // its foot stands on the place
            Icon(l, "BEACON", {c.x, c.y - h * .39f}, h);
            continue;
        }
        float dx, dy;
        c = AtEdge(c, m, dx, dy);
        const float r = 13 * ui_;
        l->AddCircleFilled(c, r * 1.5f, Rgba(10, 14, 24, .75f), 24);
        l->AddCircle(c, r * 1.5f, Rgba(150, 178, 240, .9f), 24, 2 * ui_);
        l->AddTriangleFilled(
            {c.x + dx * r, c.y + dy * r}, {c.x - dx * r * .7f - dy * r * .8f, c.y - dy * r * .7f + dx * r * .8f},
            {c.x - dx * r * .7f + dy * r * .8f, c.y - dy * r * .7f - dx * r * .8f}, Rgba(198, 214, 255));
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
    if (out) c = AtEdge(c, m, dx, dy); // pointing to the hunter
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
    Icon(l, "ROSE", {size_.x - PanelWidth() - 128 * ui_, size_.y - 200 * ui_}, 210 * ui_, Rgba(255, 255, 255, .92f));
}
void MapView::Tip(ImDrawList *l) {
    if (!tips_.empty() && ask_ == Ask::None) {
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
