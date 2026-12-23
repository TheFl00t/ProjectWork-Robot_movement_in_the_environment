#pragma once

#include "Mission.h"

#include <cmath>
#include <string>
#include <vector>

// Маршрут як файл: точки у порядку списку, їхні налаштування, Loop, Shortest route
// позначки відвідано і поточна ціль у файл не потрапляють
struct RouteData {
    std::string name;      // meta.name
    std::string mapFile;   // meta.map: файл карти, напр. "maze.json"
    bool loop = false;
    bool shortestRoute = false;
    std::vector<Waypoint> points; // поле visited тут завжди false
};

constexpr int ROUTE_FORMAT_VERSION = 1;

inline RouteData routeFromMission(const Mission& mission, const std::string& name, const std::string& mapFile) {
    RouteData route;
    route.name = name;
    route.mapFile = mapFile;
    route.loop = mission.loop;
    route.shortestRoute = mission.autoOrder;
    route.points = mission.points;
    for (Waypoint& w : route.points) w.visited = false;
    return route;
}

// старі точки прибираються, порядок об'їзду = порядок списку, поточна точка перша
inline void applyRouteToMission(const RouteData& route, Mission& mission) {
    mission.clear();
    for (const Waypoint& w : route.points) {
        mission.append(w.pos);
        mission.points.back().settings = w.settings;
    }
    mission.loop = route.loop;
    mission.autoOrder = route.shortestRoute;
    mission.useListOrder();
    mission.restart();
}

// badIndex: номер першої точки поза ареною
inline bool routeInsideArena(const RouteData& route, const glm::vec2& arenaPos, float arenaWidth, float arenaHeight,
                             int* badIndex = nullptr) {
    for (size_t i = 0; i < route.points.size(); ++i) {
        const glm::vec2& p = route.points[i].pos;
        const bool inside = p.x >= arenaPos.x && p.x <= arenaPos.x + arenaWidth
                         && p.y >= arenaPos.y && p.y <= arenaPos.y + arenaHeight;
        if (!inside) {
            if (badIndex) *badIndex = static_cast<int>(i);
            return false;
        }
    }
    return true;
}

inline bool sameWaypointSettings(const WaypointSettings& a, const WaypointSettings& b) {
    auto nearF = [](float x, float y) { return std::fabs(x - y) < 1e-3f; };
    // значення вимкненого параметра не порівнюємо
    return a.useSpeed == b.useSpeed && (!a.useSpeed || nearF(a.speed, b.speed))
        && a.useAccel == b.useAccel && (!a.useAccel || nearF(a.accel, b.accel))
        && a.useBrake == b.useBrake && (!a.useBrake || nearF(a.brake, b.brake))
        && a.useTurnRate == b.useTurnRate && (!a.useTurnRate || nearF(a.turnRate, b.turnRate))
        && a.useTurnAccel == b.useTurnAccel && (!a.useTurnAccel || nearF(a.turnAccel, b.turnAccel))
        && nearF(a.waitSeconds, b.waitSeconds);
}

// Чи однаковий вміст маршрутів, назва і карта не враховуються
inline bool sameRouteContent(const RouteData& a, const RouteData& b) {
    if (a.loop != b.loop || a.shortestRoute != b.shortestRoute || a.points.size() != b.points.size()) return false;
    for (size_t i = 0; i < a.points.size(); ++i) {
        const glm::vec2 d = a.points[i].pos - b.points[i].pos;
        if (std::fabs(d.x) > 1e-2f || std::fabs(d.y) > 1e-2f) return false;
        if (!sameWaypointSettings(a.points[i].settings, b.points[i].settings)) return false;
    }
    return true;
}
