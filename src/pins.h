// SPDX-License-Identifier: GPL-3.0-or-later
// The player's own things on the map, kept in a file of the map's own (never in a save): markers, beacons
// and what is switched on.
#pragma once
#include <set>
#include <string>
#include <vector>
namespace ym {
struct Pin {
    int page = 0, level = 0, stamp = 0;
    float x = 0, y = 0; // map units
};
class Pins {
public:
    static constexpr size_t kMarkers = 100, kBeacons = 5;
    static constexpr int kStamps = 10;
    std::vector<Pin> markers, beacons;
    std::set<std::string> kinds; // points switched on
    bool sea = true, hide_done = false, hide_unlit = false;
    // The compass, and what it points to.
    bool compass = true, compass_beacons = true, compass_markers = true, compass_echoes = true, compass_points = false;
    int stamp = 0; // the last one used
    // A missing file is an empty one. One that cannot be read is put aside as <path>.bad, not overwritten.
    bool Load(const std::string &path);
    bool Save(); // whole or not at all; nothing happens before Load
    std::string error;

private:
    std::string path_;
};
} // namespace ym
