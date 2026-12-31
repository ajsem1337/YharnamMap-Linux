// SPDX-License-Identifier: GPL-3.0-or-later
// Small things map_view.cpp and map_ui.cpp share.
#pragma once
#include "imgui.h"
#include <algorithm>
#include <string>
namespace ym {
inline ImU32 Rgba(int r, int g, int b, float a = 1) { return IM_COL32(r, g, b, int(std::clamp(a, 0.f, 1.f) * 255)); }
inline float Smooth(float a, float b, float x) {
    x = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return x * x * (3 - 2 * x);
}
std::string KindLabel(const std::string &id, bool polish);
} // namespace ym
