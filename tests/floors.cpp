// SPDX-License-Identifier: GPL-3.0-or-later
// Every lamp and mark of the map's own data through the look-ups the hunter's marker uses.
#include "../src/map_data.h"
#include <cmath>
#include <cstdio>
using namespace ym;
int main(int c, char **v) {
    MapData m;
    if (!m.Load(c > 1 ? v[1] : "data", "polpl")) {
        std::printf("FAIL %s\n", m.error.c_str());
        return 1;
    }
    int bad = 0, floor = 0, noplace = 0;
    for (const Lamp &l : m.lamps) {
        const Group &g = m.groups[size_t(l.group)];
        const float wz = g.ox - l.x, wx = g.oy - l.y;
        const int a = m.GroupAt(g.block, wx, wz), f = m.FloorAt(l.group, l.x, l.y, l.h);
        const std::string p = m.PlaceAt(l.group, l.x, l.y, l.h);
        const bool ok = a == l.group;
        bad += !ok;
        floor += f > 0;
        noplace += p.empty();
        std::printf("%-3s group %2d>%2d floor %d h %7.1f  %-34s | %s\n", ok ? "ok" : "BAD", l.group, a, f, l.h,
                    l.name.c_str(), p.c_str());
    }
    int mb = 0, n = 0;
    for (const Mark &k : m.marks) {
        if (k.group < 0 || size_t(k.group) >= m.groups.size()) continue;
        const Group &g = m.groups[size_t(k.group)];
        ++n;
        mb += m.GroupAt(g.block, g.oy - k.y, g.ox - k.x) != k.group;
    }
    std::printf("lamps %zu: wrong group %d, on a lower floor %d, no place name %d; marks %d: wrong group %d\n",
                m.lamps.size(), bad, floor, noplace, n, mb);
    return bad ? 1 : 0;
}
