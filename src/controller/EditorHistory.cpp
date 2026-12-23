#include "EditorHistory.h"
#include "ConfigLoader.h"
#include <vector>

EditorSnapshot EditorHistory::capture(Scene& scene) {
    EditorSnapshot snapshot;
    // dump() без відступів: текст лише для порівняння і відновлення
    snapshot.map = ConfigLoader::mapToJson(&scene).dump();
    snapshot.route = scene.currentRoute("", "");
    return snapshot;
}

bool EditorHistory::restore(Scene& scene, const EditorSnapshot& snapshot, std::string* error) {
    const EditorSnapshot now = capture(scene);
    if (now.map != snapshot.map) {
        const json data = json::parse(snapshot.map, nullptr, false); // без винятків, зіпсований текст -> discarded
        if (data.is_discarded()) {
            if (error) *error = "the saved state of the map cannot be read";
            return false;
        }
        if (!ConfigLoader::applyMapJson(data, scene, error)) return false;
    }
    if (!sameRouteContent(now.route, snapshot.route)) {
        scene.restoreRoute(snapshot.route);
    }
    return true;
}

std::string EditorHistory::describe(const EditorSnapshot& older, const EditorSnapshot& newer) {
    std::vector<std::string> parts;
    if (older.map != newer.map) {
        const json a = json::parse(older.map, nullptr, false);
        const json b = json::parse(newer.map, nullptr, false);
        if (a.is_object() && b.is_object()) {
            // value() дає типове значення, якщо ключа немає
            const json none;
            if (a.value("arena", none) != b.value("arena", none)) parts.push_back("arena changed");
            if (a.value("robot_start", none) != b.value("robot_start", none)) parts.push_back("spawn point changed");
            const json obstaclesA = a.value("obstacles", json::array());
            const json obstaclesB = b.value("obstacles", json::array());
            if (obstaclesB.size() > obstaclesA.size()) parts.push_back("obstacle added");
            else if (obstaclesB.size() < obstaclesA.size()) parts.push_back("obstacle deleted");
            else if (obstaclesA != obstaclesB) parts.push_back("obstacle changed");
        }
        if (parts.empty()) parts.push_back("map changed");
    }
    if (!sameRouteContent(older.route, newer.route)) {
        if (newer.route.points.size() > older.route.points.size()) parts.push_back("waypoint added");
        else if (newer.route.points.size() < older.route.points.size()) parts.push_back("waypoint deleted");
        else parts.push_back("route changed");
    }
    if (parts.empty()) return "no change";
    std::string text;
    for (const std::string& part : parts) text += (text.empty() ? "" : ", ") + part;
    return text;
}
