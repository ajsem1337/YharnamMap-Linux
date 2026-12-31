// SPDX-License-Identifier: GPL-3.0-or-later
#include "pins.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
namespace ym {
using Json = nlohmann::json;
static std::vector<Pin> Read(const Json &j, const char *key, size_t most) {
    std::vector<Pin> r;
    for (const auto &p : j.value(key, Json::array())) {
        Pin q{p.at("page"), p.value("level", 0), p.value("stamp", 0), p.at("x"), p.at("y")};
        if (q.page < 0 || q.page > 2 || q.stamp < 0 || q.stamp >= Pins::kStamps || !std::isfinite(q.x) ||
            !std::isfinite(q.y))
            continue;
        if (r.size() < most) r.push_back(q);
    }
    return r;
}
static Json Write(const std::vector<Pin> &v) {
    Json a = Json::array();
    for (const Pin &p : v)
        a.push_back({{"page", p.page}, {"level", p.level}, {"stamp", p.stamp}, {"x", p.x}, {"y", p.y}});
    return a;
}
bool Pins::Load(const std::string &path) {
    path_ = path;
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return true;
    try {
        std::ifstream f(path);
        const Json j = Json::parse(f);
        Pins n;
        n.markers = Read(j, "markers", kMarkers);
        n.beacons = Read(j, "beacons", kBeacons);
        n.kinds = j.value("points", std::set<std::string>{});
        n.sea = j.value("sea", true);
        n.hide_done = j.value("hide_collected", false);
        n.hide_unlit = j.value("hide_unlit_lamps", false);
        const Json c = j.value("compass", Json::object());
        n.compass = c.value("on", n.compass);
        n.compass_beacons = c.value("beacons", n.compass_beacons);
        n.compass_markers = c.value("markers", n.compass_markers);
        n.compass_echoes = c.value("lost_echoes", n.compass_echoes);
        n.compass_points = c.value("points", n.compass_points);
        n.stamp = std::min(std::max(j.value("stamp", 0), 0), kStamps - 1);
        n.path_ = path;
        *this = std::move(n);
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        std::filesystem::rename(path, path + ".bad", ec);
        if (ec) path_.clear(); // could not be kept: then nothing is written over it either
        return false;
    }
}
bool Pins::Save() {
    if (path_.empty()) return true;
    const Json j = {{"version", 1},
                    {"markers", Write(markers)},
                    {"beacons", Write(beacons)},
                    {"points", kinds},
                    {"sea", sea},
                    {"hide_collected", hide_done},
                    {"hide_unlit_lamps", hide_unlit},
                    {"stamp", stamp},
                    {"compass",
                     {{"on", compass},
                      {"beacons", compass_beacons},
                      {"markers", compass_markers},
                      {"lost_echoes", compass_echoes},
                      {"points", compass_points}}}};
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path_).parent_path(), ec);
    const std::string tmp = path_ + ".new";
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << j.dump(1) << '\n';
        f.close();
        if (!f) {
            error = "cannot write " + tmp;
            return false;
        }
    }
    std::filesystem::rename(tmp, path_, ec);
    if (ec) error = "cannot write " + path_ + ": " + ec.message();
    return !ec;
}
} // namespace ym
