// SPDX-License-Identifier: GPL-3.0-or-later
// The map itself: camera, floors and drawing. Knows only Dear ImGui, not Vulkan nor the game.
#pragma once
#include "map_data.h"
#include "imgui.h"
#include "pad.h"
#include <set>
namespace ym {
struct Player {
    bool valid = false;
    uint32_t block = 0;
    float x = 0, y = 0, z = 0, yaw = 0;
};
class MapView {
public:
    MapView(const MapData &d, bool polish) : d_(d), pl_(polish) {}
    std::vector<ImTextureID> textures; // one for each MapData::textures
    ImFont *font = nullptr;
    bool want_close = false;                  // Esc or the map key inside the map
    void Open(const Player &p);               // centres on the player
    void Draw(const Player &p);               // between NewFrame and Render
    void Pad(const PadFrame &f) { pad_ = f; } // before Draw, each frame
    void UsePad(bool on) {
        by_pad_ = on;
        moved_ = 0;
    } // whose buttons stand in the hints; follows the last device used
    bool ByPad() const { return by_pad_; }
    float CenterX() const { return cx_; }
    float CenterY() const { return cy_; }
    float Zoom() const { return zoom_; }
    int PageNow() const { return page_; }
    int Level() const { return level_; }
    bool Following() const { return follow_; }
    bool PanelOpen() const { return panel_ || menu_; }
    bool Sea() const { return sea_; }
    size_t Shown() const { return shown_.size(); }
    // For the preview.
    void SetPage(int page);
    void SetZoom(float z) { zoom_ = goal_zoom_ = z; }
    void SetLevel(int l) {
        level_ = l;
        auto_level_ = false;
    }
    void SetCenter(float x, float y) {
        cx_ = gx_ = x;
        cy_ = gy_ = y;
        follow_ = false;
    }
    void ShowKinds(const std::set<int> &k) { shown_ = k; }
    void SetPanel(bool on) {
        panel_ = on;
        menu_ = false;
    }
    void SetMenu(bool on) {
        menu_ = on;
        panel_ = false;
    }
    void SetSea(bool on) { sea_ = on; }
    void Fit();

private:
    const MapData &d_;
    bool pl_;
    int page_ = 0, level_ = 0;
    bool auto_level_ = true, follow_ = true, sea_ = true, panel_ = false, dragging_ = false;
    float cx_ = 0, cy_ = 0, gx_ = 0, gy_ = 0, zoom_ = 3, goal_zoom_ = 3,
          ui_ = 1; // zoom: pixels of a 1440-line screen per map unit
    PadFrame pad_;
    bool by_pad_ = false, menu_ = false;
    float moved_ = 0, vx_ = 0, vy_ = 0, vz_ = 0, repeat_ = 0;
    int row_ = 0, held_ = 0;
    bool still_ = false;
    ImVec2 pointer_{};
    ImVec2 size_{};
    std::set<int> shown_;
    struct Spot {
        bool on = false;
        int group = -1, page = -1, floor = -1, level = 0;
        float x = 0, y = 0, h = 0, dx = 0, dy = -1;
    } me_;
    std::vector<std::pair<ImVec2, std::string>> tips_;
    void Locate(const Player &p);
    int MaxLevel() const;
    float MinZoom() const;
    void Input();
    void PadInput();
    void Center();
    void Device();
    int Rows() const;
    void Choose(int row);
    ImVec2 At(float x, float y) const {
        return {size_.x * .5f + (x - cx_) * zoom_ * ui_, size_.y * .5f + (y - cy_) * zoom_ * ui_};
    }
    void Image(ImDrawList *l, const Sprite &s, ImVec2 a, ImVec2 b, ImU32 c = IM_COL32_WHITE) const;
    void Icon(ImDrawList *l, const char *n, ImVec2 c, float h, ImU32 col = IM_COL32_WHITE) const;
    void Text(ImDrawList *l, ImVec2 p, float px, ImU32 c, const std::string &t, float ax = 0, float ay = 0,
              float halo = 1) const;
    ImVec2 Measure(float px, const std::string &t) const;
    bool Visible(ImVec2 p, float m) const { return p.x > -m && p.y > -m && p.x < size_.x + m && p.y < size_.y + m; }
    void Sheet(ImDrawList *l);
    void Signs(ImDrawList *l);
    void Names(ImDrawList *l);
    void Hunter(ImDrawList *l);
    void Frame(ImDrawList *l);
    void Hints(ImDrawList *l);
    float Glyph(ImDrawList *l, uint32_t b, float x, float y, float h, bool draw) const;
    void Panel(ImDrawList *l);
    void Tip(ImDrawList *l);
};
} // namespace ym
