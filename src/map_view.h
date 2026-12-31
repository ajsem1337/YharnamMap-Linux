// SPDX-License-Identifier: GPL-3.0-or-later
// The map itself: camera, floors and drawing. Knows only Dear ImGui, not Vulkan nor the game.
#pragma once
#include "map_data.h"
#include "imgui.h"
#include "pad.h"
#include "pins.h"
#include "progress.h"
#include <set>
namespace ym {
struct Player {
    bool valid = false;
    uint32_t block = 0;
    float x = 0, y = 0, z = 0, yaw = 0;
};
enum class List { None, Points, Menu, Lamps };
enum class Ask { None, Travel, Stamp, Clear };
enum class TravelState { Ready, Unsupported, Boss };
class MapView {
public:
    MapView(const MapData &d, bool polish) : d_(d), pl_(polish) { Bind(); }
    std::vector<ImTextureID> textures; // one for each MapData::textures
    ImFont *font = nullptr;
    bool want_close = false; // Esc or the map key inside the map
    // The player's own things and what the save says; Bind once both are filled or loaded.
    Pins pins;
    Progress progress;
    void Bind();
    // Travel is carried out by the layer: it says whether it can be done, takes the lamp asked for (an index of
    // MapData::lamps, then -1 again) and shows how it goes. While something is busy the map takes no input.
    TravelState travel = TravelState::Unsupported;
    int want_travel = -1;
    void Busy(const std::string &text) { busy_ = text; }
    void Notice(const std::string &text);
    bool Polish() const { return pl_; }
    const MapData &Data() const { return d_; }
    const std::set<int> &Kinds() const { return shown_; } // of points, switched on
    void Image(ImDrawList *l, const Sprite &s, ImVec2 a, ImVec2 b, ImU32 c = IM_COL32_WHITE) const;
    void Text(ImDrawList *l, ImVec2 p, float px, ImU32 c, const std::string &t, float ax = 0, float ay = 0,
              float halo = 1) const;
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
    bool PanelOpen() const { return list_ != List::None; }
    List Listing() const { return list_; }
    Ask Asking() const { return ask_; }
    int Row() const { return row_; }
    bool Sea() const { return pins.sea; }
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
    void SetList(List l) {
        list_ = l;
        row_ = 0;
    }
    void SetAsk(Ask a, int lamp = 0) {
        ask_ = a;
        ask_lamp_ = lamp;
    }
    void Fit();

private:
    const MapData &d_;
    bool pl_;
    int page_ = 0, level_ = 0;
    bool auto_level_ = true, follow_ = true, dragging_ = false, pressed_ = false;
    List list_ = List::None;
    Ask ask_ = Ask::None;
    int ask_lamp_ = 0, top_ = 0; // top_: first row shown of the lamp list
    bool reveal_ = false, nav_ = false;
    float ask_x_ = 0, ask_y_ = 0, notice_left_ = 0;
    std::string busy_, notice_;
    float cx_ = 0, cy_ = 0, gx_ = 0, gy_ = 0, zoom_ = 3, goal_zoom_ = 3,
          ui_ = 1; // zoom: pixels of a 1440-line screen per map unit
    PadFrame pad_;
    bool by_pad_ = false;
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
    void ListInput();
    void AskInput();
    enum TargetKind { kNothing = 0, kLamp = 1, kBeacon = 2, kMarker = 4 };
    struct Target {
        TargetKind kind = kNothing;
        int i = -1;
    };
    Target Under(int kinds) const; // what of these is under the pointer
    void Act();                    // travel, or place or take a beacon
    void Mark();                   // place or take a marker
    void PlaceMarker();
    void Go(int lamp); // looks at it
    std::vector<int> Lit() const;
    void OpenLamps();
    void Save();
    std::string Status(size_t mark) const;
    void Center();
    void Device();
    int Rows() const;
    void Choose(int row);
    ImVec2 At(float x, float y) const {
        return {size_.x * .5f + (x - cx_) * zoom_ * ui_, size_.y * .5f + (y - cy_) * zoom_ * ui_};
    }
    void Icon(ImDrawList *l, const char *n, ImVec2 c, float h, ImU32 col = IM_COL32_WHITE) const;
    ImVec2 Measure(float px, const std::string &t) const;
    bool Visible(ImVec2 p, float m) const { return p.x > -m && p.y > -m && p.x < size_.x + m && p.y < size_.y + m; }
    void Sheet(ImDrawList *l);
    void Signs(ImDrawList *l);
    void Names(ImDrawList *l);
    void PinsOn(ImDrawList *l);
    ImVec2 AtEdge(ImVec2 c, float m, float &dx, float &dy) const;
    void Hunter(ImDrawList *l);
    void Frame(ImDrawList *l);
    void Hints(ImDrawList *l);
    float Glyph(ImDrawList *l, uint32_t b, float x, float y, float h, bool draw) const;
    void Panel(ImDrawList *l);
    void Question(ImDrawList *l);
    void Banner(ImDrawList *l);
    float PanelWidth() const { return list_ == List::None ? 0 : (list_ == List::Lamps ? 520 : 430) * ui_; }
    void Tip(ImDrawList *l);
};
} // namespace ym
