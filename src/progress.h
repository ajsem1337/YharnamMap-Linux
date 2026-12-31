// SPDX-License-Identifier: GPL-3.0-or-later
// What the save says about the map: lamps lit, things taken, foes beaten. Flags are only read, through a
// function given from outside; what the game does not tell stays "unknown" and is never guessed.
#pragma once
#include "map_data.h"
#include <functional>
namespace ym {
using FlagReader = std::function<int(uint32_t)>; // 1 set, 0 not set, -1 cannot be read
struct MarkState {
    bool here = true;   // stands there now (people come and go)
    bool known = false; // the game keeps a flag for it, and it could be read
    bool done = false;  // taken, beaten, opened
    bool later = false; // cannot be had yet
};
class Progress {
public:
    void Bind(const MapData &d);
    void Lamps(const FlagReader &flag);           // all of them, at once
    void Step(const FlagReader &flag, int reads); // goes on through the marks, about `reads` flags at a time
    int Lamp(size_t i) const { return i < lamps_.size() ? lamps_[i] : -1; } // 1 lit, 0 not, -1 unknown
    const MarkState &Mark(size_t i) const { return marks_[i]; }
    static MarkState Judge(const Conditions &c, const FlagReader &flag);

private:
    const MapData *d_ = nullptr;
    std::vector<int> lamps_;
    std::vector<MarkState> marks_;
    size_t next_ = 0;
};
} // namespace ym
