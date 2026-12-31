// SPDX-License-Identifier: GPL-3.0-or-later
// Input, lists, questions and hints of the map.
#include "map_view.h"
#include "ui.h"
#include <cmath>
namespace ym {
struct KindName {
    const char *id, *pl, *en;
};
static const KindName kKinds[] = {{"BOSS", "Bossowie", "Bosses"},
                                  {"HUNTER", "Tropiciele", "Hunters"},
                                  {"NIGHTMARE", "Koszmary", "Nightmares"},
                                  {"PERSON", "Postacie", "People"},
                                  {"KEY", "Klucze", "Keys"},
                                  {"BADGE", "Odznaki", "Badges"},
                                  {"LAMP", "Lampy", "Lamps"},
                                  {"DOOR", "Drzwi", "Doors"},
                                  {"NOTE", "Notatki", "Notes"},
                                  {"INSIGHT", "Wgląd", "Insight"},
                                  {"WEAPON", "Broń", "Weapons"},
                                  {"ATTIRE", "Ubiór", "Attire"},
                                  {"TOOL", "Narzędzia", "Tools"},
                                  {"RUNE", "Runy", "Runes"},
                                  {"GEM", "Krwawe klejnoty", "Blood gems"},
                                  {"STONE", "Kamienie krwi", "Blood stones"},
                                  {"ECHOES", "Tętnienia krwi", "Blood echoes"},
                                  {"VIAL", "Fiolki i pociski", "Vials and bullets"},
                                  {"SUPPLY", "Zapasy", "Supplies"},
                                  {"RITUAL", "Materiały rytualne", "Ritual materials"}};
std::string KindLabel(const std::string &id, bool pl) {
    for (const auto &k : kKinds)
        if (id == k.id) return pl ? k.pl : k.en;
    return id;
}

void MapView::Bind() {
    progress.Bind(d_);
    shown_.clear();
    for (size_t k = 0; k < d_.kinds.size(); ++k)
        if (pins.kinds.count(d_.kinds[k])) shown_.insert(int(k));
}
void MapView::Save() {
    if (!pins.Save()) Notice(pl_ ? "Nie udało się zapisać znaczników" : "The markers could not be saved");
}
void MapView::Notice(const std::string &text) {
    notice_ = text;
    notice_left_ = 4;
}
std::string MapView::Status(size_t i) const {
    const MarkState &s = progress.Mark(i);
    const std::string &k = d_.kinds[d_.marks[i].kind];
    if (s.done) {
        if (k == "BOSS" || k == "HUNTER") return pl_ ? "Pokonany" : "Defeated";
        if (k == "DOOR") return pl_ ? "Otwarte" : "Opened";
        return pl_ ? "Zebrane" : "Collected";
    }
    if (s.later) return pl_ ? "Jeszcze niedostępne" : "Not to be had yet";
    return {};
}

// --- what is under the pointer, and what can be done with it
MapView::Target MapView::Under(int kinds) const {
    Target t;
    float best = (by_pad_ ? 40 : 28) * ui_;
    const auto look = [&](TargetKind k, int i, float x, float y) {
        const ImVec2 c = At(x, y);
        if (const float far = std::hypot(pointer_.x - c.x, pointer_.y - c.y); far < best) {
            best = far;
            t = {k, i};
        }
    };
    if (kinds & kLamp)
        for (size_t i = 0; i < d_.lamps.size(); ++i)
            if (d_.groups[d_.lamps[i].group].page == page_ && progress.Lamp(i) == 1)
                look(kLamp, int(i), d_.lamps[i].x, d_.lamps[i].y);
    if (kinds & kBeacon)
        for (size_t i = 0; i < pins.beacons.size(); ++i)
            if (pins.beacons[i].page == page_) look(kBeacon, int(i), pins.beacons[i].x, pins.beacons[i].y);
    if (kinds & kMarker)
        for (size_t i = 0; i < pins.markers.size(); ++i)
            if (pins.markers[i].page == page_) look(kMarker, int(i), pins.markers[i].x, pins.markers[i].y);
    return t;
}
void MapView::Act() {
    const Target t = Under(kLamp | kBeacon);
    if (t.kind == kLamp) {
        SetAsk(Ask::Travel, t.i);
        return;
    }
    if (t.kind == kBeacon)
        pins.beacons.erase(pins.beacons.begin() + t.i);
    else if (pins.beacons.size() >= Pins::kBeacons) {
        Notice(pl_ ? "Stoi już 5 sygnałów. Usuń któryś, żeby postawić nowy."
                   : "There are 5 beacons already. Remove one to place another.");
        return;
    } else
        pins.beacons.push_back({page_, level_, 0, cx_ + (pointer_.x - size_.x * .5f) / (zoom_ * ui_),
                                cy_ + (pointer_.y - size_.y * .5f) / (zoom_ * ui_)});
    Save();
}
void MapView::Mark() {
    if (const Target t = Under(kMarker); t.kind == kMarker) {
        pins.markers.erase(pins.markers.begin() + t.i);
        Save();
    } else if (pins.markers.size() >= Pins::kMarkers)
        Notice(pl_ ? "Na mapie jest już 100 znaczników" : "There are 100 markers on the map already");
    else {
        ask_ = Ask::Stamp;
        ask_x_ = cx_ + (pointer_.x - size_.x * .5f) / (zoom_ * ui_);
        ask_y_ = cy_ + (pointer_.y - size_.y * .5f) / (zoom_ * ui_);
        gx_ = cx_; // the map rests while the seal is chosen
        gy_ = cy_;
        follow_ = false;
        vx_ = vy_ = 0;
    }
}
void MapView::PlaceMarker() {
    pins.markers.push_back({page_, level_, pins.stamp, ask_x_, ask_y_});
    ask_ = Ask::None;
    Save();
}
std::vector<int> MapView::Lit() const {
    std::vector<int> r;
    for (size_t i = 0; i < d_.lamps.size(); ++i)
        if (progress.Lamp(i) == 1) r.push_back(int(i));
    return r;
}
void MapView::OpenLamps() { // on the lamp nearest to the middle of the screen
    list_ = List::Lamps;
    row_ = top_ = 0;
    reveal_ = true;
    float best = FLT_MAX;
    const std::vector<int> lit = Lit();
    for (size_t r = 0; r < lit.size(); ++r) {
        const Lamp &q = d_.lamps[lit[r]];
        const float far = std::hypot(q.x - cx_, q.y - cy_) + (d_.groups[q.group].page == page_ ? 0 : 1e6f);
        if (far < best) {
            best = far;
            row_ = int(r);
        }
    }
}
void MapView::Go(int lamp) {
    const Lamp &q = d_.lamps[lamp];
    const int f = d_.FloorAt(q.group, q.x, q.y, q.h), page = d_.groups[q.group].page;
    follow_ = auto_level_ = false;
    level_ = f < 0 ? 0 : d_.below[f].rank;
    goal_zoom_ = std::max(goal_zoom_, 4.2f);
    gx_ = q.x + PanelWidth() * .5f / (goal_zoom_ * ui_); // in the middle of what the list leaves free
    gy_ = q.y;
    if (page != page_) {
        page_ = page;
        zoom_ = goal_zoom_;
        cx_ = gx_;
        cy_ = gy_;
    }
}

// --- input
void MapView::Input() {
    ImGuiIO &io = ImGui::GetIO();
    const float k = zoom_ * ui_;
    const bool on_panel = io.MousePos.x > size_.x - PanelWidth(), asking = ask_ != Ask::None;
    if (io.MouseWheel != 0 && list_ == List::Lamps && on_panel) top_ -= int(std::lround(io.MouseWheel * 3));
    if (io.MouseWheel != 0 && !on_panel && !asking) {
        const float z0 = goal_zoom_;
        goal_zoom_ = std::clamp(goal_zoom_ * std::pow(1.22f, io.MouseWheel), MinZoom(), 14.f);
        // What is under the pointer stays there; while following, the hunter does.
        if (!follow_ && io.MousePos.x > -1e6f) {
            const float ox = (io.MousePos.x - size_.x * .5f) / ui_, oy = (io.MousePos.y - size_.y * .5f) / ui_;
            gx_ += ox * (1 / z0 - 1 / goal_zoom_);
            gy_ += oy * (1 / z0 - 1 / goal_zoom_);
        }
    }
    if (ImGui::IsMouseClicked(0)) dragging_ = pressed_ = !on_panel && !asking;
    if (ImGui::IsMouseReleased(0) && pressed_) { // a press that did not move the map is a click on it
        pressed_ = false;
        if (io.MouseDragMaxDistanceSqr[0] < 36 * ui_ * ui_) Act();
    }
    if (ImGui::IsMouseClicked(1) && !on_panel && !asking) Mark();
    if (!ImGui::IsMouseDown(0)) dragging_ = false;
    if (dragging_ && io.MouseDragMaxDistanceSqr[0] >= 36 * ui_ * ui_ &&
        (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        follow_ = false;
        cx_ -= io.MouseDelta.x / k;
        cy_ -= io.MouseDelta.y / k;
        gx_ = cx_;
        gy_ = cy_;
    }
    const auto hit = [](ImGuiKey a) { return ImGui::IsKeyPressed(a, false); };
    if (list_ != List::None || asking) { // the keys do in lists and questions what the gamepad does
        const auto as = [&](ImGuiKey a, uint32_t b) {
            if (ImGui::IsKeyDown(a)) pad_.down |= b;
            if (!hit(a)) return;
            pad_.pressed |= b;
            nav_ = true;
        };
        as(ImGuiKey_UpArrow, PadUp);
        as(ImGuiKey_DownArrow, PadDown);
        as(ImGuiKey_LeftArrow, PadLeft);
        as(ImGuiKey_RightArrow, PadRight);
        as(ImGuiKey_Enter, PadA);
        as(ImGuiKey_Escape, PadB);
        if (asking) return;
    } else {
        const float step = 900 * io.DeltaTime / zoom_;
        const auto pan = [&](ImGuiKey a, float x, float y) {
            if (!ImGui::IsKeyDown(a)) return;
            follow_ = false;
            gx_ += x * step;
            gy_ += y * step;
        };
        pan(ImGuiKey_LeftArrow, -1, 0);
        pan(ImGuiKey_RightArrow, 1, 0);
        pan(ImGuiKey_UpArrow, 0, -1);
        pan(ImGuiKey_DownArrow, 0, 1);
        if (hit(ImGuiKey_Escape)) want_close = true;
        if (hit(ImGuiKey_Enter)) Act();
        if (hit(ImGuiKey_M)) Mark();
    }
    if (hit(ImGuiKey_Space)) Center();
    if (hit(ImGuiKey_Q)) {
        auto_level_ = false;
        level_ = std::max(0, level_ - 1);
    }
    if (hit(ImGuiKey_E)) {
        auto_level_ = false;
        level_ = std::min(MaxLevel(), level_ + 1);
    }
    if (hit(ImGuiKey_Tab)) SetPage((page_ + 1) % int(d_.pages.size()));
    if (hit(ImGuiKey_F)) Fit();
    if (hit(ImGuiKey_V)) {
        pins.sea = !pins.sea;
        Save();
    }
    if (hit(ImGuiKey_G)) SetList(list_ == List::Points ? List::None : List::Points);
    if (hit(ImGuiKey_O)) SetList(list_ == List::Menu ? List::None : List::Menu);
    if (hit(ImGuiKey_L)) {
        if (list_ == List::Lamps)
            list_ = List::None;
        else
            OpenLamps();
    }
}
// The gamepad: left stick moves, right stick up/down zooms, d-pad floors, L3 the hunter, R3 the dungeons, RB the
// Nightmare, LB the map menu, RT points, A travel or beacon, X marker, Y lamps, B back, View closes.
void MapView::PadInput() {
    const float dt = ImGui::GetIO().DeltaTime;
    const auto hit = [&](uint32_t b) { return (pad_.pressed & b) != 0; };
    const bool rest = list_ != List::None || ask_ != Ask::None;
    if (pad_.toggle) {
        want_close = true;
        return;
    }
    if (hit(PadL3)) { // pressing a stick also tilts it: no movement of that
        still_ = true;
        vx_ = vy_ = 0;
    }
    if (pad_.lx == 0 && pad_.ly == 0) still_ = false;
    const bool push = !rest && !still_ && (pad_.lx != 0 || pad_.ly != 0);
    const float mx = Glide(vx_, push ? pad_.lx * 1500 : 0, dt) / zoom_,
                my = Glide(vy_, push ? pad_.ly * 1500 : 0, dt) / zoom_;
    if (push || std::hypot(vx_, vy_) > 1) {
        if (push) follow_ = false;
        if (!follow_ && !rest) {
            cx_ += mx;
            cy_ += my;
            gx_ = cx_;
            gy_ = cy_;
        }
    } else
        vx_ = vy_ = 0;
    if (const float z = Glide(vz_, pad_.down & PadR3 || ask_ != Ask::None ? 0 : -pad_.ry * 1.9f, dt);
        std::fabs(z) > 1e-6f) {
        const float f = std::exp(z), lo = MinZoom();
        zoom_ = std::clamp(zoom_ * f, std::min(lo, zoom_), 14.f);
        goal_zoom_ = std::clamp(goal_zoom_ * f, lo, 14.f);
    }
    if (ask_ != Ask::None) return AskInput();
    if (list_ != List::None) return ListInput();
    held_ = 0;
    if (hit(PadB)) { // first: pressed together with another button it still closes
        want_close = true;
        return;
    }
    if (hit(PadRT)) return SetList(List::Points);
    if (hit(PadLB)) return SetList(List::Menu);
    if (hit(PadY)) return OpenLamps();
    if (hit(PadA)) return Act();
    if (hit(PadX)) return Mark();
    if (hit(PadL3)) Center();
    if (hit(PadUp)) {
        auto_level_ = false;
        level_ = std::max(0, level_ - 1);
    }
    if (hit(PadDown)) {
        auto_level_ = false;
        level_ = std::min(MaxLevel(), level_ + 1);
    }
    if (hit(PadRB)) SetPage(page_ == 1 ? 0 : 1);
    if (hit(PadR3)) SetPage(page_ == 2 ? 0 : 2);
}
void MapView::ListInput() {
    const auto hit = [&](uint32_t b) { return (pad_.pressed & b) != 0; };
    if (hit(PadLB) && list_ != List::Menu) return SetList(List::Menu);
    if (hit(PadRB) && list_ == List::Menu) return SetList(List::Points);
    const int n = Rows(), was = row_;
    // Up and down go on while held.
    const int dir = pad_.down & PadDown || pad_.ly > .45f ? 1 : pad_.down & PadUp || pad_.ly < -.45f ? -1 : 0;
    int go = hit(PadDown) ? 1 : hit(PadUp) ? -1 : 0;
    if (dir != held_) {
        held_ = dir;
        repeat_ = .38f;
        if (!go) go = dir;
    } else if (dir && (repeat_ -= ImGui::GetIO().DeltaTime) <= 0) {
        repeat_ += .085f;
        go = dir;
    }
    if (n > 0) {
        if (go) row_ = (row_ + go + n) % n;
        if (hit(PadLT)) row_ = std::max(0, row_ - 5);
        if (hit(PadRT)) row_ = std::min(n - 1, row_ + 5);
        row_ = std::clamp(row_, 0, n - 1);
    }
    if (hit(PadB) || (hit(PadY) && list_ == List::Lamps)) {
        list_ = List::None;
        held_ = 0;
        return;
    }
    if (list_ == List::Lamps && (row_ != was || reveal_) && (by_pad_ || nav_) && n > 0) {
        reveal_ = true;
        Go(Lit()[row_]);
    }
    if (hit(PadA) && n > 0) Choose(row_);
}
void MapView::AskInput() {
    const auto hit = [&](uint32_t b) { return (pad_.pressed & b) != 0; };
    if (hit(PadB)) {
        ask_ = Ask::None;
        return;
    }
    if (ask_ == Ask::Stamp) {
        const int dir = pad_.lx > .5f ? 1 : pad_.lx < -.5f ? -1 : 0;
        int go = hit(PadRight) ? 1 : hit(PadLeft) ? -1 : 0;
        if (dir != held_) {
            held_ = dir;
            go = dir ? dir : go;
        }
        pins.stamp = (pins.stamp + go + Pins::kStamps) % Pins::kStamps;
        if (hit(PadA) || hit(PadX)) PlaceMarker();
    } else if (hit(PadA)) {
        if (ask_ == Ask::Clear) {
            pins.markers.clear();
            pins.beacons.clear();
            Save();
        } else if (travel == TravelState::Ready) {
            want_travel = ask_lamp_;
            list_ = List::None;
        }
        ask_ = Ask::None;
    }
}

// --- the lists
int MapView::Rows() const {
    return list_ == List::Menu ? 10 : list_ == List::Lamps ? int(Lit().size()) : int(d_.kinds.size()) + 1;
}
void MapView::Choose(int row) {
    if (list_ == List::Lamps) {
        const int lamp = Lit()[row];
        row_ = row;
        Go(lamp);
        return SetAsk(Ask::Travel, lamp);
    }
    if (list_ == List::Menu) {
        switch (row) {
        case 0:
            Fit();
            list_ = List::None;
            return;
        case 1: pins.sea = !pins.sea; break;
        case 2: pins.hide_done = !pins.hide_done; break;
        case 3: pins.hide_unlit = !pins.hide_unlit; break;
        case 4: pins.compass = !pins.compass; break;
        case 5: pins.compass_beacons = !pins.compass_beacons; break;
        case 6: pins.compass_markers = !pins.compass_markers; break;
        case 7: pins.compass_echoes = !pins.compass_echoes; break;
        case 8:
            pins.compass_points = !pins.compass_points;
            if (pins.compass_points && shown_.empty())
                Notice(pl_ ? "Kompas pokaże kategorie włączone na liście Punkty"
                           : "The compass shows the kinds switched on in Points");
            break;
        default: return SetAsk(Ask::Clear);
        }
        return Save();
    }
    if (row == 0) {
        if (shown_.size() == d_.kinds.size())
            shown_.clear();
        else
            for (size_t q = 0; q < d_.kinds.size(); ++q) shown_.insert(int(q));
    } else if (const int k = row - 1; !shown_.erase(k))
        shown_.insert(k);
    pins.kinds.clear();
    for (const int k : shown_) pins.kinds.insert(d_.kinds[k]);
    Save();
}
void MapView::Panel(ImDrawList *l) {
    const auto t = [&](const char *pl, const char *en) { return std::string(pl_ ? pl : en); };
    const float w = PanelWidth(), x0 = size_.x - w;
    const ImVec2 mouse = by_pad_ || ask_ != Ask::None ? ImVec2{-FLT_MAX, -FLT_MAX} : ImGui::GetIO().MousePos;
    if (const Sprite *s = d_.Find("PLATE")) {
        const float q = 512 * ui_;
        l->AddImage(textures[s->tex], {x0, 0}, size_, {0, 0}, {w / q, size_.y / q}, Rgba(255, 255, 255, .96f));
    }
    l->AddLine({x0, 0}, {x0, size_.y}, Rgba(150, 140, 112, .7f), 2 * ui_);
    Text(l, {x0 + w / 2, 46 * ui_}, 36 * ui_, Rgba(240, 233, 212),
         list_ == List::Menu    ? t("Menu mapy", "Map menu")
         : list_ == List::Lamps ? t("Odkryte lampy", "Lamps lit")
                                : t("Punkty na mapie", "Points of interest"),
         .5f, .5f);
    if (const Sprite *s = d_.Find("FILIGREE")) {
        const float fw = w * .86f, fh = fw * s->h / s->w;
        Image(l, *s, {x0 + (w - fw) / 2, 74 * ui_}, {x0 + (w + fw) / 2, 74 * ui_ + fh});
    }
    const ImU32 pale = Rgba(232, 226, 208), grey = Rgba(172, 184, 192);
    const int rows = Rows();
    float row = std::min(58 * ui_, (size_.y - 170 * ui_) / float(d_.kinds.size() + 1)), y = 132 * ui_;
    int first = 0, last = rows;
    std::vector<int> lit;
    if (list_ == List::Lamps) { // a longer list than the screen: a window on it
        lit = Lit();
        row = 54 * ui_;
        const int room = std::max(1, int((size_.y - 210 * ui_) / row));
        if (reveal_) top_ = std::clamp(top_, row_ - room + 1, row_);
        reveal_ = false;
        first = top_ = std::clamp(top_, 0, std::max(0, rows - room));
        last = std::min(rows, first + room);
        if (rows > room) {
            const float h = room * row, a = y - row / 2;
            l->AddRectFilled({size_.x - 7 * ui_, a}, {size_.x - 3 * ui_, a + h}, Rgba(120, 116, 100, .3f), 2 * ui_);
            l->AddRectFilled({size_.x - 7 * ui_, a + h * first / rows}, {size_.x - 3 * ui_, a + h * last / rows},
                             Rgba(206, 190, 142, .8f), 2 * ui_);
        }
        if (!rows) {
            const bool told = progress.Lamp(0) >= 0;
            Text(l, {x0 + w / 2, y + 10 * ui_}, 23 * ui_, grey,
                 told ? t("Żadna lampa nie jest odkryta", "No lamp is lit yet")
                      : t("Gra nie podaje stanu lamp", "The game does not tell which are lit"),
                 .5f, .5f, .7f);
        }
    }
    int chosen = -1;
    for (int i = first; i < last; ++i, y += row) {
        const bool over = mouse.x > x0 && mouse.y >= y - row / 2 && mouse.y < y + row / 2,
                   here = (by_pad_ || nav_) && i == row_;
        if (over || here)
            l->AddRectFilled({x0 + 8 * ui_, y - row / 2}, {size_.x - 10 * ui_, y + row / 2},
                             Rgba(150, 160, 170, here ? .2f : .13f), 4 * ui_);
        if (here)
            l->AddRect({x0 + 8 * ui_, y - row / 2}, {size_.x - 10 * ui_, y + row / 2}, Rgba(206, 190, 142, .85f),
                       4 * ui_, 0, 1.6f * ui_);
        if (over && ImGui::IsMouseClicked(0)) chosen = i;
        if (list_ == List::Menu) {
            const std::string name[] = {t("Cały arkusz", "Whole sheet"),
                                        t("Morze", "Sea"),
                                        t("Zebrane punkty", "Collected points"),
                                        t("Nieodkryte lampy", "Lamps not lit yet"),
                                        t("Kompas", "Compass"),
                                        t("Sygnały", "Beacons"),
                                        t("Znaczniki", "Markers"),
                                        t("Utracone tętnienia krwi", "Lost blood echoes"),
                                        t("Pobliskie punkty", "Points nearby"),
                                        t("Usuń znaczniki i sygnały", "Remove markers and beacons")};
            const bool on[] = {false,
                               pins.sea,
                               !pins.hide_done,
                               !pins.hide_unlit,
                               pins.compass,
                               pins.compass_beacons,
                               pins.compass_markers,
                               pins.compass_echoes,
                               pins.compass_points,
                               false};
            const bool part = i >= 5 && i <= 8; // of the compass: nothing without it
            const float dim = part && !pins.compass ? .45f : 1;
            Text(l, {x0 + (part ? 68 : 40) * ui_, y}, (part ? 23 : 25) * ui_, Rgba(232, 226, 208, dim), name[i], 0, .5f,
                 .7f);
            if (i >= 1 && i <= 8)
                Text(l, {size_.x - 34 * ui_, y}, 22 * ui_, Rgba(172, 184, 192, dim),
                     on[i] ? t("tak", "on") : t("nie", "off"), 1, .5f, .7f);
            continue;
        }
        if (list_ == List::Lamps) {
            const Lamp &q = d_.lamps[lit[i]];
            const int page = d_.groups[q.group].page;
            const std::string where = page == 1 ? t("Koszmar", "Nightmare") : page == 2 ? t("Lochy", "Dungeons") : "";
            const float side = where.empty() ? 0 : Measure(20 * ui_, where).x + 14 * ui_,
                        free = w - (92 + 30) * ui_ - side, px = 25 * ui_;
            Icon(l, "LAMP", {x0 + 50 * ui_, y}, row * .92f);
            Text(l, {x0 + 92 * ui_, y}, px * std::min(1.f, free / Measure(px, q.name).x), pale, q.name, 0, .5f, .7f);
            if (!where.empty()) Text(l, {size_.x - 30 * ui_, y}, 20 * ui_, grey, where, 1, .5f, .7f);
            continue;
        }
        const bool all = i == 0; // the first row: all of them
        const int k = i - 1;
        int n = 0, known = 0, done = 0;
        if (!all)
            for (size_t m = 0; m < d_.marks.size(); ++m) {
                const MarkState &s = progress.Mark(m);
                if (d_.marks[m].kind != k || d_.groups[d_.marks[m].group].page != page_ || !s.here) continue;
                ++n;
                known += s.known;
                done += s.done;
            }
        const bool on = all ? shown_.size() == d_.kinds.size() : shown_.count(k) > 0;
        const float a = on ? 1 : .45f;
        if (!all) Icon(l, ("PT_" + d_.kinds[k]).c_str(), {x0 + 52 * ui_, y}, row * .82f, Rgba(255, 255, 255, a));
        // Found, of those the game keeps count of.
        const std::string count = all     ? ""
                                  : known ? std::to_string(done) + " / " + std::to_string(known)
                                          : std::to_string(n);
        const std::string label = all ? t("Wszystkie", "All") : KindLabel(d_.kinds[k], pl_);
        const float free = w - (92 + 34 + 12) * ui_ - Measure(22 * ui_, count).x;
        Text(l, {x0 + 92 * ui_, y}, 25 * ui_ * std::min(1.f, free / Measure(25 * ui_, label).x),
             Rgba(232, 226, 208, on ? 1 : .6f), label, 0, .5f, .7f);
        if (!all) Text(l, {size_.x - 34 * ui_, y}, 22 * ui_, Rgba(172, 184, 192, a), count, 1, .5f, .7f);
    }
    if (chosen >= 0) Choose(chosen);
}

// --- questions
void MapView::Question(ImDrawList *l) {
    const auto t = [&](const char *pl, const char *en) { return std::string(pl_ ? pl : en); };
    const bool seals = ask_ == Ask::Stamp, ready = ask_ != Ask::Travel || travel == TravelState::Ready;
    const float free = size_.x - PanelWidth(), cell = 84 * ui_;
    const float w = std::min(free - 20 * ui_, seals ? cell * Pins::kStamps + 60 * ui_ : 860 * ui_),
                h = (seals ? 230 : 250) * ui_;
    const ImVec2 a{(free - w) / 2, seals ? size_.y * .5f + 90 * ui_ : (size_.y - h) / 2}, b{a.x + w, a.y + h};
    if (!seals) l->AddRectFilled({0, 0}, size_, Rgba(4, 6, 9, .45f));
    l->AddRectFilled(a, b, Rgba(14, 17, 21, .96f), 4 * ui_);
    l->AddRect(a, b, Rgba(150, 140, 112, .8f), 4 * ui_, 0, 2 * ui_);
    const float cx = (a.x + b.x) / 2;
    const auto line = [&](float y, float px, ImU32 c, const std::string &s) {
        px *= ui_;
        Text(l, {cx, a.y + y * ui_}, px * std::min(1.f, (w - 50 * ui_) / Measure(px, s).x), c, s, .5f, .5f, .7f);
    };
    std::string yes;
    if (seals) {
        yes = t("Postaw", "Place");
        const float s = std::min(cell, (w - 40 * ui_) / Pins::kStamps), x = cx - s * (Pins::kStamps - 1) / 2,
                    y = a.y + 88 * ui_;
        line(28, 26, Rgba(240, 233, 212), t("Znacznik", "Marker"));
        for (int i = 0; i < Pins::kStamps; ++i) {
            const ImVec2 c{x + s * i, y};
            const ImVec2 m = ImGui::GetIO().MousePos;
            if (!by_pad_ && ImGui::IsMouseClicked(0) && std::hypot(m.x - c.x, m.y - c.y) < s / 2) {
                pins.stamp = i;
                PlaceMarker();
                return;
            }
            if (i == pins.stamp) Icon(l, "SEAL_ON", c, s * 1.02f);
            Icon(l, ("SEAL_" + std::to_string(i)).c_str(), c, s * (i == pins.stamp ? .82f : .7f),
                 Rgba(255, 255, 255, i == pins.stamp ? 1 : .7f));
        }
    } else if (ask_ == Ask::Clear) {
        yes = t("Usuń", "Remove");
        line(70, 34, Rgba(240, 233, 212),
             t("Usunąć wszystkie znaczniki i sygnały?", "Remove all markers and beacons?"));
        line(124, 24, Rgba(172, 184, 192),
             t("Znaczniki: ", "Markers: ") + std::to_string(pins.markers.size()) + t(", sygnały: ", ", beacons: ") +
                 std::to_string(pins.beacons.size()));
    } else {
        yes = t("Podróżuj", "Travel");
        line(70, 38, Rgba(240, 233, 212), d_.lamps[ask_lamp_].name);
        line(124, 24, ready ? Rgba(172, 184, 192) : Rgba(222, 150, 120),
             ready ? t("Podróżować do tej lampy?", "Travel to this lamp?")
             : travel == TravelState::Boss
                 ? t("Nie można podróżować podczas walki z bossem", "Cannot travel during a boss fight")
                 : t("Podróż wymaga włączonego Hunter's Atlas z podróżą w ustawieniach bbport",
                     "Travel needs Hunter's Atlas with travel switched on in bbport's settings"));
    }
    // The two answers; with the mouse they are buttons.
    const auto answer = [&](float x, uint32_t pad, const char *key, const std::string &s, bool can) {
        const float ts = 26 * ui_, tw = Measure(ts, s).x, y = b.y - 46 * ui_;
        const float kw = by_pad_ ? 46 * ui_ : std::max(38 * ui_, Measure(22 * ui_, key).x + 22 * ui_),
                    full = kw + 12 * ui_ + tw, left = x - full / 2;
        if (by_pad_)
            Glyph(l, pad, left, y, kw, true);
        else {
            if (const Sprite *k = d_.Find("KEY")) Image(l, *k, {left, y - 19 * ui_}, {left + kw, y + 19 * ui_});
            Text(l, {left + kw / 2, y}, 22 * ui_, Rgba(232, 226, 208), key, .5f, .5f, 0);
        }
        const ImVec2 m = ImGui::GetIO().MousePos;
        const bool over = !by_pad_ && std::fabs(m.x - x) < full / 2 + 14 * ui_ && std::fabs(m.y - y) < 28 * ui_;
        Text(l, {left + kw + 12 * ui_, y}, ts, Rgba(232, 226, 208, can ? over ? 1 : .85f : .35f), s, 0, .5f, .7f);
        return over && can && ImGui::IsMouseClicked(0);
    };
    if (ready && answer(cx - w * .2f, PadA, "Enter", yes, true)) {
        pad_ = {};
        pad_.pressed = PadA;
        AskInput();
        pad_ = {};
        return;
    }
    if (answer(ready ? cx + w * .2f : cx, PadB, "Esc", t("Anuluj", "Cancel"), true)) ask_ = Ask::None;
}
void MapView::Banner(ImDrawList *l) {
    const std::string &s = busy_.empty() ? notice_ : busy_;
    if (busy_.empty() && (notice_left_ -= ImGui::GetIO().DeltaTime) <= 0) return;
    const float a = busy_.empty() ? std::min(1.f, notice_left_ * 2) : 1, px = 30 * ui_, y = 210 * ui_;
    if (const Sprite *b = d_.Find("BAND")) {
        const float w = Measure(px, s).x * .5f + 190 * ui_;
        Image(l, *b, {size_.x / 2 - w, y - 48 * ui_}, {size_.x / 2 + w, y + 48 * ui_}, Rgba(255, 255, 255, a));
    }
    Text(l, {size_.x / 2, y}, px, Rgba(240, 233, 212, a), s, .5f, .5f);
}

// --- hints
// One gamepad button as on an Xbox controller, on the original's blank disc and key. Returns its width.
float MapView::Glyph(ImDrawList *l, uint32_t b, float x, float y, float h, bool draw) const {
    const auto disc = [&](const char *n) {
        if (draw) Icon(l, n, {x + h / 2, y}, h);
        return h;
    };
    const auto letter = [&](const char *t, ImU32 c, float s = .62f) {
        if (draw) Text(l, {x + h / 2, y}, h * s, c, t, .5f, .5f, 0);
    };
    const auto stick = [&](const char *t, ImU32 c) {
        disc("PAD");
        if (draw) l->AddCircle({x + h / 2, y}, h * .30f, Rgba(232, 226, 208, .75f), 24, std::max(1.f, h * .045f));
        letter(t, c, .42f);
    };
    const ImU32 pale = Rgba(236, 231, 214);
    switch (b) {
    case PadA:
        disc("PAD");
        letter("A", Rgba(118, 200, 92));
        return h;
    case PadB:
        disc("PAD");
        letter("B", Rgba(232, 86, 78));
        return h;
    case PadX:
        disc("PAD");
        letter("X", Rgba(96, 150, 232));
        return h;
    case PadY:
        disc("PAD");
        letter("Y", Rgba(238, 196, 70));
        return h;
    case PadUp: return disc("PAD_UP");
    case PadDown: return disc("PAD_DOWN");
    case PadL3:
    case PadR3: {
        stick(b == PadL3 ? "L" : "R", pale);
        if (draw) {
            const float t = y - h * .55f, r = h * .13f;
            l->AddTriangleFilled({x + h / 2 - r, t - r * .6f}, {x + h / 2 + r, t - r * .6f}, {x + h / 2, t + r * .8f},
                                 pale);
        }
        return h;
    } // pressed: an arrow onto it
    case PadLeft: stick("L", pale); return h;
    case PadRight: stick("R", pale); return h; // here: the sticks themselves
    default: break;
    }
    const char *t = b == PadLB ? "LB" : b == PadRB ? "RB" : b == PadLT ? "LT" : "RT";
    const bool trigger = b == PadLT || b == PadRT;
    const float w = h * 1.34f, k = h * (trigger ? .44f : .36f);
    if (draw) {
        const ImVec2 a{x, y - k}, c{x + w, y + k};
        const float r = h * (trigger ? .36f : .24f);
        const ImDrawFlags f = trigger      ? ImDrawFlags_RoundCornersTop
                              : b == PadLB ? ImDrawFlags_RoundCornersTopLeft | ImDrawFlags_RoundCornersBottomRight
                                           : ImDrawFlags_RoundCornersTopRight | ImDrawFlags_RoundCornersBottomLeft;
        l->AddRectFilled({a.x, a.y + 2 * ui_}, {c.x, c.y + 2 * ui_}, Rgba(0, 0, 0, .5f), r, f);
        l->AddRectFilled(a, c, Rgba(26, 27, 29), r, f);
        l->AddRect(a, c, Rgba(150, 146, 132, .95f), r, f, std::max(1.f, h * .05f));
        Text(l, {x + w / 2, y}, h * .5f, pale, t, .5f, .5f, 0);
    }
    return w;
}
void MapView::Hints(ImDrawList *l) {
    struct Hint {
        const char *key;
        uint32_t b1, b2;
        const char *text;
        bool spare = false; // left out where the row is too long
    };
    std::vector<Hint> v;
    const auto t = [&](const char *pl, const char *en) { return pl_ ? pl : en; };
    const Target at = list_ == List::None ? Under(kLamp | kBeacon) : Target{};
    const char *act = at.kind == kLamp     ? t("Podróżuj", "Travel")
                      : at.kind == kBeacon ? t("Usuń sygnał", "Remove beacon")
                                           : t("Sygnał", "Beacon"),
               *mark = list_ == List::None && Under(kMarker).kind == kMarker ? t("Usuń znacznik", "Remove marker")
                                                                             : t("Znacznik", "Marker");
    if (ask_ == Ask::Stamp && by_pad_)
        v = {{nullptr, PadLeft, 0, t("Wybierz", "Choose")}};
    else if (ask_ != Ask::None)
        return;
    else if (!by_pad_ && list_ != List::None)
        v = {{"Esc", 0, 0, t("Wstecz", "Back")}, {"Enter", 0, 0, t("Wybierz", "Select")}};
    else if (!by_pad_)
        v = {{"Esc", 0, 0, t("Zamknij", "Close")},
             {"Enter", 0, 0, act},
             {"M", 0, 0, mark},
             {"L", 0, 0, t("Lampy", "Lamps")},
             {"G", 0, 0, t("Punkty", "Points")},
             {pl_ ? "Spacja" : "Space", 0, 0, t("Do tropiciela", "To the hunter")},
             {"Q / E", 0, 0, t("Piętro", "Floor")},
             {"Tab", 0, 0, t("Arkusz", "Sheet")},
             {"F", 0, 0, t("Cały arkusz", "Whole sheet"), true},
             {"O", 0, 0, t("Menu mapy", "Map menu")}};
    else if (list_ != List::None) {
        v = {{nullptr, PadB, 0, t("Wstecz", "Back")},
             {nullptr, PadA, 0, list_ == List::Lamps ? t("Podróżuj", "Travel") : t("Wybierz", "Select")},
             {nullptr, PadUp, PadDown, t("Lista", "List")}};
        if (list_ != List::Menu) v.push_back({nullptr, PadLT, PadRT, t("Szybciej", "Faster")});
        if (list_ == List::Points) v.push_back({nullptr, PadLB, 0, t("Menu mapy", "Map menu")});
        if (list_ == List::Menu) v.push_back({nullptr, PadRB, 0, t("Punkty", "Points")});
    } else
        v = {{nullptr, PadB, 0, t("Zamknij", "Close")},
             {nullptr, PadA, 0, act},
             {nullptr, PadX, 0, mark},
             {nullptr, PadY, 0, t("Lampy", "Lamps")},
             {nullptr, PadRT, 0, t("Punkty", "Points")},
             {nullptr, PadLeft, 0, t("Przesuń", "Move"), true},
             {nullptr, PadRight, 0, t("Zbliżenie", "Zoom"), true},
             {nullptr, PadL3, 0, t("Do tropiciela", "To the hunter")},
             {nullptr, PadUp, PadDown, t("Piętro", "Floor")},
             {nullptr, PadRB, 0, page_ == 1 ? "Yharnam" : t("Koszmar", "Nightmare")},
             {nullptr, PadR3, 0, page_ == 2 ? t("Powierzchnia", "Surface") : t("Lochy", "Dungeons")},
             {nullptr, PadLB, 0, t("Menu mapy", "Map menu")}};
    const Sprite *key = d_.Find("KEY");
    const float room = size_.x - PanelWidth() - 92 * ui_;
    const auto run = [&](float s, bool draw) {
        const float ts = 24 * s, gh = 48 * s, y = size_.y - 50 * ui_;
        float x = 46 * ui_;
        for (const Hint &h : v) {
            float w;
            if (h.key) {
                w = std::max(38 * s, Measure(ts, h.key).x + 22 * s);
                if (draw && key) Image(l, *key, {x, y - 19 * s}, {x + w, y + 19 * s});
                if (draw) Text(l, {x + w / 2, y}, ts * .92f, Rgba(232, 226, 208), h.key, .5f, .5f, 0);
            } else {
                w = Glyph(l, h.b1, x, y, gh, draw);
                if (h.b2) w += 3 * s + Glyph(l, h.b2, x + w + 3 * s, y, gh, draw);
            }
            x += w + (h.key ? 12 : 9) * s;
            if (draw) Text(l, {x, y}, ts, Rgba(200, 204, 204), h.text, 0, .5f, .8f);
            x += Measure(ts, h.text).x + (h.key ? 34 : 28) * s;
        }
        return x - 46 * ui_;
    };
    // On a narrow screen the well-known ones go first, then the row shrinks to fit.
    if (run(ui_, false) > room) std::erase_if(v, [](const Hint &h) { return h.spare; });
    run(ui_ * std::min(1.f, room / run(ui_, false)), true);
}
} // namespace ym
