#pragma once

#include <glm/glm.hpp>
#include <cmath>
#include <vector>

// маркер точки спавну (місце і курс старту робота), лише геометрія

enum class SpawnMarkerStyle {
    Outline = 0, // контур розміром із робота + риска курсу
    Dot = 1      // маленька точка + риска курсу
};

constexpr int SPAWN_MARKER_SEGMENTS = 32;   // відрізків у колі контуру
constexpr float SPAWN_DOT_RADIUS = 5.0f;    // радіус точки (Dot), px

inline SpawnMarkerStyle spawnMarkerStyleFromIndex(int index) {
    return index == 1 ? SpawnMarkerStyle::Dot : SpawnMarkerStyle::Outline;
}

// відрізки маркера: пари точок (a0, b0, a1, b1, ...) для renderType 3.
// Outline: коло + риска курсу, Dot: лише риска довжиною radius
inline std::vector<glm::vec2> spawnMarkerSegments(const glm::vec2& pos, float angle, float radius,
                                                  SpawnMarkerStyle style) {
    std::vector<glm::vec2> segments;
    if (radius <= 0.0f) return segments;

    if (style == SpawnMarkerStyle::Outline) {
        const float step = 6.2831853f / static_cast<float>(SPAWN_MARKER_SEGMENTS);
        for (int i = 0; i < SPAWN_MARKER_SEGMENTS; ++i) {
            const float a0 = step * static_cast<float>(i);
            const float a1 = step * static_cast<float>(i + 1);
            segments.push_back(pos + radius * glm::vec2(std::cos(a0), std::sin(a0)));
            segments.push_back(pos + radius * glm::vec2(std::cos(a1), std::sin(a1)));
        }
    }
    // риска курсу: від центра, довжина = радіус
    segments.push_back(pos);
    segments.push_back(pos + radius * glm::vec2(std::cos(angle), std::sin(angle)));
    return segments;
}

// клік по маркеру: всередині кола радіуса робота
inline bool spawnMarkerContains(const glm::vec2& spawnPos, float radius, const glm::vec2& point) {
    const glm::vec2 d = point - spawnPos;
    return d.x * d.x + d.y * d.y <= radius * radius;
}

// робот стоїть точно на спавні (місце і курс)
inline bool robotIsOnSpawn(const glm::vec2& robotPos, float robotAngle, const glm::vec2& spawnPos, float spawnAngle) {
    const glm::vec2 d = robotPos - spawnPos;
    return (d.x * d.x + d.y * d.y) < 0.01f * 0.01f && std::fabs(robotAngle - spawnAngle) < 1e-4f;
}
