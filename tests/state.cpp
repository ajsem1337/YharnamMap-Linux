// SPDX-License-Identifier: GPL-3.0-or-later
// What is made of the game's flags, and the file of markers. Needs no map data.
#include "../src/pins.h"
#include "../src/progress.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
using namespace ym;
static int bad = 0;
static void Is(bool ok, const char *what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    bad += !ok;
}
int main(int c, char **v) {
    std::map<uint32_t, int> set; // what is not in here cannot be read
    const FlagReader flag = [&](uint32_t id) { return set.count(id) ? set[id] : -1; };
    const auto judge = [&](const Conditions &q) { return Progress::Judge(q, flag); };
    Conditions item;
    item.done = {1, 2};
    MarkState s = judge(item);
    Is(s.here && !s.known && !s.done, "unreadable: there, state unknown");
    set = {{1, 0}, {2, 0}};
    s = judge(item);
    Is(s.known && !s.done, "none set: known, not taken");
    set[2] = 1;
    Is(judge(item).done, "one of two set: taken");
    set.erase(1);
    s = judge(item);
    Is(s.known && s.done, "one set, the other unreadable: taken");
    set = {{1, 0}};
    Is(!judge(item).known, "one not set, the other unreadable: unknown");
    Is(!judge({}).known, "no flag at all (Chalice Dungeons): unknown");
    Conditions man;
    man.here = {10};
    man.untouched = {10, 11, 12};
    man.gone = {20};
    set = {{10, 0}, {11, 0}, {12, 0}, {20, 0}};
    Is(judge(man).here, "a story not begun: at the first place");
    set[11] = 1;
    Is(!judge(man).here, "gone on: no longer there");
    set[10] = 1;
    Is(judge(man).here, "his flag set: there");
    set[20] = 1;
    Is(!judge(man).here, "sent away: not there");
    set.clear();
    Is(judge(man).here, "unreadable: shown");
    Conditions two;
    two.here = {1};
    two.also = {2};
    set = {{1, 1}, {2, 0}};
    Is(!judge(two).here, "the second condition fails: not there");
    Conditions late;
    late.done = {1};
    late.after = {5};
    set = {{1, 0}, {5, 0}};
    Is(judge(late).later, "not to be had yet");
    set[5] = 1;
    Is(!judge(late).later, "now it is");

    MapData d;
    d.lamps.push_back({0, 1, 0, 0, 0, 100, "a", {200}, {300}});
    d.lamps.push_back({0, 2, 0, 0, 0, 0, "b", {}, {}});
    Progress p;
    p.Bind(d);
    set = {{100, 1}, {200, 1}, {300, 0}};
    p.Lamps(flag);
    Is(p.Lamp(0) == 1 && p.Lamp(1) == 1, "lamp lit; one without a flag always is");
    set[300] = 1;
    p.Lamps(flag);
    Is(p.Lamp(0) == 0, "put out by a later event");
    set = {{100, 1}, {200, 0}, {300, 0}};
    p.Lamps(flag);
    Is(p.Lamp(0) == 0, "its foe still lives");
    set.erase(200);
    p.Lamps(flag);
    Is(p.Lamp(0) == -1, "unreadable: unknown");
    for (uint32_t i = 0; i < 100; ++i) {
        ym::Mark m{};
        m.cond.done = {1000 + i};
        d.marks.push_back(m);
        set[1000 + i] = 1;
    }
    p.Bind(d);
    p.Step(flag, 40);
    Is(p.Mark(39).done && !p.Mark(40).done, "some marks at a time");
    p.Step(flag, 1000);
    Is(p.Mark(99).done, "then the rest");

    const std::string dir = c > 1 ? v[1] : ".", f = dir + "/pins-test/pins.json";
    std::filesystem::remove_all(dir + "/pins-test");
    Pins a;
    a.markers.push_back({0, 0, 0, 1, 2});
    Is(a.Save() && !std::filesystem::exists(f), "nothing is written before a file is named");
    Is(a.Load(f), "no file yet");
    a.beacons.push_back({1, 2, 0, -3.5f, 4});
    a.kinds = {"BOSS"};
    a.hide_done = true;
    a.stamp = 7;
    Is(a.compass && a.compass_beacons && a.compass_markers && a.compass_echoes && !a.compass_points,
       "the compass at first: all but the points");
    a.compass_markers = false;
    a.compass_points = true;
    Is(a.Save(), "written, the folder made");
    Pins b;
    Is(b.Load(f) && b.markers.size() == 1 && b.beacons.size() == 1 && b.beacons[0].level == 2 &&
           b.beacons[0].x == -3.5f && b.kinds.count("BOSS") && b.hide_done && b.stamp == 7 && b.sea && b.compass &&
           b.compass_beacons && !b.compass_markers && b.compass_echoes && b.compass_points,
       "read back the same");
    std::ofstream(f) << "{ broken";
    Pins e;
    Is(!e.Load(f) && std::filesystem::exists(f + ".bad") && !std::filesystem::exists(f), "a broken file is put aside");
    Is(e.Save() && std::filesystem::exists(f), "and a new one can be written");
    std::ofstream(f)
        << R"({"markers":[{"page":9,"x":1,"y":1},{"page":0,"stamp":77,"x":1,"y":1},{"page":2,"x":1,"y":1}]})";
    Pins g;
    Is(g.Load(f) && g.markers.size() == 1, "impossible markers are left out");
    Is(g.compass && !g.compass_points, "a file from before the compass: as at first");
    std::filesystem::remove_all(dir + "/pins-test");
    std::printf("%d failed\n", bad);
    return bad != 0;
}
