// SPDX-License-Identifier: GPL-3.0-or-later
// What the compass shows and where, on a small map made here. Needs no map data.
#include "../src/compass.h"
#include <cmath>
#include <cstdio>
#include <map>
using namespace ym;
using Kind = Compass::Kind;
static int bad = 0;
static void Is(bool ok, const char *what, float got = 0) {
    std::printf("%s  %s (%g)\n", ok ? "ok  " : "FAIL", what, got);
    bad += !ok;
}
int main() {
    MapData d;
    d.kinds = {"BOSS", "KEY"};
    // Two lands on one sheet, set far apart in the world, and a third on another sheet.
    d.groups.push_back({0, 1000, 1000, 0x15000000, -500, -500, 500, 500, {}, 0, 0});
    d.groups.push_back({0, 1300, 1000, 0x18000000, -500, -500, 500, 500, {}, 0, 0});
    d.groups.push_back({1, 1000, 1000, 0x20000000, -500, -500, 500, 500, {}, 0, 0});
    const auto mark = [&](int kind, int group, float x, float y, float h, uint32_t done) {
        ym::Mark m{};
        m.kind = kind;
        m.group = group;
        m.x = x;
        m.y = y;
        m.h = h;
        if (done) m.cond.done = {done};
        d.marks.push_back(m);
    };
    MapView v(d, false);
    std::map<uint32_t, int> set;
    const FlagReader flag = [&](uint32_t id) { return set.count(id) ? set[id] : 0; };
    double now = 10;
    Look l;
    l.me = {true, 0x15000000, 0, 0, 0, 0}; // on the map at 1000, 1000
    const auto items = [&](Compass &c) { return c.Update(l, d, v, flag, now += 1), c.Items(); };
    const auto only = [&](Kind k) {
        Compass c;
        const auto a = items(c);
        return a.size() == 1 && a[0].kind == k ? a[0].x : NAN;
    };
    Is(Compass::Bearing(0, -1) == 0 && Compass::Bearing(1, 0) == 90 && std::fabs(Compass::Bearing(0, 1)) == 180 &&
           Compass::Bearing(-1, 0) == -90,
       "up on the map is north, right is east");
    Is(Compass::Scale(1920, 1080) == 1 && std::fabs(Compass::Scale(3440, 1440) - 4 / 3.f) < 1e-5f &&
           std::fabs(Compass::Scale(1280, 800) - 2 / 3.f) < 1e-5f,
       "as large on 21:9 as on 16:9 of that height; 16:10 by its width");

    v.pins.beacons = {{0, 0, 0, 1000, 900}}; // north
    Is(only(Kind::Beacon) == 0, "a beacon ahead: in the middle", only(Kind::Beacon));
    l.heading = 30;
    Is(only(Kind::Beacon) == -75, "turned right by 30: it goes left by 75", only(Kind::Beacon));
    l.heading = 350;
    Is(only(Kind::Beacon) == 25, "across north, the short way", only(Kind::Beacon));
    l.heading = 180;
    Is(std::isnan(only(Kind::Beacon)), "behind: not shown");
    l.heading = 0;
    v.pins.beacons[0].page = 1;
    Is(std::isnan(only(Kind::Beacon)), "on another sheet: not shown");
    v.pins.beacons[0] = {0, 0, 0, 1000, 999};
    Is(std::isnan(only(Kind::Beacon)), "underfoot: not shown");
    v.pins.beacons[0] = {0, 0, 0, 1000, 900};
    l.me.x = 50; // the world's +x is north: closer to it
    l.me.z = 50; // and +z is west
    Is(std::fabs(only(Kind::Beacon) - 112.5f) < .1f, "north and west of the start: now to the right",
       only(Kind::Beacon));
    l.me.x = l.me.z = 0;
    v.pins.compass_beacons = false;
    v.pins.markers = {{0, 0, 3, 1100, 900}};
    Is(std::fabs(only(Kind::Marker) - 112.5f) < .1f, "beacons off: the marker alone, north-east", only(Kind::Marker));
    v.pins.compass_markers = false;
    Is(std::isnan(only(Kind::Marker)), "markers off");

    l.echoes = {true, 0x15000000, 100, 0, 0};
    Is(only(Kind::Echoes) == 0, "echoes to the world's +x: north", only(Kind::Echoes));
    l.echoes = {true, 0x15000000, 100, 0, -10};
    Is(only(Kind::Echoes) > 5, "a little to -z: a little east", only(Kind::Echoes));
    l.heading = 90;
    l.echoes = {true, 0x18000000, 0, 0, 0};
    Is(only(Kind::Echoes) == 0, "in the next land: by the map, east", only(Kind::Echoes));
    l.echoes.block = 0x20000000;
    Is(std::isnan(only(Kind::Echoes)), "on another sheet: not shown");
    l.echoes.block = 0x77000000;
    Is(std::isnan(only(Kind::Echoes)), "in a place unknown: not shown");
    l.me.block = 0x77000000;
    l.heading = 0;
    l.echoes.x = 30;
    Is(only(Kind::Echoes) == 0, "both in the same place off the map: straight there", only(Kind::Echoes));
    l.me.block = 0x15000000;
    v.pins.compass_echoes = false;
    Is(std::isnan(only(Kind::Echoes)), "echoes off");

    mark(0, 0, 1000, 980, 0, 1);  // a boss, 20 m
    mark(1, 0, 1000, 970, 5, 2);  // a key, 30 m, higher
    mark(1, 0, 1000, 990, 40, 3); // floors above
    mark(1, 0, 1000, 900, 0, 4);  // too far
    v.pins.kinds = {"BOSS", "KEY"};
    v.Bind();
    Compass off;
    Is(items(off).empty(), "points are off at first");
    v.pins.compass_points = true;
    Compass c;
    auto a = items(c);
    Is(a.size() == 2 && a[0].i == 1 && a[0].step == 1 && a[1].i == 0 && a[1].step == 0 && a[0].alpha < a[1].alpha,
       "the two near ones: the nearest on top, the higher with an arrow, paler with distance", float(a.size()));
    v.pins.kinds = {"KEY"};
    v.Bind();
    Is(items(c).size() == 1, "only the kinds switched on in the legend");
    set[2] = 1;
    Is(items(c).empty(), "taken: not shown");
    for (int i = 0; i < 20; ++i) mark(1, 0, 1000 + i, 980, 0, 0);
    Is(items(c).size() == 7, "seven at most", float(c.Items().size()));

    Is(!c.Update(l, d, v, flag, now += 1), "nothing changed: nothing to draw");
    l.heading += .005f;
    Is(!c.Update(l, d, v, flag, now), "a turn too small to be seen: neither");
    l.heading += .1f;
    Is(c.Update(l, d, v, flag, now), "a turn: drawn");
    std::printf("%d failed\n", bad);
    return bad != 0;
}
