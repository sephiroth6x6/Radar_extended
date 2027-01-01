// File: Plugins/Radar/src/Radar.cpp
//
// Radar test plugin (SDK v6).
//
// Demonstrates that the v6 SDK is sufficient for a real radar overlay:
//   - No direct memory reads (everything goes through ctx()->Service.Method())
//   - No hardcoded offsets
//   - Renders Monsters / NPCs / Chests / AreaTransitions / Player + walkable
//     map onto the large-map overlay via ctx()->Render.GridToLargeMap()
//
// Settings persist via RadarSettings::Save/Load (see RadarSettings.h).
//
// PLUGIN_EXPORTS is set in the vcxproj preprocessor definitions, which makes
// PluginSDK.h emit the PluginSDK_AttachHost export and define PLUGIN_API as
// __declspec(dllexport).
//
// Texts follow the program language (PluginI18n.h): lang/<code>.json next to the
// DLL, English compiled in through lang_en.generated.h (python
// tools/plugin_i18n/gen.py Plugins/Radar after editing lang/en.json).

#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "lang_en.generated.h"   // once per DLL, after PluginSDK.h

#include "RadarSettings.h"
#include "SettingsFile.h"
#include "Extended.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace I18n = PluginSDK::I18n;

class RadarPlugin : public PluginSDK::Plugin {
public:
    const char* GetName() const override { return "Radar extended"; }
    bool        WantsOverlay() const override { return true; }

    void OnEnable(bool /*isGameAttached*/) override {
        if (ctx()->ImGuiContext) {
            ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        }
        std::lock_guard lock(guard);loadBaseSettings();load();clearDraft();overviewFilter=0;explorer=Explorer{};nextScan=0;pathReport=nullptr;completion.clear();nextCompletion=0;applyWideScan(true);

        // No grid load here and no OnAreaChange: the event fires when the worker
        // sees the area change, before the new walkable grid may be parsed.
        // DrawUI polls the grid pointer instead and rebuilds its point cache
        // when it changes.

        ctx()->Log.Info("Radar v6 enabled");
    }

    void OnDisable() override {
        std::lock_guard lock(guard);ctx()->Overlay.SetEntityScanFlags(0);ctx()->Overlay.SetIncludeSleepingEntities(false);save();saveBaseSettings();textures.clear();marks.clear();routes.clear();
        m_walkable.Reset();
        for (auto& level : m_levels) std::vector<WalkPoint>().swap(level);
        std::vector<ImVec2>().swap(m_dots);
        std::vector<PluginSDK::Entity>().swap(m_entities);
        m_heightFactor = 0.f; m_heightMeasured=false;
        ctx()->Log.Info("Radar v6 disabled");
    }

    void DrawSettings() override {
        // A separate menu window draws the settings in its own ImGui context.
        if (ctx()->ImGuiContext) {
            ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        }
        std::lock_guard lock(guard);
        if(!notice.empty())ImGui::TextWrapped("%s",notice.c_str());
        if(!loaded||!ImGui::BeginTabBar("Radar extended"))return;
        if(ImGui::BeginTabItem("General Settings")){
            section("Radar Overlay");
            toggle("Enable Radar Overlay",opts.overlay);sameIf(150);
            toggle("Terrain overlay",m_s.DrawWalkable);sameIf(120);
            dirty|=ImGui::ColorEdit4("Terrain color",&m_s.WalkableColor.x,ImGuiColorEditFlags_NoInputs);
            section("Visibility");
            toggle("Hide in towns and hideouts",opts.town);sameIf(180);
            toggle("Hide when alt-tabbed",opts.foreground);sameIf(110);
            toggle("Hide on pause",opts.pause);
            section("Performance");ImGui::SetNextItemWidth(160);
            dirty|=ImGui::SliderInt("Max entities",&opts.limit,1,4096,"%d",ImGuiSliderFlags_AlwaysClamp);
            section("Radar Filters");
            toggle("Monsters",m_s.DrawMonsters);sameIf(90);toggle("NPCs",m_s.DrawNpcs);sameIf(95);
            toggle("Chests",m_s.DrawChests);sameIf(120);toggle("Transitions",m_s.DrawTransitions);
            section("Completion Settings");
            toggle("Include opened chests",opts.opened);sameIf(190);toggle("Hide completed mechanics",opts.hideCompleted);
            section("Layout Settings");
            toggle("Lock column widths",opts.lockColumns);
            ImGui::BeginDisabled(opts.lockColumns);
            if(ImGui::Button("Reset column widths")){opts.columnWidths=RadarTargets::defaultColumnWidths;dirty=true;}
            ImGui::EndDisabled();
            ImGui::EndTabItem();
        }
        if(ImGui::BeginTabItem("Icon Management",nullptr,focusCustom?ImGuiTabItemFlags_SetSelected:0)){
            if(ImGui::BeginTabBar("icons")){
                if(ImGui::BeginTabItem("Overview")){overview();ImGui::EndTabItem();}
                if(ImGui::BeginTabItem("Pathing")){pathing();ImGui::EndTabItem();}
                if(ImGui::BeginTabItem("Custom",nullptr,focusCustom?ImGuiTabItemFlags_SetSelected:0)){focusCustom=false;custom();ImGui::EndTabItem();}
                ImGui::EndTabBar();
            }ImGui::EndTabItem();
        }
        if(ImGui::BeginTabItem("Entity Scan")){entityExplorer();ImGui::EndTabItem();}
        ImGui::EndTabBar();
        if(dirty){applyWideScan();nextScan=0;if(!ImGui::IsAnyItemActive()){save();saveBaseSettings();}}
    }

    void DrawUI() override {
        std::lock_guard lock(guard);
        if (!loaded||!opts.overlay||!ctx()->Game.IsInGame()||
            (opts.town&&ctx()->Game.IsTownOrHideout())||(opts.foreground&&!ctx()->Game.IsForeground()))return;
        if (ctx()->ImGuiContext) {
            ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        }
        // Completion is observed even when the large map is closed; pathfinding
        // and marker rendering remain gated by the map transform.
        const PluginSDK::MapTransform t = ctx()->Render.GetLargeMapTransform();
        if (!t.IsVisible || !std::isfinite(t.ScaleX) || !std::isfinite(t.ScaleY) ||
            t.ScaleX == 0.f || t.ScaleY == 0.f) { pollCompletion(); return; }

        const PluginSDK::Entity player = ctx()->Entities.GetPlayer();
        if(!player.IsValid)return;
        // The host projection takes heights RELATIVE to the player (the built-in
        // radar passes entityZ - playerZ); absolute heights shift every point.
        const float playerZ = player.TerrainHeight;

        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        if (!dl) return;
        const MapView view{t, HeightFactor(t), playerZ, m_heightMeasured, dl->GetClipRectMin(), dl->GetClipRectMax()};

        if (m_s.DrawWalkable) {
            RefreshWalkableCache();
            DrawWalkable(dl, view);
        } else if (m_walkable.Valid()) {
            // Do not keep an old area's grid pinned while the layer is off.
            m_walkable.Reset();
            for (auto& level : m_levels) level.clear();
        }
        paint(dl,player,view);
    }

    void SaveSettings() override {
        std::lock_guard lock(guard);save();
        saveBaseSettings();
    }

private:
    SettingsFile baseFile;
    void loadBaseSettings() {
        m_s = RadarSettings{};
        baseFile.Load(DirectoryPath() / "config" / "settings.json",
            [this](const std::string& text) {
                try { if(!Json::parse(text).is_object()) return false; }
                catch (...) { return false; }
                return m_s.FromText(text);
            }, [this] { return m_s.ToText(); });
        if (const auto problem = baseFile.TakeProblem(); !problem.empty())
            ctx()->Log.Warn(("[Radar extended] " + problem).c_str());
    }
    void saveBaseSettings() {
        const auto text=m_s.ToText();
        if(baseFile.ShouldReadAgain(text))loadBaseSettings();
        else if(!baseFile.Save(text))ctx()->Log.Warn("[Radar extended] Cannot save settings.json");
    }
    // A single transform per frame, shared by terrain, routes and icons.
    struct MapView {
        PluginSDK::MapTransform t;
        float heightFactor, playerZ;
        bool measured;
        ImVec2 clipMin, clipMax;
        ImVec2 Project(float x,float y,float z) const {
            const float dx=x-t.PlayerGridX,dy=y-t.PlayerGridY;
            return {t.CenterX+t.ScaleX*(dx-dy),
                    t.CenterY+t.ScaleY*((z-playerZ)*heightFactor-(dx+dy))};
        }
        bool Shows(const ImVec2& p,float margin) const {
            return p.x>=clipMin.x-margin&&p.x<=clipMax.x+margin&&
                   p.y>=clipMin.y-margin&&p.y<=clipMax.y+margin;
        }
    };
    bool projectTarget(const MapView& view,float x,float y,float z,ImVec2& at) {
        if(view.measured)at=view.Project(x,y,z);
        else if(!ctx()->Render.GridToLargeMap(x,y,z-view.playerZ,at.x,at.y))return false;
        return std::isfinite(at.x)&&std::isfinite(at.y);
    }
    // Every kStep-th cell on each axis is a walkable dot.
    static constexpr int   kStep = 4;
    // Neighbouring walkable dots are at least this far apart on screen: the
    // lattice is thinned (by powers of two) until they are.
    static constexpr float kMinDotSpacingPx = 12.f;
    // At most this many walkable dots per frame. A zoomed-out large map has
    // hundreds of thousands of on-screen samples; drawing them all costs the whole
    // program its frame rate even when DrawUI itself is fast (the vertices are
    // rebuilt and uploaded every frame).
    static constexpr size_t kMaxDots = 20000;
    // Lattice levels: a point is in level L when ix and iy are both multiples of
    // 2^L but not both of 2^(L+1) (the last level keeps the rest), so levels >= L
    // form an even lattice with step kStep * 2^L.
    static constexpr int kLevels = 6;

    struct WalkPoint {
        uint16_t ix, iy;   // grid cell = (ix * kStep, iy * kStep)
        float    z;        // terrain height of that cell
    };

    static int LevelOf(unsigned ix, unsigned iy) {
        const unsigned v = ix | iy;
        int level = 0;
        while (level < kLevels - 1 && (v & (1u << level)) == 0) ++level;
        return level;
    }

#include "Controls.inl"
#include "Groups.inl"
#include "Route.inl"
#include "Explorer.inl"
    void RefreshWalkableCache() {
        auto current = ctx()->Terrain.GetWalkableGrid();
        if (current.Data() == m_walkable.Data()) return;
        PluginSDK::HeightGridHandle heights = ctx()->Terrain.GetHeightGrid();
        // A publish between the two calls would pair this grid with another
        // area's heights: try again next frame.
        if (ctx()->Terrain.GetWalkableGrid().Data() != current.Data()) return;
        m_walkable = std::move(current);
        BuildWalkPoints(heights);
    }

    void BuildWalkPoints(const PluginSDK::HeightGridHandle& heights) {
        for (auto& level : m_levels) level.clear();
        if (!m_walkable.Valid()) return;
        const uint8_t* grid = m_walkable.Data();
        const int w = m_walkable.Width();
        const int h = m_walkable.Height();
        const size_t sizeBytes = m_walkable.SizeBytes();
        if (!grid || w <= 0 || h <= 0 || sizeBytes == 0) return;
        if (w / kStep > 0xFFFF || h / kStep > 0xFFFF) return;

        const float* hd = heights.Valid() ? heights.Data() : nullptr;
        const int hw = heights.Width();
        const int hh = heights.Height();

        // POE2 packs the walkable grid as 4-bit-per-tile (even column = low
        // nibble, odd column = high nibble). Reference: ComputeWalkablePixelsImpl
        // in POEFixer/radar/radar/Radar.cpp. Non-zero cell == walkable.
        const size_t rowStrideBytes = static_cast<size_t>(w / 2);
        for (int gy = 0; gy < h; gy += kStep) {
            for (int gx = 0; gx < w; gx += kStep) {
                // Bounded by the handle's buffer size in case dims and buffer
                // ever drift apart.
                const size_t byteIdx = static_cast<size_t>(gy) * rowStrideBytes
                                     + static_cast<size_t>(gx / 2);
                if (byteIdx >= sizeBytes) continue;
                const uint8_t cell = (gx & 1) ? (grid[byteIdx] >> 4)
                                              : (grid[byteIdx] & 0x0F);
                if (cell == 0) continue;
                // The height grid has its own dimensions; outside it the height
                // is 0, as Terrain.GetTerrainHeight answers.
                float z = 0.f;
                if (hd && gx < hw && gy < hh)
                    z = hd[static_cast<size_t>(gy) * static_cast<size_t>(hw) + static_cast<size_t>(gx)];
                const unsigned ix = static_cast<unsigned>(gx / kStep);
                const unsigned iy = static_cast<unsigned>(gy / kStep);
                m_levels[LevelOf(ix, iy)].push_back(
                    { static_cast<uint16_t>(ix), static_cast<uint16_t>(iy), z });
            }
        }
    }

    // The projection's height factor is the profile's world-to-grid constant
    // (about 0.092), NOT Terrain.GetWorldToGridConvertor() (world units per cell,
    // about 10.9). Read it back from the host projection: at the player's own
    // cell only the height term moves the point. Both probes match the transform
    // exactly when they saw the same host frame; otherwise keep the last value.
    float HeightFactor(const PluginSDK::MapTransform& t) {
        constexpr float kProbeZ = 1000.f;
        float ax = 0.f, ay = 0.f, bx = 0.f, by = 0.f;
        if (ctx()->Render.GridToLargeMap(t.PlayerGridX, t.PlayerGridY, 0.f, ax, ay) &&
            ctx()->Render.GridToLargeMap(t.PlayerGridX, t.PlayerGridY, kProbeZ, bx, by) &&
            ax == t.CenterX && ay == t.CenterY && bx == t.CenterX) {
            const float f = (by - ay) / (kProbeZ * t.ScaleY);
            if (std::isfinite(f)&&f>0.f) {m_heightFactor = f;m_heightMeasured=true;}
        }
        if (m_heightFactor == 0.f) {
            const float conv = ctx()->Terrain.GetWorldToGridConvertor();
            if (conv > 0.f) m_heightFactor = 1.f / conv;
        }
        return m_heightFactor;
    }

    // Projects the cached points locally with the frame's transform (the same
    // math as Render.GridToLargeMap) and draws only the on-screen ones.
    void DrawWalkable(ImDrawList* dl, const MapView& view) {
        const float spacing = kStep * std::hypot(view.t.ScaleX, view.t.ScaleY);

        // Coarse to fine: a finer level is added only while the dots stay at least
        // kMinDotSpacingPx apart and the frame stays within kMaxDots.
        m_dots.clear();
        for (int level = kLevels - 1; level >= 0; --level) {
            if (spacing * static_cast<float>(1u << level) < kMinDotSpacingPx) break;
            const size_t before = m_dots.size();
            for (const WalkPoint& p : m_levels[level]) {
                const auto at=view.Project(float(p.ix*kStep),float(p.iy*kStep),p.z);
                if(!view.Shows(at,2.f))continue;
                m_dots.push_back(at);
                if(m_dots.size()>kMaxDots)break;
            }
            if (m_dots.size() > kMaxDots) {
                m_dots.resize(before);
                break;
            }
        }

        const float size = 2.f;
        const ImU32 color = ImGui::ColorConvertFloat4ToU32(m_s.WalkableColor);
        for (const ImVec2& d : m_dots) {
            // StrokeLegacy keeps the 4-vertex rectangle: since ImGui 1.93 a rect at
            // fractional coordinates otherwise takes the anti-aliased fill (8
            // vertices, 30 indices), about three times the cost.
            dl->AddRectFilled(d, ImVec2(d.x + size, d.y + size), color,
                              0.0f, ImDrawFlags_StrokeLegacy);
        }
    }

    RadarSettings                   m_s;
    PluginSDK::WalkableGridHandle   m_walkable;
    std::vector<WalkPoint>          m_levels[kLevels];
    std::vector<ImVec2>             m_dots;   // this frame's walkable dots
    std::vector<PluginSDK::Entity>  m_entities;   // this frame's drawn entity types
    float                           m_heightFactor = 0.f;
    bool                            m_heightMeasured = false;
};

// ----------------------------------------------------------------------------
// v6 factory exports
// ----------------------------------------------------------------------------

extern "C" PLUGIN_API PluginSDK::Plugin* CreatePlugin() {
    return new RadarPlugin();
}

extern "C" PLUGIN_API void DestroyPlugin(PluginSDK::Plugin* p) {
    delete p;
}

// Plugin info: the host checks it before CreatePlugin; the publish tool reads it.
POEFIXER_PLUGIN_INFO(
    "Radar_extended",
    "Radar extended",
    "0.1.9",
    "sephiroth6x6 / POEFixer",
    "Draws nearby monsters, NPCs, chests, area transitions and the walkable map on the in-game large map.")

