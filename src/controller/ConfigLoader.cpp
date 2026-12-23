#include "ConfigLoader.h"
#include "LidarProcessor.h"
#include "../constants.h"
#include "../model/CircleObstacle.h"
#include "../model/RectObstacle.h"
#include "../model/TextOrder.h"

#include <algorithm>
#include <cmath>

#ifdef _WIN32
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {
fs::path utf8ToPath(const std::string& utf8Str) {
    return fs::u8path(utf8Str);
}
} // namespace

fs::path ConfigLoader::getBaseDir() {
    std::error_code ec;
    fs::path cwd = fs::current_path(ec);
    if (!ec) {
        if (fs::exists(cwd / "config.json", ec) || fs::exists(cwd / "maps", ec) || fs::exists(cwd / "robots", ec)) {
            return cwd;
        }
    }

#ifdef _WIN32
    char modulePath[MAX_PATH] = {};
    DWORD len = GetModuleFileNameA(NULL, modulePath, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        fs::path exeDir = fs::path(modulePath).parent_path();
        if (fs::exists(exeDir / "config.json", ec) || fs::exists(exeDir / "maps", ec) || fs::exists(exeDir / "robots", ec)) {
            return exeDir;
        }
        return exeDir;
    }
#endif
    return cwd.empty() ? fs::path(".") : cwd;
}

std::string ConfigLoader::resolveDataPath(const std::string& relativeOrAbsPath) {
    if (relativeOrAbsPath.empty()) return relativeOrAbsPath;

    std::error_code ec;
    fs::path p = utf8ToPath(relativeOrAbsPath);
    if (p.is_absolute() || fs::exists(p, ec)) {
        return p.u8string();
    }

    fs::path fromBase = getBaseDir() / p;
    return fromBase.u8string();
}

std::string ConfigLoader::getConfigPath(const std::string& fileName, bool showLog) {
    std::string resolved = resolveDataPath(fileName);
    std::error_code ec;
    fs::path absPath = fs::absolute(utf8ToPath(resolved), ec);
    std::string path = ec ? resolved : absPath.u8string();
    if (showLog) {
        std::cout << "[ConfigLoader] Absolute path to config: " << path << std::endl;
    }
    return path;
}

std::string ConfigLoader::sanitizeStemName(const std::string& rawName) {
    std::string s = rawName;
    // Прибираємо пробіли на краях
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();

    // Відрізаємо .json, якщо його ввели вручну
    if (s.size() > 5) {
        std::string tail = s.substr(s.size() - 5);
        std::transform(tail.begin(), tail.end(), tail.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (tail == ".json") {
            s.resize(s.size() - 5);
        }
    }

    std::string clean;
    for (char c : s) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            continue;
        }
        clean.push_back(c);
    }
    return clean;
}

std::vector<std::string> ConfigLoader::listAvailableMaps() {
    std::vector<std::string> maps;
    std::error_code ec;
    fs::path base = getBaseDir();

    if (fs::exists(base / "config.json", ec)) {
        maps.push_back("config.json");
    }

    fs::path mapsDir = base / "maps";
    if (fs::exists(mapsDir, ec) && fs::is_directory(mapsDir, ec)) {
        std::vector<std::string> subMaps;
        for (const auto& entry : fs::directory_iterator(mapsDir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".json") {
                subMaps.push_back("maps/" + entry.path().filename().string());
            }
        }
        std::sort(subMaps.begin(), subMaps.end(), naturalTextLess); // map2 перед map10
        maps.insert(maps.end(), subMaps.begin(), subMaps.end());
    }
    return maps;
}

std::vector<std::string> ConfigLoader::listAvailableProfiles() {
    std::vector<std::string> profiles;
    std::error_code ec;
    fs::path robotsDir = getBaseDir() / "robots";

    if (fs::exists(robotsDir, ec) && fs::is_directory(robotsDir, ec)) {
        for (const auto& entry : fs::directory_iterator(robotsDir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".json") {
                profiles.push_back(entry.path().stem().string());
            }
        }
    }

    std::sort(profiles.begin(), profiles.end(), [](const std::string& a, const std::string& b) {
        if (a == "default") return true;
        if (b == "default") return false;
        return naturalTextLess(a, b);
    });
    return profiles;
}

void ConfigLoader::pushRecentMap(std::vector<std::string>& recent, const std::string& mapPath, size_t maxCount) {
    if (mapPath.empty() || maxCount == 0) return;

    std::string norm = utf8ToPath(mapPath).generic_u8string();
    auto eqPath = [&](const std::string& item) {
        std::string itemNorm = utf8ToPath(item).generic_u8string();
#ifdef _WIN32
        if (itemNorm.size() != norm.size()) return false;
        for (size_t i = 0; i < norm.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(itemNorm[i])) != std::tolower(static_cast<unsigned char>(norm[i]))) {
                return false;
            }
        }
        return true;
#else
        return itemNorm == norm;
#endif
    };

    recent.erase(std::remove_if(recent.begin(), recent.end(), eqPath), recent.end());
    recent.insert(recent.begin(), norm);
    if (recent.size() > maxCount) {
        recent.resize(maxCount);
    }
}

std::string ConfigLoader::drawModeToString(DrawMode mode) {
    if (mode == DrawMode::Fill) return "Fill";
    if (mode == DrawMode::FillAndOutline) return "FillAndOutline";
    return "Outline";
}

DrawMode ConfigLoader::stringToDrawMode(const std::string& str) {
    if (str == "Fill") return DrawMode::Fill;
    if (str == "FillAndOutline") return DrawMode::FillAndOutline;
    return DrawMode::Outline;
}

glm::vec4 ConfigLoader::parseColor(const json& colorData) {
    glm::vec4 color(1.0f);

    if (colorData.is_array() && colorData.size() >= 3) {
        color.r = colorData[0].get<float>();
        color.g = colorData[1].get<float>();
        color.b = colorData[2].get<float>();
        color.a = (colorData.size() >= 4) ? colorData[3].get<float>() : 1.0f;
    } else if (colorData.is_string()) {
        std::string hexStr = colorData.get<std::string>();
        if (!hexStr.empty() && hexStr[0] == '#') {
            hexStr = hexStr.substr(1);
            if (hexStr.length() == 6 || hexStr.length() == 8) {
                try {
                    unsigned int r = std::stoul(hexStr.substr(0, 2), nullptr, 16);
                    unsigned int g = std::stoul(hexStr.substr(2, 2), nullptr, 16);
                    unsigned int b = std::stoul(hexStr.substr(4, 2), nullptr, 16);
                    unsigned int a = (hexStr.length() == 8) ? std::stoul(hexStr.substr(6, 2), nullptr, 16) : 255;
                    color = glm::vec4(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
                } catch (...) {
                    std::cerr << "[ConfigLoader] Invalid HEX color format: #" << hexStr << std::endl;
                }
            }
        }
    }
    return color;
}

json ConfigLoader::serializeStyle(const RenderStyle& style) {
    json s;
    s["draw_mode"] = drawModeToString(style.mode);
    s["fill_color"] = { style.fillColor.r, style.fillColor.g, style.fillColor.b, style.fillColor.a };
    s["outline_color"] = { style.outlineColor.r, style.outlineColor.g, style.outlineColor.b, style.outlineColor.a };
    s["line_width"] = style.lineWidth;
    return s;
}

void ConfigLoader::parseStyleInto(const json& styleData, RenderStyle& style) {
    if (!styleData.is_object()) return;
    if (styleData.contains("draw_mode") && styleData["draw_mode"].is_string()) {
        style.mode = stringToDrawMode(styleData["draw_mode"].get<std::string>());
    }
    if (styleData.contains("line_width") && styleData["line_width"].is_number()) {
        style.lineWidth = styleData["line_width"].get<float>();
    }
    if (styleData.contains("fill_color")) {
        style.fillColor = parseColor(styleData["fill_color"]);
    }
    if (styleData.contains("outline_color")) {
        style.outlineColor = parseColor(styleData["outline_color"]);
    }
}

void ConfigLoader::loadWindowSize(const std::string& fileName, int& width, int& height) {
    width = 1280;
    height = 800;

    std::ifstream file(resolveDataPath(fileName));
    if (!file.is_open()) return;

    try {
        json data = json::parse(file);
        if (data.is_object() && data.contains("window") && data["window"].is_object()) {
            width = data["window"].value("width", width);
            height = data["window"].value("height", height);
        }
    } catch (...) {}
}

void ConfigLoader::loadWindowSettings(const std::string& settingsFile, const std::string& fallbackMapFile, int& width, int& height, bool& maximized) {
    width = 1280;
    height = 800;
    maximized = false;

    {
        std::ifstream file(resolveDataPath(settingsFile));
        if (file.is_open()) {
            try {
                json data = json::parse(file);
                if (data.is_object() && data.contains("window") && data["window"].is_object()) {
                    width = data["window"].value("width", width);
                    height = data["window"].value("height", height);
                    maximized = data["window"].value("maximized", false);
                    return;
                }
            } catch (...) {}
        }
    }

    loadWindowSize(fallbackMapFile, width, height);
}

std::unique_ptr<Scene> ConfigLoader::tryLoadMap(const std::string& fileName, std::string& outError, RobotProfile* outLegacyProfile, bool* outHasLegacyRobot) {
    outError.clear();
    if (outHasLegacyRobot) *outHasLegacyRobot = false;

    std::string resolved = resolveDataPath(fileName);
    std::ifstream file(utf8ToPath(resolved));
    if (!file.is_open()) {
        outError = "Cannot open file: " + fileName;
        return nullptr;
    }

    try {
        json data = json::parse(file);
        if (!data.is_object()) {
            outError = "Root JSON value must be an object";
            return nullptr;
        }

        if (!data.contains("arena") || !data["arena"].is_object()) {
            outError = "Missing 'arena' object in map file";
            return nullptr;
        }

        const auto& aData = data["arena"];
        if (!aData.contains("position") || !aData["position"].is_array() || aData["position"].size() < 2 ||
            !aData.contains("width") || !aData["width"].is_number() ||
            !aData.contains("height") || !aData["height"].is_number()) {
            outError = "Invalid 'arena' geometry fields";
            return nullptr;
        }

        glm::vec2 arenaPos(aData["position"][0].get<float>(), aData["position"][1].get<float>());
        float arenaW = aData["width"].get<float>();
        float arenaH = aData["height"].get<float>();
        if (arenaW <= 0.0f || arenaH <= 0.0f) {
            outError = "Arena width and height must be positive";
            return nullptr;
        }

        auto env = std::make_unique<Environment>(arenaPos, arenaW, arenaH);
        if (aData.contains("style")) {
            parseStyleInto(aData["style"], env->style);
        }

        // старт робота: блок "robot_start" або старий "robot"
        glm::vec2 startPos = arenaPos + glm::vec2(arenaW * 0.5f, arenaH * 0.5f);
        float startAngle = 0.0f;
        RobotProfile legacyProf;
        bool hasLegacyRobot = false;

        if (data.contains("robot_start") && data["robot_start"].is_object()) {
            const auto& rs = data["robot_start"];
            if (rs.contains("position") && rs["position"].is_array() && rs["position"].size() >= 2) {
                startPos = glm::vec2(rs["position"][0].get<float>(), rs["position"][1].get<float>());
            }
            startAngle = rs.value("angle", 0.0f);
        } else if (data.contains("robot") && data["robot"].is_object()) {
            const auto& rData = data["robot"];
            if (rData.contains("position") && rData["position"].is_array() && rData["position"].size() >= 2) {
                startPos = glm::vec2(rData["position"][0].get<float>(), rData["position"][1].get<float>());
            }
            startAngle = rData.value("angle", 0.0f);

            // старий config.json: параметри робота лежать у карті
            if (rData.contains("radius") || rData.contains("velocity") || rData.contains("physics") || rData.contains("style")) {
                hasLegacyRobot = true;
                legacyProf.radius = rData.value("radius", legacyProf.radius);
                legacyProf.maxSpeed = rData.value("velocity", legacyProf.maxSpeed);
                if (rData.contains("physics") && rData["physics"].is_object()) {
                    const auto& pData = rData["physics"];
                    legacyProf.motion.linearAccel = pData.value("linear_accel", legacyProf.motion.linearAccel);
                    legacyProf.motion.brakeDecel = pData.value("brake_decel", legacyProf.motion.brakeDecel);
                    legacyProf.motion.maxAngularSpeed = pData.value("max_angular_speed", legacyProf.motion.maxAngularSpeed);
                    legacyProf.motion.angularAccel = pData.value("angular_accel", legacyProf.motion.angularAccel);
                    legacyProf.motion.reverseSpeedFactor = pData.value("reverse_speed_factor", legacyProf.motion.reverseSpeedFactor);
                }
                if (rData.contains("style")) {
                    parseStyleInto(rData["style"], legacyProf.bodyStyle);
                }
            }
        }

        auto robot = std::make_unique<Robot>(startPos, legacyProf.radius, legacyProf.maxSpeed);
        robot->setAngle(startAngle);
        robot->startAngle = startAngle;
        if (hasLegacyRobot) {
            robot->motionParams = legacyProf.motion;
            robot->style = legacyProf.bodyStyle;
        }

        // Завантаження перешкод
        if (data.contains("obstacles")) {
            if (!data["obstacles"].is_array()) {
                outError = "'obstacles' field must be an array";
                return nullptr;
            }
            for (const auto& obsData : data["obstacles"]) {
                std::string obstacleError;
                std::unique_ptr<Obstacle> obstacle = obstacleFromJson(obsData, obstacleError);
                if (!obstacleError.empty()) {
                    outError = obstacleError;
                    return nullptr;
                }
                if (obstacle) {
                    env->addObstacle(std::move(obstacle));
                }
            }
        }

        if (outLegacyProfile && hasLegacyRobot) {
            *outLegacyProfile = legacyProf;
        }
        if (outHasLegacyRobot) {
            *outHasLegacyRobot = hasLegacyRobot;
        }

        auto scene = std::make_unique<Scene>(std::move(robot), std::move(env));
        LidarProcessor::updateLidar(*scene->getRobot(), *scene->getEnvironmentPointer());
        return scene;
    } catch (const std::exception& e) {
        outError = e.what();
        return nullptr;
    }
}

std::unique_ptr<Scene> ConfigLoader::loadScene(const std::string& fileName, int /*winWidth*/, int /*winHeight*/) {
    std::string err;
    bool hasLegacyRobot = false;
    auto scene = tryLoadMap(fileName, err, nullptr, &hasLegacyRobot);
    if (!scene) {
        std::cerr << "[ConfigLoader] Failed to load map '" << fileName << "': " << err << std::endl;
        return nullptr;
    }

    // карта без секції robot: беремо профіль robots/default.json
    if (!hasLegacyRobot) {
        RobotProfile defProf;
        std::string profErr;
        if (loadRobotProfile("robots/default.json", defProf, profErr)) {
            applyRobotProfile(*scene, defProf);
        }
    }
    return scene;
}

// невідомий тип: nullptr без помилки, запис пропускається
std::unique_ptr<Obstacle> ConfigLoader::obstacleFromJson(const json& obsData, std::string& outError) {
    if (!obsData.is_object() || !obsData.contains("type") || !obsData["type"].is_string() ||
        !obsData.contains("position") || !obsData["position"].is_array() || obsData["position"].size() < 2) {
        outError = "Invalid obstacle entry in map file";
        return nullptr;
    }

    std::string type = obsData["type"].get<std::string>();
    glm::vec2 pos(obsData["position"][0].get<float>(), obsData["position"][1].get<float>());
    std::unique_ptr<Obstacle> obstacle;

    if (type == "circle") {
        if (!obsData.contains("radius") || !obsData["radius"].is_number()) {
            outError = "Circle obstacle missing numeric 'radius'";
            return nullptr;
        }
        obstacle = std::make_unique<CircleObstacle>(pos, obsData["radius"].get<float>());
    } else if (type == "rect") {
        if (!obsData.contains("width") || !obsData["width"].is_number() ||
            !obsData.contains("height") || !obsData["height"].is_number()) {
            outError = "Rect obstacle missing numeric 'width'/'height'";
            return nullptr;
        }
        obstacle = std::make_unique<RectObstacle>(pos, obsData["width"].get<float>(), obsData["height"].get<float>());
    }

    // без "style" лишається стиль за замовчуванням
    if (obstacle && obsData.contains("style")) {
        parseStyleInto(obsData["style"], obstacle->style);
    }
    return obstacle;
}

// Карта як JSON: арена, старт робота, перешкоди
json ConfigLoader::mapToJson(Scene* scene) {
    json data;
    if (!scene || !scene->getRobot() || !scene->getEnvironmentPointer()) return data;

    // 1. Геометрія та стиль арени
    Environment* env = scene->getEnvironmentPointer();
    data["arena"]["position"] = { env->entityPos.x, env->entityPos.y };
    data["arena"]["width"] = env->width;
    data["arena"]["height"] = env->height;
    data["arena"]["style"] = serializeStyle(env->style);

    // 2. Лише стартова поза робота
    Robot* robot = scene->getRobot();
    data["robot_start"]["position"] = { robot->startPos.x, robot->startPos.y };
    data["robot_start"]["angle"] = robot->startAngle;

    // 3. Масив перешкод
    data["obstacles"] = json::array();
    for (const auto& obs : env->getObstacles()) {
        json obsData;
        obsData["position"] = { obs->entityPos.x, obs->entityPos.y };
        obsData["style"] = serializeStyle(obs->style);
        obs->serialize(obsData);
        data["obstacles"].push_back(obsData);
    }
    return data;
}

// Спершу все читається, і лише потім змінюється сцена
// Старі перешкоди знищуються: вказівники на них недійсні
bool ConfigLoader::applyMapJson(const json& data, Scene& scene, std::string* outError) {
    Environment* env = scene.getEnvironmentPointer();
    Robot* robot = scene.getRobot();
    if (!env || !robot) {
        if (outError) *outError = "Invalid scene pointer";
        return false;
    }
    try {
        const json& arena = data.at("arena");
        const glm::vec2 arenaPos(arena.at("position").at(0).get<float>(), arena.at("position").at(1).get<float>());
        const float arenaW = arena.at("width").get<float>();
        const float arenaH = arena.at("height").get<float>();
        const json& start = data.at("robot_start");
        const glm::vec2 startPos(start.at("position").at(0).get<float>(), start.at("position").at(1).get<float>());
        const float startAngle = start.at("angle").get<float>();
        if (arenaW <= 0.0f || arenaH <= 0.0f) {
            if (outError) *outError = "Arena size must be positive";
            return false;
        }

        std::vector<std::unique_ptr<Obstacle>> fresh;
        if (data.contains("obstacles")) {
            for (const auto& obsData : data.at("obstacles")) {
                std::string obstacleError;
                std::unique_ptr<Obstacle> obstacle = obstacleFromJson(obsData, obstacleError);
                if (!obstacleError.empty()) {
                    if (outError) *outError = obstacleError;
                    return false;
                }
                if (obstacle) fresh.push_back(std::move(obstacle));
            }
        }

        // помилок немає, змінюємо сцену
        env->entityPos = arenaPos;
        env->width = arenaW;
        env->height = arenaH;
        if (arena.contains("style")) parseStyleInto(arena["style"], env->style);
        robot->startPos = startPos;
        robot->startAngle = startAngle;
        env->clearObstacles();
        for (auto& obstacle : fresh) env->addObstacle(std::move(obstacle));
        scene.requestGridClear = true; // сітка прохідності будується заново
        return true;
    } catch (const std::exception& e) {
        if (outError) *outError = std::string("Invalid map data: ") + e.what();
        return false;
    }
}

bool ConfigLoader::saveScene(const std::string& fileName, Scene* scene, std::string* outError) {
    if (!scene || !scene->getRobot() || !scene->getEnvironmentPointer()) {
        if (outError) *outError = "Invalid scene pointer";
        return false;
    }

    const json data = mapToJson(scene);

    std::string resolved = resolveDataPath(fileName);
    std::error_code ec;
    fs::path p = utf8ToPath(resolved);
    if (p.has_parent_path()) {
        fs::create_directories(p.parent_path(), ec);
    }

    std::ofstream file(p);
    if (!file.is_open()) {
        if (outError) *outError = "Failed to open file for writing: " + fileName;
        std::cerr << "[ConfigLoader] Failed to open file for saving: " << resolved << std::endl;
        return false;
    }

    file << data.dump(2) << "\n";
    return static_cast<bool>(file);
}

RobotProfile ConfigLoader::extractRobotProfile(const Scene& scene, const std::string& name) {
    RobotProfile p;
    p.name = name;

    // Scene не має const getRobot()
    Scene& mutableScene = const_cast<Scene&>(scene);
    const Robot* robot = mutableScene.getRobot();
    if (robot) {
        p.radius = robot->getRadius();
        p.bodyStyle = robot->style;
        p.headingColor = robot->headingMarkColor;
        p.maxSpeed = robot->getVelocity();
        p.motion = robot->motionParams;

        const Lidar& lidar = robot->getLidar();
        p.lidarRayCount = lidar.getRayCount();
        p.lidarMaxDistance = lidar.getMaxDistance();
        p.lidarFov = lidar.getFov();
    }

    p.costmapSource = scene.selectedCostmapSource;
    p.algorithm = scene.selectedAlgorithm;
    p.cellSize = scene.pathfindingCellSize;
    p.safetyMargin = scene.safetyMargin;
    p.autopilot = scene.follower.params;
    return p;
}

void ConfigLoader::applyRobotProfile(Scene& scene, const RobotProfile& profile) {
    Robot* robot = scene.getRobot();
    if (robot) {
        robot->setRadius(profile.radius);
        robot->startRadius = robot->getRadius();
        robot->style = profile.bodyStyle;
        robot->headingMarkColor = profile.headingColor;

        robot->setVelocity(profile.maxSpeed);
        robot->startVelocity = robot->getVelocity();
        robot->motionParams = profile.motion;

        Lidar& lidar = robot->getLidar();
        lidar.setRayCount(profile.lidarRayCount);
        lidar.setMaxDistance(profile.lidarMaxDistance);
        lidar.setFov(profile.lidarFov);

        if (scene.getEnvironmentPointer()) {
            LidarProcessor::updateLidar(*robot, *scene.getEnvironmentPointer());
        }
    }

    scene.selectedCostmapSource = profile.costmapSource;
    scene.useLidarForPathfinding = (profile.costmapSource == 1);
    scene.selectedAlgorithm = profile.algorithm;
    scene.pathfindingCellSize = profile.cellSize;
    scene.safetyMargin = profile.safetyMargin;
    scene.follower.params = profile.autopilot;
    scene.requestGridClear = true;
    scene.requestPathUpdate();
}

// чого в JSON немає, лишається як було в prof
void ConfigLoader::robotProfileFromJson(const json& data, RobotProfile& prof) {
    if (data.contains("body") && data["body"].is_object()) {
        const auto& b = data["body"];
        prof.radius = b.value("radius", prof.radius);
        if (b.contains("style")) {
            parseStyleInto(b["style"], prof.bodyStyle);
        }
        // необов'язкове: у старих профілях немає -> мітка біла
        if (b.contains("heading_color")) {
            prof.headingColor = parseColor(b["heading_color"]);
        }
    }

    if (data.contains("motion") && data["motion"].is_object()) {
        const auto& m = data["motion"];
        prof.maxSpeed = m.value("max_speed", m.value("velocity", prof.maxSpeed));
        prof.motion.linearAccel = m.value("linear_accel", prof.motion.linearAccel);
        prof.motion.brakeDecel = m.value("brake_decel", prof.motion.brakeDecel);
        prof.motion.maxAngularSpeed = m.value("max_angular_speed", prof.motion.maxAngularSpeed);
        prof.motion.angularAccel = m.value("angular_accel", prof.motion.angularAccel);
        prof.motion.reverseSpeedFactor = m.value("reverse_speed_factor", prof.motion.reverseSpeedFactor);
    }

    if (data.contains("lidar") && data["lidar"].is_object()) {
        const auto& l = data["lidar"];
        prof.lidarRayCount = l.value("ray_count", prof.lidarRayCount);
        prof.lidarMaxDistance = l.value("max_distance", prof.lidarMaxDistance);
        prof.lidarFov = l.value("fov", prof.lidarFov);
    }

    if (data.contains("navigation") && data["navigation"].is_object()) {
        const auto& n = data["navigation"];
        prof.costmapSource = n.value("costmap_source", prof.costmapSource);
        prof.algorithm = n.value("algorithm", prof.algorithm);
        prof.cellSize = n.value("cell_size", prof.cellSize);
        // старі профілі без цього ключа: типове значення 4 px
        prof.safetyMargin = std::clamp(n.value("safety_margin", prof.safetyMargin), 0.0f, 30.0f);
        // параметри автопілота, теж необов'язкові
        AutopilotParams& ap = prof.autopilot;
        ap.lookAheadDistance = std::clamp(n.value("look_ahead", ap.lookAheadDistance),
                                          AUTOPILOT_LOOKAHEAD_MIN, AUTOPILOT_LOOKAHEAD_MAX);
        ap.cruiseSpeed = std::clamp(n.value("cruise_speed", ap.cruiseSpeed),
                                    AUTOPILOT_CRUISE_MIN, AUTOPILOT_CRUISE_MAX);
        ap.arrivalTolerance = std::clamp(n.value("arrival_tolerance", ap.arrivalTolerance),
                                         AUTOPILOT_TOLERANCE_MIN, AUTOPILOT_TOLERANCE_MAX);
        // у старих профілях їх немає -> 80 і 55 px/s
        ap.kinkSpeed = std::clamp(n.value("kink_speed", ap.kinkSpeed), AUTOPILOT_KINK_SPEED_MIN, AUTOPILOT_KINK_SPEED_MAX);
        ap.cornerSpeed = std::clamp(n.value("corner_speed", ap.cornerSpeed), AUTOPILOT_CORNER_SPEED_MIN, AUTOPILOT_CORNER_SPEED_MAX);
        ap.antiOscillation = n.value("anti_oscillation", ap.antiOscillation);
    }
}

bool ConfigLoader::loadRobotProfile(const std::string& fileName, RobotProfile& outProfile, std::string& outError) {
    outError.clear();
    std::string resolved = resolveDataPath(fileName);
    std::ifstream file(utf8ToPath(resolved));
    if (!file.is_open()) {
        outError = "Cannot open robot profile: " + fileName;
        return false;
    }

    try {
        json data = json::parse(file);
        if (!data.is_object()) {
            outError = "Robot profile root must be a JSON object";
            return false;
        }

        RobotProfile prof;
        prof.name = fs::path(fileName).stem().string();
        if (prof.name.empty()) prof.name = "default";

        robotProfileFromJson(data, prof);

        outProfile = std::move(prof);
        return true;
    } catch (const std::exception& e) {
        outError = e.what();
        return false;
    }
}

// ті самі ключі у файлі профілю і в знімку експерименту
json ConfigLoader::robotProfileToJson(const RobotProfile& profile) {
    json data;
    data["body"]["radius"] = profile.radius;
    data["body"]["style"] = serializeStyle(profile.bodyStyle);
    data["body"]["heading_color"] = { profile.headingColor.r, profile.headingColor.g, profile.headingColor.b, profile.headingColor.a };

    data["motion"]["max_speed"] = profile.maxSpeed;
    data["motion"]["linear_accel"] = profile.motion.linearAccel;
    data["motion"]["brake_decel"] = profile.motion.brakeDecel;
    data["motion"]["max_angular_speed"] = profile.motion.maxAngularSpeed;
    data["motion"]["angular_accel"] = profile.motion.angularAccel;
    data["motion"]["reverse_speed_factor"] = profile.motion.reverseSpeedFactor;

    data["lidar"]["ray_count"] = profile.lidarRayCount;
    data["lidar"]["max_distance"] = profile.lidarMaxDistance;
    data["lidar"]["fov"] = profile.lidarFov;

    data["navigation"]["costmap_source"] = profile.costmapSource;
    data["navigation"]["algorithm"] = profile.algorithm;
    data["navigation"]["cell_size"] = profile.cellSize;
    data["navigation"]["safety_margin"] = profile.safetyMargin;
    data["navigation"]["look_ahead"] = profile.autopilot.lookAheadDistance;
    data["navigation"]["cruise_speed"] = profile.autopilot.cruiseSpeed;
    data["navigation"]["arrival_tolerance"] = profile.autopilot.arrivalTolerance;
    data["navigation"]["kink_speed"] = profile.autopilot.kinkSpeed;
    data["navigation"]["corner_speed"] = profile.autopilot.cornerSpeed;
    data["navigation"]["anti_oscillation"] = profile.autopilot.antiOscillation;
    return data;
}

bool ConfigLoader::saveRobotProfile(const std::string& fileName, const RobotProfile& profile, std::string* outError) {
    json data = robotProfileToJson(profile);

    std::string resolved = resolveDataPath(fileName);
    std::error_code ec;
    fs::path p = utf8ToPath(resolved);
    if (p.has_parent_path()) {
        fs::create_directories(p.parent_path(), ec);
    }

    std::ofstream file(p);
    if (!file.is_open()) {
        if (outError) *outError = "Failed to open profile file for writing: " + fileName;
        return false;
    }

    file << data.dump(2) << "\n";
    return static_cast<bool>(file);
}

bool ConfigLoader::profilesApproximatelyEqual(const RobotProfile& a, const RobotProfile& b) {
    auto nearF = [](float x, float y, float eps = 1e-3f) { return std::abs(x - y) <= eps; };
    auto nearVec4 = [&](const glm::vec4& u, const glm::vec4& v) {
        return nearF(u.r, v.r, 1e-2f) && nearF(u.g, v.g, 1e-2f) && nearF(u.b, v.b, 1e-2f) && nearF(u.a, v.a, 1e-2f);
    };

    return nearF(a.radius, b.radius)
        && a.bodyStyle.mode == b.bodyStyle.mode
        && nearF(a.bodyStyle.lineWidth, b.bodyStyle.lineWidth)
        && nearVec4(a.bodyStyle.fillColor, b.bodyStyle.fillColor)
        && nearVec4(a.bodyStyle.outlineColor, b.bodyStyle.outlineColor)
        && nearVec4(a.headingColor, b.headingColor)
        && nearF(a.maxSpeed, b.maxSpeed)
        && nearF(a.motion.linearAccel, b.motion.linearAccel)
        && nearF(a.motion.brakeDecel, b.motion.brakeDecel)
        && nearF(a.motion.maxAngularSpeed, b.motion.maxAngularSpeed)
        && nearF(a.motion.angularAccel, b.motion.angularAccel)
        && nearF(a.motion.reverseSpeedFactor, b.motion.reverseSpeedFactor)
        && a.lidarRayCount == b.lidarRayCount
        && nearF(a.lidarMaxDistance, b.lidarMaxDistance)
        && nearF(a.lidarFov, b.lidarFov, 1e-2f)
        && a.costmapSource == b.costmapSource
        && a.algorithm == b.algorithm
        && nearF(a.cellSize, b.cellSize)
        && nearF(a.safetyMargin, b.safetyMargin)
        && nearF(a.autopilot.lookAheadDistance, b.autopilot.lookAheadDistance)
        && nearF(a.autopilot.cruiseSpeed, b.autopilot.cruiseSpeed)
        && nearF(a.autopilot.arrivalTolerance, b.autopilot.arrivalTolerance)
        && nearF(a.autopilot.kinkSpeed, b.autopilot.kinkSpeed)
        && nearF(a.autopilot.cornerSpeed, b.autopilot.cornerSpeed)
        && a.autopilot.antiOscillation == b.autopilot.antiOscillation;
}

bool ConfigLoader::isLegacySettingsFile(const std::string& fileName) {
    std::ifstream file(resolveDataPath(fileName));
    if (!file.is_open()) return false;

    try {
        json data = json::parse(file);
        if (!data.is_object()) return false;
        if (data.contains("last_profile")) return false;
        return data.contains("physics") || data.contains("lidar") || data.contains("simulation");
    } catch (...) {
        return false;
    }
}

void ConfigLoader::loadLegacyRobotOverrides(const std::string& settingsFile, RobotProfile& inOutProfile) {
    std::ifstream file(resolveDataPath(settingsFile));
    if (!file.is_open()) return;

    try {
        json data = json::parse(file);
        if (!data.is_object()) return;

        if (data.contains("physics") && data["physics"].is_object()) {
            const auto& p = data["physics"];
            inOutProfile.motion.linearAccel = p.value("linear_accel", inOutProfile.motion.linearAccel);
            inOutProfile.motion.brakeDecel = p.value("brake_decel", inOutProfile.motion.brakeDecel);
            inOutProfile.motion.maxAngularSpeed = p.value("max_angular_speed", inOutProfile.motion.maxAngularSpeed);
            inOutProfile.motion.angularAccel = p.value("angular_accel", inOutProfile.motion.angularAccel);
            inOutProfile.motion.reverseSpeedFactor = p.value("reverse_speed_factor", inOutProfile.motion.reverseSpeedFactor);
            if (p.contains("velocity")) inOutProfile.maxSpeed = p.value("velocity", inOutProfile.maxSpeed);
            if (p.contains("radius")) inOutProfile.radius = p.value("radius", inOutProfile.radius);
        }

        if (data.contains("lidar") && data["lidar"].is_object()) {
            const auto& l = data["lidar"];
            inOutProfile.lidarRayCount = l.value("ray_count", inOutProfile.lidarRayCount);
            inOutProfile.lidarMaxDistance = l.value("max_distance", inOutProfile.lidarMaxDistance);
            inOutProfile.lidarFov = l.value("fov", inOutProfile.lidarFov);
        }

        if (data.contains("simulation") && data["simulation"].is_object()) {
            const auto& s = data["simulation"];
            inOutProfile.cellSize = s.value("cell_size", inOutProfile.cellSize);
            inOutProfile.algorithm = s.value("selected_algorithm", inOutProfile.algorithm);
            inOutProfile.costmapSource = s.value("selected_costmap_source", inOutProfile.costmapSource);
        }
    } catch (...) {}
}

void ConfigLoader::saveAppSettings(const std::string& fileName, Scene* scene, bool includeLegacyRobotDefaults, const AppWindowSettings* winSettings) {
    if (!scene || !scene->getRobot()) return;

    std::string resolved = resolveDataPath(fileName);
    json data;

    if (!includeLegacyRobotDefaults && !winSettings) {
        std::ifstream existingFile(resolved);
        if (existingFile.is_open()) {
            try {
                json prev = json::parse(existingFile);
                if (prev.is_object()) {
                    if (prev.contains("window")) data["window"] = prev["window"];
                    if (prev.contains("camera")) data["camera"] = prev["camera"];
                    if (prev.contains("last_map")) data["last_map"] = prev["last_map"];
                    if (prev.contains("last_profile")) data["last_profile"] = prev["last_profile"];
                    if (prev.contains("recent_maps")) data["recent_maps"] = prev["recent_maps"];
                    if (prev.contains("ui")) data["ui"] = prev["ui"];
                }
            } catch (...) {}
        }
    }

    if (winSettings) {
        data["window"]["width"] = winSettings->width;
        data["window"]["height"] = winSettings->height;
        data["window"]["maximized"] = winSettings->maximized;
        data["camera"]["follow_robot"] = winSettings->followRobot;
        data["camera"]["lock_view_on_layout_change"] = winSettings->lockViewOnLayoutChange;
        data["camera"]["show_fps_overlay"] = winSettings->showFpsOverlay;
        data["last_map"] = winSettings->lastMap;
        data["last_profile"] = winSettings->lastProfile;
        data["recent_maps"] = winSettings->recentMaps;
        data["ui"]["snap_to_grid"] = winSettings->snapToGrid;
        data["ui"]["snap_step"] = winSettings->snapStep;
        data["ui"]["hide_hud_with_ui"] = winSettings->hideHudWithUi;
        data["ui"]["key_hints"] = keyHintModeKey(winSettings->keyHints);
        data["ui"]["palette_place"] = palettePlaceKey(winSettings->palettePlace);
        // розділи панелей: порядок, згорнуті, закріплені значення
        {
            json groupsJson = json::object();
            for (const auto& [groupId, group] : winSettings->sectionGroups.groups) {
                json pinsJson = json::object();
                for (const auto& [section, keys] : group.pins) pinsJson[section] = keys;
                groupsJson[groupId] = { { "order", group.order }, { "closed", group.closed }, { "pins", pinsJson } };
            }
            data["ui"]["section_groups"] = groupsJson;
        }
        // Вміст HUD: назви елементів у порядку показу
        json hudItemsJson = json::array();
        for (HudItem item : sanitizeHudItems(winSettings->hudItems)) {
            hudItemsJson.push_back(hudItemInfo(item).key);
        }
        data["ui"]["hud_items"] = hudItemsJson;
        const HudStyle hudStyle = sanitizeHudStyle(winSettings->hudStyle);
        data["ui"]["hud_pos"] = { hudStyle.posX, hudStyle.posY };   // частки 0..1, див. HudStyle
        data["ui"]["hud_scale"] = hudStyle.scale;
        data["ui"]["hud_opacity"] = hudStyle.opacity;
        data["ui"]["experiments_side_width"] = winSettings->experimentsSideWidth; // 0 = автоматична
        {
            // Telemetry: висота графіків (порядок лежить у ui.section_groups)
            const TelemetryLayout tl = sanitizeTelemetryLayout(winSettings->telemetryLayout);
            data["ui"]["telemetry"] = { { "plot_heights", { tl.plotHeight[0], tl.plotHeight[1] } } };
        }
        if (!winSettings->dockLayoutIni.empty()) {
            data["ui"]["dock_ini"] = winSettings->dockLayoutIni;
        }
        for (const auto& desc : COLLAPSIBLE_PANELS) {
            const SidePanelEntry& entry = winSettings->sideTabs.entry(desc.id);
            json& tabJson = data["ui"]["side_tabs"][desc.modeJsonKey][desc.panelJsonKey];
            tabJson["open"] = entry.open; // false = панель закрита хрестиком
            tabJson["collapsed"] = (entry.state != PanelDockState::Docked);
            tabJson["side"] = SideTabManager::sideToString(entry.side);
            tabJson["size"] = entry.comfortableSize;
            tabJson["row_height"] = entry.rowHeight; // висота панелі над/під картою до згортання в заголовок
            tabJson["dock_id"] = entry.storedDock.dockNodeId;
            tabJson["split_dir"] = entry.storedDock.splitDir;
            tabJson["split_ratio"] = entry.storedDock.splitRatio;
            tabJson.erase("split_outer"); // поле старої нижньої смуги
        }
        data["layers"]["show_hud"] = winSettings->showHud;
    }

    Robot* robot = scene->getRobot();
    Lidar& lidar = robot->getLidar();

    // Візуальні шари (App group -> layers)
    data["layers"]["show_grid"] = scene->showGrid;
    data["layers"]["show_blocked_cells"] = scene->showBlockedCells;
    data["layers"]["show_velocity_vector"] = scene->showVelocityVector;
    data["layers"]["show_collision_point"] = scene->showCollisionPoint;
    data["layers"]["show_lidar"] = lidar.visible;
    // шари та кольори сітки (необов'язкові поля)
    data["layers"]["show_obstacles"] = scene->showObstacles;
    data["layers"]["show_planned_path"] = scene->showPlannedPath;
    data["layers"]["show_target"] = scene->showTargetMarker;
    data["layers"]["show_look_ahead"] = scene->showLookAheadPoint;
    // Шар Waypoints
    data["layers"]["show_waypoints"] = scene->showWaypoints;
    data["layers"]["waypoint_numbers"] = scene->showWaypointNumbers;
    data["layers"]["waypoint_color"] = { scene->waypointColor.r, scene->waypointColor.g, scene->waypointColor.b, scene->waypointColor.a };
    data["layers"]["waypoint_order_color"] = { scene->waypointOrderColor.r, scene->waypointOrderColor.g,
                                               scene->waypointOrderColor.b, scene->waypointOrderColor.a };
    // Група Debug вкладки Layers
    {
        const AutopilotDebugLayers& dbg = scene->debugLayers;
        data["layers"]["debug"] = {
            { "enabled", dbg.enabled },
            { "look_ahead_line", dbg.lookAheadLine },
            { "heading_error", dbg.headingError },
            { "pursuit_arc", dbg.pursuitArc },
            { "path_projection", dbg.pathProjection },
            { "corner_marks", dbg.cornerMarks },
            { "speed_limit", dbg.speedLimit },
            { "arrival_circle", dbg.arrivalCircle }
        };
        // у файл ідуть лише ті поля, які шар використовує
        json styleJson = json::object();
        for (int i = 0; i < DEBUG_LAYER_COUNT; ++i) {
            const DebugLayerId id = static_cast<DebugLayerId>(i);
            const DebugLayerStyle& st = dbg.style.of(id);
            const unsigned fields = debugLayerFields(id);
            json one;
            one["color"] = { st.color.r, st.color.g, st.color.b, st.color.a };
            if (fields & DSF_COLOR2) one["color2"] = { st.color2.r, st.color2.g, st.color2.b, st.color2.a };
            if (fields & DSF_WIDTH) one["line_width"] = st.lineWidth;
            if (fields & DSF_PATTERN) one["line_style"] = linePatternName(st.pattern);
            if (fields & DSF_POINT) one["point_radius"] = st.pointRadius;
            if (fields & DSF_LABEL) one["show_label"] = st.showLabel;
            styleJson[debugLayerKey(id)] = one;
        }
        data["layers"]["debug"]["style"] = styleJson;
        data["layers"]["debug"]["label_scale"] = dbg.style.labelScale;
    }
    data["layers"]["grid_color"] = { scene->gridLineColor.r, scene->gridLineColor.g, scene->gridLineColor.b, scene->gridLineColor.a };
    data["layers"]["blocked_color"] = { scene->blockedCellColor.r, scene->blockedCellColor.g, scene->blockedCellColor.b, scene->blockedCellColor.a };
    data["layers"]["lidar_color"] = { lidar.rayColor.r, lidar.rayColor.g, lidar.rayColor.b, lidar.rayColor.a };

    data["layers"]["path"]["color"] = {
        scene->pathEntity->style.outlineColor.r,
        scene->pathEntity->style.outlineColor.g,
        scene->pathEntity->style.outlineColor.b,
        scene->pathEntity->style.outlineColor.a
    };
    data["layers"]["path"]["line_width"] = scene->pathEntity->style.lineWidth;
    data["layers"]["path"]["render_type"] = scene->pathEntity->renderType;

    // Шар Driven trail
    data["layers"]["show_trail"] = scene->showTrail;
    data["layers"]["trail"]["color"] = {
        scene->trailEntity->style.outlineColor.r,
        scene->trailEntity->style.outlineColor.g,
        scene->trailEntity->style.outlineColor.b,
        scene->trailEntity->style.outlineColor.a
    };
    data["layers"]["trail"]["line_width"] = scene->trailEntity->style.lineWidth;
    data["layers"]["trail"]["clear_on_new_run"] = scene->trailClearOnNewRun;

    // Шар Spawn point
    data["layers"]["show_spawn"] = scene->showSpawn;
    data["layers"]["spawn"]["color"] = { scene->spawnColor.r, scene->spawnColor.g, scene->spawnColor.b, scene->spawnColor.a };
    data["layers"]["spawn"]["style"] = scene->spawnStyle;

    // Шар Compared paths
    data["layers"]["show_compared_paths"] = scene->showComparedPaths;
    data["layers"]["compared_paths"]["line_width"] = scene->comparedPathWidth;

    data["layers"]["target_view"]["color"] = {
        scene->targetPoint->style.outlineColor.r,
        scene->targetPoint->style.outlineColor.g,
        scene->targetPoint->style.outlineColor.b,
        scene->targetPoint->style.outlineColor.a
    };
    data["layers"]["target_view"]["line_width"] = scene->targetPoint->style.lineWidth;

    data["simulation"]["autonomous_mode"] = scene->autonomousMode;

    // лише для settings_default.json (Save Current as Default)
    if (includeLegacyRobotDefaults) {
        data["physics"]["linear_accel"] = robot->motionParams.linearAccel;
        data["physics"]["brake_decel"] = robot->motionParams.brakeDecel;
        data["physics"]["max_angular_speed"] = robot->motionParams.maxAngularSpeed;
        data["physics"]["angular_accel"] = robot->motionParams.angularAccel;
        data["physics"]["velocity"] = robot->getVelocity();
        data["physics"]["radius"] = robot->getRadius();
    }

    std::ofstream file(resolved);
    if (file.is_open()) {
        file << data.dump(2) << "\n";
    }
}

void ConfigLoader::loadAppSettings(const std::string& fileName, Scene* scene, bool applyLegacyRobotDefaults, AppWindowSettings* winSettings) {
    if (!scene || !scene->getRobot()) return;

    std::ifstream file(resolveDataPath(fileName));
    if (!file.is_open()) return;

    try {
        json data = json::parse(file);
        if (!data.is_object()) return;
        Robot* robot = scene->getRobot();
        Lidar& lidar = robot->getLidar();

        if (winSettings) {
            if (data.contains("window") && data["window"].is_object()) {
                winSettings->width = data["window"].value("width", winSettings->width);
                winSettings->height = data["window"].value("height", winSettings->height);
                winSettings->maximized = data["window"].value("maximized", winSettings->maximized);
            }
            if (data.contains("camera") && data["camera"].is_object()) {
                winSettings->followRobot = data["camera"].value("follow_robot", winSettings->followRobot);
                winSettings->lockViewOnLayoutChange = data["camera"].value("lock_view_on_layout_change", winSettings->lockViewOnLayoutChange);
                winSettings->showFpsOverlay = data["camera"].value("show_fps_overlay", winSettings->showFpsOverlay);
            }
            winSettings->lastMap = data.value("last_map", winSettings->lastMap);
            winSettings->lastProfile = data.value("last_profile", winSettings->lastProfile);
            if (data.contains("recent_maps") && data["recent_maps"].is_array()) {
                winSettings->recentMaps.clear();
                for (const auto& item : data["recent_maps"]) {
                    if (item.is_string()) {
                        pushRecentMap(winSettings->recentMaps, item.get<std::string>());
                    }
                }
                // pushRecentMap вставляє на початок, тому читаємо у порядку файлу
                std::vector<std::string> ordered;
                for (const auto& item : data["recent_maps"]) {
                    if (item.is_string() && !item.get<std::string>().empty() && ordered.size() < 5) {
                        ordered.push_back(utf8ToPath(item.get<std::string>()).generic_u8string());
                    }
                }
                winSettings->recentMaps = std::move(ordered);
            }
            if (data.contains("ui") && data["ui"].is_object()) {
                std::string rawIni = data["ui"].value("dock_ini", winSettings->dockLayoutIni);
                // прибираємо застарілий NoResize=1 зі старих dock_ini
                const std::string legacyNoResize = " NoResize=1";
                size_t nrPos = 0;
                while ((nrPos = rawIni.find(legacyNoResize, nrPos)) != std::string::npos) {
                    rawIni.erase(nrPos, legacyNoResize.size());
                }
                winSettings->dockLayoutIni = std::move(rawIni);

                winSettings->snapToGrid = data["ui"].value("snap_to_grid", winSettings->snapToGrid);
                winSettings->snapStep = data["ui"].value("snap_step", winSettings->snapStep);
                winSettings->hideHudWithUi = data["ui"].value("hide_hud_with_ui", winSettings->hideHudWithUi);
                if (data["ui"].contains("key_hints") && data["ui"]["key_hints"].is_string()) {
                    winSettings->keyHints = keyHintModeFromKey(data["ui"]["key_hints"].get<std::string>(), winSettings->keyHints);
                }
                if (data["ui"].contains("palette_place") && data["ui"]["palette_place"].is_string()) {
                    winSettings->palettePlace = palettePlaceFromKey(data["ui"]["palette_place"].get<std::string>(), winSettings->palettePlace);
                }
                // ключі ui.layers_open і ui.sections старих файлів не читаються
                // section_groups необов'язкове, записи не того типу пропускаються
                if (data["ui"].contains("section_groups") && data["ui"]["section_groups"].is_object()) {
                    winSettings->sectionGroups.groups.clear();
                    for (const auto& [groupId, groupJson] : data["ui"]["section_groups"].items()) {
                        if (!groupJson.is_object()) continue;
                        SectionGroupState group;
                        if (groupJson.contains("order") && groupJson["order"].is_array()) {
                            for (const auto& key : groupJson["order"]) if (key.is_string()) group.order.push_back(key.get<std::string>());
                        }
                        if (groupJson.contains("closed") && groupJson["closed"].is_array()) {
                            for (const auto& key : groupJson["closed"]) if (key.is_string()) group.closed.insert(key.get<std::string>());
                        }
                        if (groupJson.contains("pins") && groupJson["pins"].is_object()) {
                            for (const auto& [section, keys] : groupJson["pins"].items()) {
                                if (!keys.is_array()) continue;
                                std::set<std::string>& pinned = group.pins[section];
                                for (const auto& key : keys) if (key.is_string()) pinned.insert(key.get<std::string>());
                            }
                        }
                        winSettings->sectionGroups.groups[groupId] = group;
                    }
                }
                // у старих файлах немає -> типовий HUD (v і w), невідомі назви пропускаємо
                if (data["ui"].contains("hud_items") && data["ui"]["hud_items"].is_array()) {
                    std::vector<HudItem> loaded;
                    for (const auto& item : data["ui"]["hud_items"]) {
                        HudItem hudItem;
                        if (item.is_string() && hudItemFromKey(item.get<std::string>(), hudItem)) loaded.push_back(hudItem);
                    }
                    winSettings->hudItems = sanitizeHudItems(loaded);
                }
                // у старих файлах немає -> HUD зліва зверху, масштаб 1, фон 0.76
                {
                    HudStyle hudStyle = winSettings->hudStyle;
                    if (data["ui"].contains("hud_pos") && data["ui"]["hud_pos"].is_array() &&
                        data["ui"]["hud_pos"].size() == 2 &&
                        data["ui"]["hud_pos"][0].is_number() && data["ui"]["hud_pos"][1].is_number()) {
                        hudStyle.posX = data["ui"]["hud_pos"][0].get<float>();
                        hudStyle.posY = data["ui"]["hud_pos"][1].get<float>();
                    }
                    hudStyle.scale = data["ui"].value("hud_scale", hudStyle.scale);
                    hudStyle.opacity = data["ui"].value("hud_opacity", hudStyle.opacity);
                    winSettings->hudStyle = sanitizeHudStyle(hudStyle);
                    // необов'язкове: без нього ширина автоматична
                    if (data["ui"].contains("experiments_side_width") && data["ui"]["experiments_side_width"].is_number()) {
                        winSettings->experimentsSideWidth = std::clamp(data["ui"]["experiments_side_width"].get<float>(), 0.0f, 4000.0f);
                    }

                    // вкладка Telemetry (необов'язковий блок)
                    if (data["ui"].contains("telemetry") && data["ui"]["telemetry"].is_object()) {
                        const json& tj = data["ui"]["telemetry"];
                        TelemetryLayout tl;
                        // ключі order і collapsed старих файлів пропускаються
                        if (tj.contains("plot_heights") && tj["plot_heights"].is_array() && tj["plot_heights"].size() == TELEMETRY_PLOTS
                            && tj["plot_heights"][0].is_number() && tj["plot_heights"][1].is_number()) {
                            tl.plotHeight[0] = tj["plot_heights"][0].get<float>();
                            tl.plotHeight[1] = tj["plot_heights"][1].get<float>();
                        }
                        winSettings->telemetryLayout = sanitizeTelemetryLayout(tl);
                    }
                }

                winSettings->sideTabs.initDefaults();
                if (data["ui"].contains("side_tabs") && data["ui"]["side_tabs"].is_object()) {
                    const auto& tabsObj = data["ui"]["side_tabs"];
                    const bool isV2Format = (tabsObj.contains("sim") && tabsObj["sim"].is_object()) ||
                                            (tabsObj.contains("editor") && tabsObj["editor"].is_object());

                    auto loadPanelEntryFromJson = [](const json& t, const CollapsiblePanelDescriptor& desc, SidePanelEntry& entry) {
                        const bool isCollapsed = t.value("collapsed", false);
                        const std::string sideStr = t.value("side", std::string(SideTabManager::sideToString(desc.defaultSide)));
                        entry.open = t.value("open", true); // старі файли без поля: панель відкрита
                        entry.state = isCollapsed ? PanelDockState::Collapsed : PanelDockState::Docked;
                        entry.side = SideTabManager::sideFromString(sideStr, desc.defaultSide);
                        const float rawSz = t.contains("size")
                            ? t.value("size", desc.defaultSize)
                            : t.value("flyout_width", desc.defaultSize);
                        entry.comfortableSize = SideTabManager::clampSideSize(rawSz);
                        // старі файли без нього: типова висота
                        entry.rowHeight = SideTabManager::clampRowHeight(
                            t.value("row_height", SideTabManager::DEFAULT_ROW_HEIGHT));
                        entry.storedDock.dockNodeId = t.value("dock_id", static_cast<uint32_t>(0));
                        entry.storedDock.splitDir = std::clamp(
                            t.value("split_dir", SideTabManager::defaultSplitDirForSide(entry.side)), 0, 3);
                        entry.storedDock.splitRatio = std::clamp(t.value("split_ratio", 0.258f), 0.10f, 0.65f);

                        // міграція старих файлів: нижньої смуги немає
                        if (sideStr == "bottom") {
                            // "size" там був висотою, як ширина не годиться
                            entry.comfortableSize = desc.defaultSize;
                            entry.storedDock = StoredDockPlacement{};
                            entry.storedDock.splitDir = SideTabManager::defaultSplitDirForSide(entry.side);
                            const bool isLog = (desc.id == CollapsiblePanelId::SimLog || desc.id == CollapsiblePanelId::EditorLog);
                            if (isCollapsed && isLog) {
                                // Log, згорнутий у нижню смугу, стає звичайною панеллю знизу
                                entry.state = PanelDockState::Docked;
                                entry.needsBottomRedock = true;
                            }
                            // інші панелі лишаються згорнутими, але в лівій смузі
                        }
                    };

                    if (isV2Format) {
                        for (const auto& desc : COLLAPSIBLE_PANELS) {
                            if (!tabsObj.contains(desc.modeJsonKey) || !tabsObj[desc.modeJsonKey].is_object()) continue;
                            const auto& modeObj = tabsObj[desc.modeJsonKey];
                            if (!modeObj.contains(desc.panelJsonKey) || !modeObj[desc.panelJsonKey].is_object()) continue;
                            loadPanelEntryFromJson(modeObj[desc.panelJsonKey], desc, winSettings->sideTabs.entry(desc.id));
                        }
                    } else {
                        // старий формат: ui.side_tabs.<robot|nav|layers|research> -> ui.side_tabs.sim.<panel>
                        for (const auto& desc : COLLAPSIBLE_PANELS) {
                            if (desc.mode != AppState::Simulation || desc.id == CollapsiblePanelId::SimLog) continue;
                            if (!tabsObj.contains(desc.panelJsonKey) || !tabsObj[desc.panelJsonKey].is_object()) continue;
                            loadPanelEntryFromJson(tabsObj[desc.panelJsonKey], desc, winSettings->sideTabs.entry(desc.id));
                        }
                    }
                }
            }
            if (data.contains("layers") && data["layers"].is_object()) {
                winSettings->showHud = data["layers"].value("show_hud", winSettings->showHud);
            }
        }

        // Новий формат: блок "layers"
        if (data.contains("layers") && data["layers"].is_object()) {
            const auto& lay = data["layers"];
            scene->showGrid = lay.value("show_grid", scene->showGrid);
            scene->showBlockedCells = lay.value("show_blocked_cells", scene->showBlockedCells);
            scene->showVelocityVector = lay.value("show_velocity_vector", scene->showVelocityVector);
            scene->showCollisionPoint = lay.value("show_collision_point", scene->showCollisionPoint);
            lidar.visible = lay.value("show_lidar", lidar.visible);
            scene->showObstacles = lay.value("show_obstacles", scene->showObstacles);
            scene->showPlannedPath = lay.value("show_planned_path", scene->showPlannedPath);
            scene->showTargetMarker = lay.value("show_target", scene->showTargetMarker);
            scene->showLookAheadPoint = lay.value("show_look_ahead", scene->showLookAheadPoint);
            scene->showWaypoints = lay.value("show_waypoints", scene->showWaypoints);
            scene->showWaypointNumbers = lay.value("waypoint_numbers", scene->showWaypointNumbers);
            if (lay.contains("waypoint_color")) scene->waypointColor = parseColor(lay["waypoint_color"]);
            if (lay.contains("waypoint_order_color")) scene->waypointOrderColor = parseColor(lay["waypoint_order_color"]);
            if (lay.contains("debug") && lay["debug"].is_object()) {
                const auto& d = lay["debug"];
                AutopilotDebugLayers& dbg = scene->debugLayers;
                dbg.enabled = d.value("enabled", dbg.enabled);
                dbg.lookAheadLine = d.value("look_ahead_line", dbg.lookAheadLine);
                dbg.headingError = d.value("heading_error", dbg.headingError);
                dbg.pursuitArc = d.value("pursuit_arc", dbg.pursuitArc);
                dbg.pathProjection = d.value("path_projection", dbg.pathProjection);
                dbg.cornerMarks = d.value("corner_marks", dbg.cornerMarks);
                dbg.speedLimit = d.value("speed_limit", dbg.speedLimit);
                dbg.arrivalCircle = d.value("arrival_circle", dbg.arrivalCircle);
                // Вигляд шарів: усе необов'язкове, числа обрізаються до меж слайдерів
                dbg.style.labelScale = std::clamp(d.value("label_scale", dbg.style.labelScale), 0.75f, 2.0f);
                if (d.contains("style") && d["style"].is_object()) {
                    for (int i = 0; i < DEBUG_LAYER_COUNT; ++i) {
                        const DebugLayerId id = static_cast<DebugLayerId>(i);
                        const char* key = debugLayerKey(id);
                        if (!d["style"].contains(key) || !d["style"][key].is_object()) continue;
                        const auto& one = d["style"][key];
                        DebugLayerStyle& st = dbg.style.of(id);
                        if (one.contains("color")) st.color = parseColor(one["color"]);
                        if (one.contains("color2")) st.color2 = parseColor(one["color2"]);
                        st.lineWidth = std::clamp(one.value("line_width", st.lineWidth), 1.0f, 5.0f);
                        const std::string patternName = one.value("line_style", std::string(linePatternName(st.pattern)));
                        st.pattern = linePatternFromName(patternName.c_str());
                        st.pointRadius = std::clamp(one.value("point_radius", st.pointRadius), 2.0f, 10.0f);
                        st.showLabel = one.value("show_label", st.showLabel);
                    }
                }
            }
            if (lay.contains("grid_color")) scene->gridLineColor = parseColor(lay["grid_color"]);
            if (lay.contains("blocked_color")) scene->blockedCellColor = parseColor(lay["blocked_color"]);
            if (lay.contains("lidar_color")) {
                lidar.rayColor = parseColor(lay["lidar_color"]);
            }
            if (lay.contains("path") && lay["path"].is_object()) {
                const auto& pData = lay["path"];
                if (pData.contains("color")) scene->pathEntity->style.outlineColor = parseColor(pData["color"]);
                scene->pathEntity->style.lineWidth = pData.value("line_width", scene->pathEntity->style.lineWidth);
                scene->pathEntity->renderType = pData.value("render_type", scene->pathEntity->renderType);
            }
            // шар Driven trail (поля необов'язкові)
            scene->showTrail = lay.value("show_trail", scene->showTrail);
            if (lay.contains("trail") && lay["trail"].is_object()) {
                const auto& tData = lay["trail"];
                if (tData.contains("color")) scene->trailEntity->style.outlineColor = parseColor(tData["color"]);
                scene->trailEntity->style.lineWidth = std::clamp(tData.value("line_width", scene->trailEntity->style.lineWidth), 1.0f, 5.0f);
                scene->trailClearOnNewRun = tData.value("clear_on_new_run", scene->trailClearOnNewRun);
            }
            // шар Spawn point, у старому файлі його немає
            scene->showSpawn = lay.value("show_spawn", scene->showSpawn);
            if (lay.contains("spawn") && lay["spawn"].is_object()) {
                const auto& sData = lay["spawn"];
                if (sData.contains("color")) scene->spawnColor = parseColor(sData["color"]);
                scene->spawnStyle = (sData.value("style", scene->spawnStyle) == 1) ? 1 : 0;
            }
            // шар Compared paths
            scene->showComparedPaths = lay.value("show_compared_paths", scene->showComparedPaths);
            if (lay.contains("compared_paths") && lay["compared_paths"].is_object()) {
                scene->comparedPathWidth = std::clamp(lay["compared_paths"].value("line_width", scene->comparedPathWidth), 1.0f, 5.0f);
            }
            if (lay.contains("target_view") && lay["target_view"].is_object()) {
                const auto& tvData = lay["target_view"];
                if (tvData.contains("color")) scene->targetPoint->style.outlineColor = parseColor(tvData["color"]);
                scene->targetPoint->style.lineWidth = tvData.value("line_width", scene->targetPoint->style.lineWidth);
            }
        }

        // Зворотна сумісність зі старим форматом settings.json / settings_default.json
        if (data.contains("lidar") && data["lidar"].is_object()) {
            const auto& lData = data["lidar"];
            lidar.visible = lData.value("visible", lidar.visible);
            if (lData.contains("color")) {
                lidar.rayColor = parseColor(lData["color"]);
            }
            if (applyLegacyRobotDefaults) {
                lidar.setRayCount(lData.value("ray_count", lidar.getRayCount()));
                lidar.setMaxDistance(lData.value("max_distance", lidar.getMaxDistance()));
                lidar.setFov(lData.value("fov", lidar.getFov()));
            }
        }

        if (applyLegacyRobotDefaults && data.contains("physics") && data["physics"].is_object()) {
            const auto& pData = data["physics"];
            auto& mp = robot->motionParams;
            mp.linearAccel = pData.value("linear_accel", mp.linearAccel);
            mp.brakeDecel = pData.value("brake_decel", mp.brakeDecel);
            mp.maxAngularSpeed = pData.value("max_angular_speed", mp.maxAngularSpeed);
            mp.angularAccel = pData.value("angular_accel", mp.angularAccel);
            if (pData.contains("velocity")) robot->setVelocity(pData.value("velocity", robot->startVelocity));
            if (pData.contains("radius")) robot->setRadius(pData.value("radius", robot->startRadius));
        }

        if (data.contains("simulation") && data["simulation"].is_object()) {
            const auto& sData = data["simulation"];
            if (!data.contains("layers")) {
                scene->showGrid = sData.value("show_grid", scene->showGrid);
                scene->showBlockedCells = sData.value("show_blocked_cells", scene->showBlockedCells);
                scene->showVelocityVector = sData.value("show_velocity_vector", scene->showVelocityVector);
                scene->showCollisionPoint = sData.value("show_collision_point", scene->showCollisionPoint);
            }
            scene->autonomousMode = sData.value("autonomous_mode", scene->autonomousMode);
            if (applyLegacyRobotDefaults) {
                scene->pathfindingCellSize = sData.value("cell_size", scene->pathfindingCellSize);
                scene->selectedAlgorithm = sData.value("selected_algorithm", scene->selectedAlgorithm);
                scene->selectedCostmapSource = sData.value("selected_costmap_source", scene->selectedCostmapSource);
                scene->useLidarForPathfinding = (scene->selectedCostmapSource == 1);
            }
        }

        if (!data.contains("layers")) {
            if (data.contains("path") && data["path"].is_object()) {
                const auto& pData = data["path"];
                if (pData.contains("color")) scene->pathEntity->style.outlineColor = parseColor(pData["color"]);
                scene->pathEntity->style.lineWidth = pData.value("line_width", 2.5f);
                scene->pathEntity->renderType = pData.value("render_type", 0);
            }
            if (data.contains("target_view") && data["target_view"].is_object()) {
                const auto& tvData = data["target_view"];
                if (tvData.contains("color")) scene->targetPoint->style.outlineColor = parseColor(tvData["color"]);
                scene->targetPoint->style.lineWidth = tvData.value("line_width", 2.0f);
            }
        }
    } catch (...) {
        std::cerr << "[ConfigLoader] Settings are corrupted, using defaults" << std::endl;
    }
}

void ConfigLoader::resetToDefaults(Scene* scene, const std::string& defaultsFile, bool syncSessionFile) {
    if (!scene || !scene->getRobot()) return;

    // 1. Скидаємо параметри робота до еталонного профілю robots/default.json
    RobotProfile defaultProfile;
    std::string profErr;
    if (loadRobotProfile("robots/default.json", defaultProfile, profErr)) {
        applyRobotProfile(*scene, defaultProfile);
    } else {
        // Резервний шлях для сумісності зі старим settings_default.json
        Robot* robot = scene->getRobot();
        robot->motionParams = MotionParams{};
        robot->setVelocity(robot->startVelocity);
        robot->setRadius(robot->startRadius);
        loadAppSettings(defaultsFile, scene, true);
    }

    // 2. Скидаємо візуальні шари з settings_default.json (профіль робота не чіпаємо)
    loadAppSettings(defaultsFile, scene, false);

    if (syncSessionFile) {
        saveAppSettings("settings.json", scene, false);
    }
    scene->requestGridClear = true;
    scene->requestPathUpdate();
}

// ---------- маршрути (routes/*.json) ----------

std::vector<ConfigLoader::RouteFileInfo> ConfigLoader::listRoutes() {
    std::vector<RouteFileInfo> routes;
    std::error_code ec;
    fs::path dir = getBaseDir() / "routes";
    if (fs::exists(dir, ec) && fs::is_directory(dir, ec)) {
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext != ".json") continue;
            // читаємо файл цілком: потрібен блок meta
            // файли без meta.type == "route" пропускаємо
            RouteData route;
            std::string err;
            const std::string stem = entry.path().stem().u8string();
            if (loadRoute("routes/" + stem + ".json", route, err)) {
                routes.push_back(RouteFileInfo{ stem, route.name, route.mapFile });
            }
        }
    }
    std::sort(routes.begin(), routes.end(), [](const RouteFileInfo& a, const RouteFileInfo& b) { return naturalTextLess(a.stem, b.stem); });
    return routes;
}

bool ConfigLoader::saveRoute(const std::string& fileName, const RouteData& route, std::string* outError) {
    // ordered_json: блок meta лишається на початку файлу
    nlohmann::ordered_json data;
    data["meta"]["type"] = "route";
    data["meta"]["format"] = ROUTE_FORMAT_VERSION;
    data["meta"]["name"] = route.name;
    data["meta"]["map"] = route.mapFile;
    data["loop"] = route.loop;
    data["shortest_route"] = route.shortestRoute;
    data["points"] = nlohmann::ordered_json::array();
    for (const Waypoint& w : route.points) {
        nlohmann::ordered_json p;
        p["position"] = { w.pos.x, w.pos.y };
        // ключ пишеться лише коли параметр точки увімкнено
        const WaypointSettings& s = w.settings;
        if (s.useSpeed)     p["speed"] = s.speed;
        if (s.useAccel)     p["accel"] = s.accel;
        if (s.useBrake)     p["brake"] = s.brake;
        if (s.useTurnRate)  p["turn_rate"] = s.turnRate;
        if (s.useTurnAccel) p["turn_accel"] = s.turnAccel;
        if (s.waitSeconds > 0.0f) p["wait"] = s.waitSeconds;
        data["points"].push_back(p);
    }

    std::string resolved = resolveDataPath(fileName);
    std::error_code ec;
    fs::path p = utf8ToPath(resolved);
    if (p.has_parent_path()) {
        fs::create_directories(p.parent_path(), ec);
    }
    std::ofstream file(p);
    if (!file.is_open()) {
        if (outError) *outError = "Failed to open route file for writing: " + fileName;
        return false;
    }
    file << data.dump(2) << "\n";
    return static_cast<bool>(file);
}

bool ConfigLoader::loadRoute(const std::string& fileName, RouteData& outRoute, std::string& outError) {
    std::ifstream file(utf8ToPath(resolveDataPath(fileName)));
    if (!file.is_open()) {
        outError = "file not found";
        return false;
    }
    try {
        json data = json::parse(file);
        if (!data.is_object() || !data.contains("meta") || !data["meta"].is_object()
            || data["meta"].value("type", std::string()) != "route") {
            outError = "not a route file (no meta.type = \"route\")";
            return false;
        }
        if (data["meta"].value("format", 1) > ROUTE_FORMAT_VERSION) {
            outError = "the route file was made by a newer version of the program";
            return false;
        }
        RouteData route;
        route.name = data["meta"].value("name", std::string());
        route.mapFile = data["meta"].value("map", std::string());
        route.loop = data.value("loop", false);
        route.shortestRoute = data.value("shortest_route", false);
        if (data.contains("points") && data["points"].is_array()) {
            for (const auto& p : data["points"]) {
                if (!p.is_object() || !p.contains("position") || !p["position"].is_array() || p["position"].size() < 2) {
                    outError = "a point without \"position\": [x, y]";
                    return false;
                }
                Waypoint w;
                w.pos = glm::vec2(p["position"][0].get<float>(), p["position"][1].get<float>());
                // значення поза межами повзунків обрізаються до меж
                WaypointSettings& s = w.settings;
                if (p.contains("speed"))      { s.useSpeed = true;     s.speed = std::clamp(p["speed"].get<float>(), ROBOT_VELOCITY_MIN, ROBOT_VELOCITY_MAX); }
                if (p.contains("accel"))      { s.useAccel = true;     s.accel = std::clamp(p["accel"].get<float>(), MOTION_ACCEL_MIN, MOTION_ACCEL_MAX); }
                if (p.contains("brake"))      { s.useBrake = true;     s.brake = std::clamp(p["brake"].get<float>(), MOTION_BRAKE_MIN, MOTION_BRAKE_MAX); }
                if (p.contains("turn_rate"))  { s.useTurnRate = true;  s.turnRate = std::clamp(p["turn_rate"].get<float>(), glm::radians(MOTION_TURN_RATE_MIN_DEG), glm::radians(MOTION_TURN_RATE_MAX_DEG)); }
                if (p.contains("turn_accel")) { s.useTurnAccel = true; s.turnAccel = std::clamp(p["turn_accel"].get<float>(), glm::radians(MOTION_TURN_ACCEL_MIN_DEG), glm::radians(MOTION_TURN_ACCEL_MAX_DEG)); }
                s.waitSeconds = std::clamp(p.value("wait", 0.0f), 0.0f, WAYPOINT_WAIT_MAX);
                route.points.push_back(w);
            }
        }
        outRoute = route;
        return true;
    } catch (const std::exception& e) {
        outError = std::string("bad JSON: ") + e.what();
        return false;
    }
}
