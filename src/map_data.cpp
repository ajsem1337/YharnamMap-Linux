// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_data.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#define BCDEC_STATIC
#define BCDEC_IMPLEMENTATION
#include "../third_party/bcdec.h"
using Json = nlohmann::json;
namespace ym {
static std::string Localized(const Json &n, const std::string &lang) {
    for (const std::string &l : {lang, std::string("engus"), std::string("enggb")})
        if (n.contains(l) && n[l].is_string() && !n[l].get<std::string>().empty()) return n[l];
    return {};
}
static Json Header(const uint8_t *p, size_t size, const char *magic, size_t &payload) {
    uint32_t n = 0;
    if (size < 12 || std::memcmp(p, magic, 8)) throw std::runtime_error(std::string("not a ") + magic + " file");
    std::memcpy(&n, p + 8, 4);
    if (n > size - 12) throw std::runtime_error("truncated header");
    payload = 12 + n;
    return Json::parse(p + 12, p + 12 + n);
}
// Besides its own flag a lamp may need another one, mostly that of the foe whose fall raises it (from the lamp table
// of Hunter's Atlas by MikeTat1988). The Hypogean Gaol's goes out with the blood moon.
struct LampRule {
    int rp;
    uint32_t flag;
    bool set;
};
static constexpr LampRule kLampRules[] = {
    {2102950, 9401, true},     {2202951, 12201800, true}, {2302951, 12301800, true}, {2302952, 12301700, true},
    {2402951, 12401800, true}, {2412950, 9401, true},     {2412952, 12411700, true}, {2412953, 12411800, true},
    {2422951, 12421800, true}, {2422952, 12421700, true}, {2502952, 12501800, true}, {2602951, 12601800, true},
    {2702951, 12701800, true}, {2802951, 12801800, true}, {2802952, 9802, false},    {3202952, 13201803, true},
    {3302951, 13301800, true}, {3402952, 13401800, true}, {3402953, 13401850, true}, {3502951, 13501850, true},
    {3502952, 13501800, true}, {3602952, 13601800, true}};
// The keys of yharnam.marks: f done, w there while one is set, n [first,last] there while none is, v and x more of
// both, l not to be had before one is set. "b" (a boss of the dungeon the hunter is in) says nothing about a place.
static Conditions Flags(const Json &m) {
    Conditions c;
    const auto take = [&](const char *key, std::vector<uint32_t> &to) {
        if (m.contains(key)) to = m[key].get<std::vector<uint32_t>>();
    };
    take("f", c.done);
    take("w", c.here);
    take("v", c.also);
    take("x", c.gone);
    take("l", c.after);
    if (m.contains("n"))
        for (uint32_t i = m["n"].at(0), last = m["n"].at(1); i <= last && c.untouched.size() < 100; ++i)
            c.untouched.push_back(i);
    return c;
}
MapData::~MapData() {
    if (art_) munmap(const_cast<uint8_t *>(art_), art_size_);
}
int MapData::TextureIndex(const std::string &n) const {
    for (size_t i = 0; i < textures.size(); ++i)
        if (textures[i].name == n) return int(i);
    throw std::runtime_error("missing texture " + n);
}
bool MapData::Load(const std::string &dir, const std::string &lang) try {
    // yharnam.art: mapped, the textures go to the GPU as they are (BC7).
    int fd = open((dir + "/yharnam.art").c_str(), O_RDONLY | O_CLOEXEC);
    struct stat st{};
    if (fd < 0 || fstat(fd, &st)) {
        if (fd >= 0) close(fd);
        throw std::runtime_error("cannot open " + dir + "/yharnam.art");
    }
    void *m = mmap(nullptr, size_t(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (m == MAP_FAILED) throw std::runtime_error("cannot map yharnam.art");
    art_ = static_cast<const uint8_t *>(m);
    art_size_ = size_t(st.st_size);
    const Json a = Header(art_, art_size_, "YART0003", payload_);
    for (const auto &t : a.at("textures")) {
        Texture x{t.at("name"), t.at("w"), t.at("h"), t.at("levels"), t.at("offset"), t.at("size")};
        uint64_t need = 0;
        for (int l = 0, w = x.w, h = x.h; l < x.levels; ++l, w = std::max(1, w / 2), h = std::max(1, h / 2))
            need += uint64_t((w + 3) / 4) * ((h + 3) / 4) * 16;
        if (x.offset > art_size_ - payload_ || x.size > art_size_ - payload_ - x.offset || need > x.size)
            throw std::runtime_error("bad texture " + x.name);
        textures.push_back(x);
    }
    auto sprite = [&](const Json &s) {
        return Sprite{TextureIndex(s.at("texture")), s.at("x"), s.at("y"), s.at("w"), s.at("h")};
    };
    for (const auto &[k, v] : a.at("sprites").items()) sprites[k] = sprite(v);
    for (const auto &p : a.at("pages"))
        pages.push_back(
            {TextureIndex(p.at("sea")), TextureIndex(p.at("paper")), p.at("x0"), p.at("y0"), p.at("x1"), p.at("y1")});
    for (const auto &b : a.at("below")) {
        Below x{b.at("page"), b.at("group"), b.at("state"), b.at("rank"), b.at("lo"), b.at("hi"), b.at("x0"),
                b.at("y0"),   b.at("x1"),    b.at("y1"),    sprite(b),    0,          0,          {}};
        BuildMask(x);
        below.push_back(std::move(x));
    }
    // yharnam.map: only its header; the drawn geometry after it is already in the sheets.
    std::ifstream mf(dir + "/yharnam.map", std::ios::binary);
    char mh[12];
    uint32_t mn = 0;
    if (!mf.read(mh, 12) || std::memcmp(mh, "YMAP0003", 8)) throw std::runtime_error("cannot read yharnam.map");
    std::memcpy(&mn, mh + 8, 4);
    if (mn > 64u << 20) throw std::runtime_error("bad yharnam.map header");
    std::string text(mn, '\0');
    if (!mf.read(text.data(), mn)) throw std::runtime_error("truncated yharnam.map");
    const Json j = Json::parse(text);
    for (const auto &g : j.at("groups")) {
        const auto &w = g.at("world");
        groups.push_back({g.at("page"), g.at("ox"), g.at("oy"), g.at("block"), w[0], w[1], w[2], w[3], g.at("ids"),
                          g.at("flag"), g.value("title", -1)});
    }
    std::unordered_map<int, std::string> by_id;
    for (const auto &p : j.at("places")) {
        const auto &b = p.at("box");
        const auto &h = p.at("h");
        Place x{p.at("id"), p.at("group"), h[0], h[1], p.at("area"),
                b[0],       b[1],          b[2], b[3], Localized(p.at("names"), lang)};
        by_id.emplace(x.id, x.name);
        places.push_back(std::move(x));
    }
    std::vector<std::string> titles;
    for (const auto &t : j.at("titles")) titles.push_back(Localized(t.at("names"), lang));
    for (const auto &l : j.at("lamps")) {
        Lamp x{l.at("group"),
               l.at("rp"),
               l.at("x"),
               l.at("y"),
               l.at("h"),
               l.at("flag"),
               Localized(l.at("names"), lang),
               {},
               {}};
        for (const LampRule &r : kLampRules)
            if (r.rp == x.rp) (r.set ? x.on : x.off).push_back(r.flag);
        lamps.push_back(std::move(x));
    }
    for (const auto &s : j.at("signs"))
        signs.push_back({s.at("kind"), s.at("group"), s.at("x"), s.at("y"), s.at("lo"), s.at("hi"),
                         s.contains("names") ? Localized(s["names"], lang) : std::string()});
    for (const auto &l : j.at("links"))
        links.push_back({l.at("page"), l.at("a")[0], l.at("a")[1], l.at("b")[0], l.at("b")[1]});
    for (const auto &n : a.at("names")) {
        Name x{n.at("page"), n.at("x"), n.at("y"), n.at("near").get<int>() != 0, n.value("place", -1), {}};
        if (x.place >= 0)
            x.text = by_id.count(x.place) ? by_id[x.place] : std::string();
        else
            x.text = titles.at(n.at("title").get<size_t>());
        if (!x.text.empty()) names.push_back(std::move(x));
    }
    std::ifstream kf(dir + "/yharnam.marks", std::ios::binary);
    const Json k = Json::parse(kf);
    kinds = k.at("kinds").get<std::vector<std::string>>();
    std::vector<std::string> words;
    for (const auto &n : k.at("names")) words.push_back(Localized(n, lang));
    const std::vector<uint32_t> blocks = k.at("blocks");
    for (const auto &m : k.at("marks")) {
        const float wx = m[2], h = m[3], wz = m[4];
        const int g = GroupAt(blocks.at(m[1].get<size_t>()), wx, wz);
        if (g < 0) continue;
        std::string t;
        int n = 0;
        for (const auto &w : m[5]) { // a name, or [name, count]
            const size_t i = w.is_array() ? w[0].get<size_t>() : w.get<size_t>();
            if (i >= words.size()) continue;
            if (++n > 4) {
                t += "\n...";
                break;
            }
            if (!t.empty()) t += "\n";
            t += words[i];
            if (w.is_array() && w.size() > 1 && w[1].is_number_integer() && w[1].get<int>() > 1)
                t += " x" + std::to_string(w[1].get<int>());
        }
        marks.push_back({m[0], g, groups[g].ox - wz, groups[g].oy - wx, h, t, Flags(m[6])});
    }
    return true;
} catch (const std::exception &e) {
    error = e.what();
    return false;
}

void MapData::BuildMask(Below &b) {
    // Coverage at 1/4 size (4x4 blocks): the alpha in the middle of each block of the sprite.
    const Texture &t = textures[b.s.tex];
    const uint8_t *p = Pixels(t);
    const int pitch = (t.w + 3) / 4;
    const int bx = int(b.s.x) / 4, by = int(b.s.y) / 4;
    b.mw = int(b.s.w) / 4;
    b.mh = int(b.s.h) / 4;
    b.mask.assign(size_t(b.mw) * b.mh, 0);
    uint8_t px[64];
    for (int y = 0; y < b.mh; ++y)
        for (int x = 0; x < b.mw; ++x) {
            bcdec_bc7(p + (size_t(by + y) * pitch + bx + x) * 16, px, 16);
            b.mask[size_t(y) * b.mw + x] = px[(2 * 4 + 2) * 4 + 3] > 150;
        }
}
int MapData::GroupAt(uint32_t block, float wx, float wz) const {
    int best = -1;
    float bd = 60.f; // one block may be on the map in parts
    for (size_t i = 0; i < groups.size(); ++i) {
        const Group &g = groups[i];
        if (g.block != block) continue;
        const float d = std::max({g.wx0 - wx, wx - g.wx1, g.wz0 - wz, wz - g.wz1, 0.f});
        if (d < bd) {
            bd = d;
            best = int(i);
        }
    }
    return best;
}
int MapData::FloorAt(int group, float x, float y, float h) const {
    int best = -1;
    float bd = 1e9f;
    for (size_t i = 0; i < below.size(); ++i) {
        const Below &b = below[i];
        if (b.group != group || b.state > 1 || x < b.x0 || x >= b.x1 || y < b.y0 || y >= b.y1) continue;
        const float d = std::max({b.lo - h, h - b.hi, 0.f});
        if (d > 2.5f || d >= bd) continue;
        const int mx = std::min(b.mw - 1, int((x - b.x0) / (b.x1 - b.x0) * b.mw)),
                  my = std::min(b.mh - 1, int((y - b.y0) / (b.y1 - b.y0) * b.mh));
        bool in = false;
        for (int v = std::max(0, my - 1); v <= std::min(b.mh - 1, my + 1); ++v)
            for (int u = std::max(0, mx - 1); u <= std::min(b.mw - 1, mx + 1); ++u) in |= b.mask[size_t(v) * b.mw + u];
        if (in) {
            bd = d;
            best = int(i);
        }
    }
    return best;
}
std::string MapData::PlaceAt(int group, float x, float y, float h) const {
    const Place *best = nullptr;
    float bs = 1e18f;
    for (const Place &p : places) {
        if (p.group != group) continue;
        float s = p.area;
        if (x < p.x0 - 3 || x > p.x1 + 3 || y < p.y0 - 3 || y > p.y1 + 3) s += 1e9f;
        if (h < p.hlo - 6 || h > p.hhi + 6) s += 1e8f;
        if (s < bs) {
            bs = s;
            best = &p;
        }
    }
    return best ? best->name : std::string();
}
} // namespace ym
