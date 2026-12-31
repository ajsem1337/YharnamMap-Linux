// SPDX-License-Identifier: GPL-3.0-or-later
// Reader for the data of "Map of Yharnam" (yharnam.art / yharnam.map / yharnam.marks).
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>

namespace ym {
struct Texture {
    std::string name;
    int w = 0, h = 0, levels = 1;
    uint64_t offset = 0, size = 0;
};
struct Sprite {
    int tex = -1;
    float x = 0, y = 0, w = 0, h = 0;
}; // pixels in the texture
struct Page {
    int sea = -1, paper = -1;
    float x0, y0, x1, y1;
}; // sheet rectangle, map units
struct Below {
    int page, group, state, rank;
    float lo, hi, x0, y0, x1, y1;
    Sprite s;
    int mw = 0, mh = 0;
    std::vector<uint8_t> mask;
}; // coverage, for the player's floor
struct Group {
    int page;
    float ox, oy;
    uint32_t block;
    float wx0, wz0, wx1, wz1;
    std::vector<int> ids;
    uint32_t flag;
    int title;
};
struct Place {
    int id, group;
    float hlo, hhi, area, x0, y0, x1, y1;
    std::string name;
};
struct Name {
    int page;
    float x, y;
    bool near_only;
    int place;
    std::string text;
};
struct Lamp {
    int group, rp; // rp: the game's return point, the lamp's number
    float x, y, h;
    uint32_t flag; // set once it is lit; 0: always
    std::string name;
    std::vector<uint32_t> on, off; // and these must be set, or not set, for it to stand there
};
struct Sign {
    int kind, group;
    float x, y, lo, hi;
    std::string name;
};
struct Link {
    int page;
    float ax, ay, bx, by;
};
// Event flags of the game that say how a mark stands. Of each list one flag set is enough.
struct Conditions {
    std::vector<uint32_t> done, here, untouched, also, gone, after;
};
struct Mark {
    int kind, group;
    float x, y, h;
    std::string text;
    Conditions cond;
};

class MapData {
public:
    ~MapData();
    bool Load(const std::string &dir, const std::string &lang); // false: see error
    std::string error;
    std::vector<Texture> textures;
    std::vector<Page> pages;
    std::vector<Below> below;
    std::vector<Group> groups;
    std::vector<Place> places;
    std::vector<Name> names;
    std::vector<Lamp> lamps;
    std::vector<Sign> signs;
    std::vector<Link> links;
    std::vector<Mark> marks;
    std::vector<std::string> kinds;
    std::unordered_map<std::string, Sprite> sprites;
    const uint8_t *Pixels(const Texture &t) const { return art_ + payload_ + t.offset; }
    const Sprite *Find(const std::string &n) const {
        auto i = sprites.find(n);
        return i == sprites.end() ? nullptr : &i->second;
    }
    int GroupAt(uint32_t block, float wx, float wz) const; // -1: not on the map
    // Index in `below` of the lower floor under a point, -1 on the sheet's own (top) floor.
    int FloorAt(int group, float x, float y, float h) const;
    std::string PlaceAt(int group, float x, float y, float h) const;

private:
    const uint8_t *art_ = nullptr;
    size_t art_size_ = 0, payload_ = 0;
    int TextureIndex(const std::string &n) const;
    void BuildMask(Below &b);
};
} // namespace ym
