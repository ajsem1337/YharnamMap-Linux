// SPDX-License-Identifier: GPL-3.0-or-later
#include "progress.h"
namespace ym {
// 1 when one of them is set, 0 when none is, -1 when that cannot be said.
static int Any(const std::vector<uint32_t> &ids, const FlagReader &flag) {
    int r = 0;
    for (const uint32_t id : ids) {
        const int v = flag(id);
        if (v == 1) return 1;
        if (v < 0) r = -1;
    }
    return r;
}
void Progress::Bind(const MapData &d) {
    d_ = &d;
    lamps_.assign(d.lamps.size(), -1);
    marks_.assign(d.marks.size(), {});
    next_ = 0;
}
MarkState Progress::Judge(const Conditions &c, const FlagReader &flag) {
    MarkState s;
    int here = c.here.empty() ? 1 : Any(c.here, flag);
    if (here == 0 && !c.untouched.empty()) { // someone whose story has not begun stands at the first place
        const int begun = Any(c.untouched, flag);
        here = begun < 0 ? -1 : !begun;
    }
    if (here != 0 && !c.also.empty() && Any(c.also, flag) == 0) here = 0;
    if (here != 0 && Any(c.gone, flag) == 1) here = 0;
    s.here = here != 0;
    const int done = c.done.empty() ? -1 : Any(c.done, flag);
    s.known = done >= 0;
    s.done = done == 1;
    s.later = !c.after.empty() && Any(c.after, flag) == 0;
    return s;
}
void Progress::Lamps(const FlagReader &flag) {
    for (size_t i = 0; i < lamps_.size(); ++i) {
        const ym::Lamp &l = d_->lamps[i];
        int lit = l.flag ? flag(l.flag) : 1;
        if (lit == 1)
            for (const uint32_t f : l.on)
                if (const int v = flag(f); v != 1) lit = v;
        if (lit == 1)
            for (const uint32_t f : l.off)
                if (const int v = flag(f); v != 0) lit = v < 0 ? -1 : 0;
        lamps_[i] = lit;
    }
}
void Progress::Step(const FlagReader &flag, int reads) {
    if (marks_.empty()) return;
    const FlagReader counted = [&](uint32_t id) {
        --reads;
        return flag(id);
    };
    for (size_t n = 0; n < marks_.size() && reads > 0; ++n) {
        marks_[next_] = Judge(d_->marks[next_].cond, counted);
        next_ = (next_ + 1) % marks_.size();
    }
}
} // namespace ym
