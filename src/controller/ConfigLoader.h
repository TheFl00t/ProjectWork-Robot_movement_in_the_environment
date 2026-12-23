#pragma once

#include "../config.h"
#include "../json.hpp"
#include "../model/RobotProfile.h"
#include "../model/RouteFile.h"
#include "Scene.h"
#include "SideTabManager.h"
#include "HudConfig.h"
#include "TelemetryLayout.h"
#include "SectionOrder.h"
#include "../model/ActionHints.h"
#include "../model/CommandSearch.h"

#include <filesystem>
#include <string>
#include <vector>

using json = nlohmann::json;

// Налаштування вікна, камери та сесії додатку (група App -> settings.json)
struct AppWindowSettings {
    int width = 1280;
    int height = 800;
    bool maximized = false;
    bool followRobot = false;
    bool lockViewOnLayoutChange = false;
    bool showFpsOverlay = true;
    bool showHud = true;
    bool hideHudWithUi = false;
    // ui.key_hints: essential / all / off (старі файли -> essential)
    KeyHintMode keyHints = KeyHintMode::Essential;
    // ui.palette_place: top / center (старі файли -> top)
    PalettePlace palettePlace = PalettePlace::Top;
    // що показує HUD і в якому порядку (ui.hud_items)
    std::vector<HudItem> hudItems = defaultHudItems();
    // ui.hud_pos / hud_scale / hud_opacity
    HudStyle hudStyle;
    // висота графіків Telemetry (ui.telemetry)
    TelemetryLayout telemetryLayout;
    // ширина правої колонки Setup, px (0 = автоматична)
    float experimentsSideWidth = 0.0f;
    // розділи панелей: порядок, згорнуті (ui.section_groups)
    SectionStore sectionGroups;
    bool snapToGrid = false;
    float snapStep = 20.0f;
    std::string lastMap = "config.json";
    std::string lastProfile = "default";
    std::vector<std::string> recentMaps;
    std::string dockLayoutIni;
    SideTabManager sideTabs;
};

class ConfigLoader {
private:
    static std::string drawModeToString(DrawMode mode);
    static DrawMode stringToDrawMode(const std::string& str);
    static glm::vec4 parseColor(const json& colorData);
    static json serializeStyle(const RenderStyle& style);
    static void parseStyleInto(const json& styleData, RenderStyle& style);

public:
    // Пошук базової директорії ресурсів (поточна папка або папка з .exe)
    static std::filesystem::path getBaseDir();
    static std::string resolveDataPath(const std::string& relativeOrAbsPath);
    static std::string getConfigPath(const std::string& fileName, bool showLog = true);
    static std::string sanitizeStemName(const std::string& rawName);

    // Списки карт (config.json + maps/*.json) і профілів (robots/*.json)
    static std::vector<std::string> listAvailableMaps();
    static std::vector<std::string> listAvailableProfiles();
    // Маршрути: routes/*.json (блок meta, далі точки)
    struct RouteFileInfo {
        std::string stem;     // назва файлу без .json
        std::string name;     // meta.name
        std::string mapFile;  // meta.map: для якої карти маршрут
    };
    static std::vector<RouteFileInfo> listRoutes();
    static bool saveRoute(const std::string& fileName, const RouteData& route, std::string* outError = nullptr);
    static bool loadRoute(const std::string& fileName, RouteData& outRoute, std::string& outError);

    static void pushRecentMap(std::vector<std::string>& recent, const std::string& mapPath, size_t maxCount = 5);

    // Вікно (App settings)
    static void loadWindowSettings(const std::string& settingsFile, const std::string& fallbackMapFile, int& width, int& height, bool& maximized);
    static void loadWindowSize(const std::string& fileName, int& width, int& height);

    // Завантаження та збереження карти світу (Map group)
    static std::unique_ptr<Scene> tryLoadMap(const std::string& fileName, std::string& outError, RobotProfile* outLegacyProfile = nullptr, bool* outHasLegacyRobot = nullptr);
    static std::unique_ptr<Scene> loadScene(const std::string& fileName, int winWidth = 1280, int winHeight = 800);
    static bool saveScene(const std::string& fileName, Scene* scene, std::string* outError = nullptr);
    // Карта як JSON і її застосування до сцени (на них стоїть Undo / Redo редактора)
    static json mapToJson(Scene* scene);
    static bool applyMapJson(const json& data, Scene& scene, std::string* outError = nullptr);
    // nullptr і порожній outError = невідомий тип
    static std::unique_ptr<Obstacle> obstacleFromJson(const json& obsData, std::string& outError);

    // Профілі робота (Robot profile group)
    static RobotProfile extractRobotProfile(const Scene& scene, const std::string& name = "default");
    static void applyRobotProfile(Scene& scene, const RobotProfile& profile);
    static json robotProfileToJson(const RobotProfile& profile);
    static void robotProfileFromJson(const json& data, RobotProfile& prof);
    static bool loadRobotProfile(const std::string& fileName, RobotProfile& outProfile, std::string& outError);
    static bool saveRobotProfile(const std::string& fileName, const RobotProfile& profile, std::string* outError = nullptr);
    static bool profilesApproximatelyEqual(const RobotProfile& a, const RobotProfile& b);

    // Налаштування додатку та сумісність зі старими settings.json / config.json
    static bool isLegacySettingsFile(const std::string& fileName);
    static void loadLegacyRobotOverrides(const std::string& settingsFile, RobotProfile& inOutProfile);
    static void loadAppSettings(const std::string& fileName, Scene* scene, bool applyLegacyRobotDefaults = false, AppWindowSettings* winSettings = nullptr);
    static void saveAppSettings(const std::string& fileName, Scene* scene, bool includeLegacyRobotDefaults = false, const AppWindowSettings* winSettings = nullptr);
    static void resetToDefaults(Scene* scene, const std::string& defaultsFile = "settings_default.json", bool syncSessionFile = true);
};
