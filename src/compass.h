// SPDX-License-Identifier: GPL-3.0-or-later
// The compass at the top of the screen while playing: a strip that turns with the camera, laid out as in the
// original on a canvas of 1920x1080. Knows neither Vulkan nor the game: it is given where the hunter looks.
#pragma once
#include "map_view.h"
namespace ym {
struct Echoes { // blood echoes lost, waiting to be taken back
    bool on = false;
    uint32_t block = 0;
    float x = 0, y = 0, z = 0;
};
struct Look {
    Player me;
    float heading = 0; // of the camera, degrees clockwise from the map's top (the world's +x)
    Echoes echoes;
};
class Compass {
public:
    // What of the canvas the strip takes, from the middle of the screen: nothing is drawn outside of it.
    static constexpr float kHalf = 262, kTop = 26, kHeight = 106;
    static float Scale(float w, float h) { return std::min(h, w * 9 / 16) / 1080; }
    enum class Kind { Point, Marker, Echoes, Beacon };
    struct Item {
        Kind kind;
        int i;          // kind of point, stamp or number of the beacon
        float x, alpha; // from the middle, canvas pixels
        int step = 0;   // points: 1 lies higher, -1 lower
        bool operator==(const Item &) const = default;
    };
    // Works out the strip. False: it looks just as at the last call, and need not be drawn again.
    // `flag` reads the game's flags, for points only and not at each call; `now` in seconds.
    bool Update(const Look &l, const MapData &d, const MapView &v, const FlagReader &flag, double now);
    void Draw(ImDrawList *l, const MapView &v, float scale) const; // its left top corner at 0, 0
    const std::vector<Item> &Items() const { return items_; }
    float Heading() const { return heading_; }
    static float Bearing(float dx, float dy); // of a way on the map (y down)
    static float Fade(float x);               // strength at so many canvas pixels from the middle

private:
    struct Near {
        int mark;
        float far;
    };
    std::vector<Near> near_; // points around, looked up now and then
    double looked_ = -1e9;
    float heading_ = -1;
    std::vector<Item> items_;
    void Around(const Look &l, int page, float x, float y, const MapData &d, const MapView &v, const FlagReader &flag);
};
} // namespace ym
