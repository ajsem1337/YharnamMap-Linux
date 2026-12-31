// SPDX-License-Identifier: GPL-3.0-or-later
#include "compass.h"
#include "ui.h"
#include <cmath>
namespace ym {
static constexpr float kDegree = 2.5f;                // canvas pixels for each
static constexpr float kPi = 3.14159265f, kOut = 210; // where all has faded away
float Compass::Bearing(float dx, float dy) { return std::atan2(dx, -dy) * 180 / kPi; }
float Compass::Fade(float x) { return 1 - Smooth(109.2f, kOut, std::fabs(x)); }
static float Turn(float to, float from) { return std::remainder(to - from, 360.f); } // -180..180
void Compass::Around(const Look &l, int page, float x, float y, const MapData &d, const MapView &v,
                     const FlagReader &flag) {
    struct Found {
        int mark;
        float far, rank;
    };
    std::vector<Found> all;
    for (size_t i = 0; i < d.marks.size(); ++i) {
        const Mark &m = d.marks[i];
        if (d.groups[m.group].page != page || !v.Kinds().count(m.kind)) continue;
        const float far = std::hypot(m.x - x, m.y - y), dh = std::fabs(m.h - l.me.y);
        if (far <= 48 && dh < 14) all.push_back({int(i), far, far + 1.5f * dh});
    }
    std::sort(all.begin(), all.end(), [](const Found &a, const Found &b) { return a.rank < b.rank; });
    near_.clear();
    for (const Found &f : all) { // what is taken, or not there, is no reason to go
        const MarkState s = Progress::Judge(d.marks[f.mark].cond, flag);
        if (s.here && !s.done) near_.push_back({f.mark, f.far});
        if (near_.size() == 7) break;
    }
    std::reverse(near_.begin(), near_.end()); // the nearest on top
}
bool Compass::Update(const Look &l, const MapData &d, const MapView &v, const FlagReader &flag, double now) {
    const Pins &p = v.pins;
    // Steps too small to be seen are none: a camera at rest costs no drawing.
    const float heading = std::fmod(std::round(l.heading * 40) / 40 + 360, 360.f);
    std::vector<Item> items;
    items.reserve(items_.size() + 1);
    const auto put = [&](Kind k, int i, float bearing, float alpha, int step = 0) {
        const float x = std::round(Turn(bearing, l.heading) * kDegree * 16) / 16;
        alpha = std::round(alpha * Fade(x) * 64) / 64;
        if (alpha > 0) items.push_back({k, i, x, alpha, step});
    };
    const int g = l.me.valid ? d.GroupAt(l.me.block, l.me.x, l.me.z) : -1;
    const int page = g < 0 ? -1 : d.groups[g].page;
    const float x = g < 0 ? 0 : d.groups[g].ox - l.me.z, y = g < 0 ? 0 : d.groups[g].oy - l.me.x;
    const auto to = [&](Kind k, int i, float px, float py) {
        const float dx = px - x, dy = py - y;
        if (std::hypot(dx, dy) >= 2) put(k, i, Bearing(dx, dy), 1); // standing on it there is no way to it
    };
    if (g >= 0 && p.compass_points) {
        if (now - looked_ > .4 || now < looked_) {
            looked_ = now;
            Around(l, page, x, y, d, v, flag);
        }
        for (const Near &n : near_) {
            const Mark &m = d.marks[n.mark];
            const float dx = m.x - x, dy = m.y - y, far = std::hypot(dx, dy), dh = m.h - l.me.y;
            if (far >= 2 && d.groups[m.group].page == page)
                put(Kind::Point, m.kind, Bearing(dx, dy), 1 - .6f * std::clamp((far - 8) / 40, 0.f, 1.f),
                    dh > 3.5f    ? 1
                    : dh < -3.5f ? -1
                                 : 0);
        }
    } else
        looked_ = -1e9;
    if (g >= 0 && p.compass_markers)
        for (const Pin &m : p.markers)
            if (m.page == page) to(Kind::Marker, m.stamp, m.x, m.y);
    if (p.compass_echoes && l.echoes.on && l.me.valid) {
        const Echoes &e = l.echoes;
        const int eg = d.GroupAt(e.block, e.x, e.z);
        if (g >= 0 && eg >= 0) {
            if (d.groups[eg].page == page) to(Kind::Echoes, 0, d.groups[eg].ox - e.z, d.groups[eg].oy - e.x);
        } else if (e.block == l.me.block) // a place the map does not have: straight from the world
            to(Kind::Echoes, 0, x + l.me.z - e.z, y + l.me.x - e.x);
    }
    if (g >= 0 && p.compass_beacons)
        for (size_t i = 0; i < p.beacons.size(); ++i)
            if (p.beacons[i].page == page) to(Kind::Beacon, int(i), p.beacons[i].x, p.beacons[i].y);
    if (heading == heading_ && items == items_) return false;
    heading_ = heading;
    items_ = std::move(items);
    return true;
}
void Compass::Draw(ImDrawList *l, const MapView &v, float k) const {
    const auto at = [&](float x, float y) { return ImVec2{(kHalf + x) * k, (y - kTop) * k}; };
    // A sprite at so much of its size, `foot` of its height above the point.
    const auto icon = [&](const char *n, float x, float y, float size, float alpha, float foot = .5f) {
        const Sprite *s = v.Data().Find(n);
        if (!s) return;
        const float w = s->w * size, h = s->h * size;
        v.Image(l, *s, at(x - w / 2, y - h * foot), at(x + w / 2, y + h * (1 - foot)), Rgba(255, 255, 255, alpha));
    };
    if (const Sprite *b = v.Data().Find("BAND")) v.Image(l, *b, at(-260, 30), at(260, 98), Rgba(255, 255, 255, .42f));
    icon("BAR", 0, 74, .6f, 1);
    for (int a = 0; a < 360; a += 15) {
        const float x = Turn(float(a), heading_) * kDegree, f = Fade(x);
        if (f <= 0) continue;
        const float h = a % 90 == 0 ? 9 : a % 45 == 0 ? 7 : 4;
        const ImVec2 c = at(x, 74);
        const float t = std::max(1.f, 1.6f * k) / 2;
        l->AddRectFilled({c.x - t - k, c.y - (h + 1) * k}, {c.x + t + k, c.y + (h + 1) * k}, Rgba(8, 10, 12, f * .45f));
        l->AddRectFilled({c.x - t, c.y - h * k}, {c.x + t, c.y + h * k}, Rgba(214, 212, 200, f * .8f));
        if (a % 90 == 0) {
            static const char *const name[] = {"N", "E", "S", "W"};
            v.Text(l, at(x, 43), (a ? 25 : 28) * k, a ? Rgba(214, 212, 200, f) : Rgba(240, 233, 212, f), name[a / 90],
                   .5f, .5f);
        }
    }
    icon("PENDANT", 0, 71, .46f, 1);
    for (const Item &i : items_) switch (i.kind) {
        case Kind::Point:
            icon(("PT_" + v.Data().kinds[i.i]).c_str(), i.x, 98, .235f, i.alpha);
            if (i.step) icon(i.step > 0 ? "ARROW_UP" : "ARROW_DOWN", i.x, 120, .2f, i.alpha);
            break;
        case Kind::Marker: icon(("SEAL_" + std::to_string(i.i)).c_str(), i.x, 97, .27f, i.alpha); break;
        case Kind::Echoes: icon("ECHOES", i.x, 96, .32f, i.alpha); break;
        case Kind::Beacon:
            static const char *const number[] = {"I", "II", "III", "IV", "V"};
            icon("BEACON", i.x, 86, .19f, i.alpha, .86f);
            v.Text(l, at(i.x, 104), 17 * k, Rgba(198, 214, 255, i.alpha), number[std::min(i.i, 4)], .5f, .5f);
            break;
        }
}
} // namespace ym
