#include "MissionOverlay.h"
#include "../model/AutopilotDebug.h"
#include "../view/Renderer.h"

#include <string>

void MissionOverlay::clear() {
    for (PathEntity* e : { &routeLine, &loopLine, &visitedDots, &pendingDots, &currentDot, &blockedDots, &hoverRing, &selectedRing }) {
        e->waypoints.clear();
    }
    labels.clear();
}

void MissionOverlay::update(const Mission& mission, const glm::vec4& color, const glm::vec4& orderColor, bool showNumbers,
                            const glm::vec2& arenaPos, float arenaWidth, float arenaHeight,
                            bool dimmed, const std::vector<bool>* blocked) {
    clear();
    if (mission.empty()) return;

    // пройдені точки прозоріші, поточна світліша (наполовину до білого)
    const glm::vec4 visitedColor(color.r, color.g, color.b, color.a * VISITED_ALPHA);
    const glm::vec4 currentColor(glm::mix(glm::vec3(color), glm::vec3(1.0f), 0.5f), color.a);

    // Лінія маршруту: точки в порядку об'їзду
    std::vector<glm::vec2> route;
    for (int index : mission.visitOrder) route.push_back(mission.pointPos(index));
    routeLine.renderType = 0;
    routeLine.style.outlineColor = glm::vec4(color.r, color.g, color.b, color.a * 0.6f * (dimmed ? VISITED_ALPHA : 1.0f));
    routeLine.style.lineWidth = 1.5f;
    if (route.size() >= 2) routeLine.waypoints = route;

    // Для loop: штрихова лінія від останньої точки до першої
    loopLine.renderType = 3;
    loopLine.style.outlineColor = routeLine.style.outlineColor;
    loopLine.style.lineWidth = 1.5f;
    if (mission.loop && route.size() >= 2) {
        loopLine.waypoints = dashSegments({ route.back(), route.front() }, 8.0f, 6.0f);
    }

    // Кружечки: три групи точок
    for (PathEntity* e : { &visitedDots, &pendingDots, &currentDot, &blockedDots }) {
        e->renderType = 1;
        e->arenaPos = arenaPos;      // кружечки малюються лише в межах арени
        e->arenaWidth = arenaWidth;
        e->arenaHeight = arenaHeight;
    }
    visitedDots.style.outlineColor = visitedColor;
    visitedDots.dotRadius = DOT_RADIUS;
    pendingDots.style.outlineColor = color;
    pendingDots.dotRadius = DOT_RADIUS;
    currentDot.style.outlineColor = currentColor;
    currentDot.dotRadius = CURRENT_RADIUS;
    const glm::vec4 blockedColor(1.0f, 0.25f, 0.25f, 1.0f);
    blockedDots.style.outlineColor = blockedColor;
    blockedDots.dotRadius = DOT_RADIUS + 1.0f;

    for (int i = 0; i < mission.size(); ++i) {
        const glm::vec2 p = mission.pointPos(i);
        // одна ціль: усі точки тьмяні, як пройдені
        const bool visited = dimmed || mission.isVisited(i);
        const bool current = !visited && i == mission.currentIndex;
        const bool isBlocked = blocked && static_cast<size_t>(i) < blocked->size() && (*blocked)[static_cast<size_t>(i)];
        if (isBlocked)    blockedDots.waypoints.push_back(p);
        else if (visited) visitedDots.waypoints.push_back(p);
        else if (current) currentDot.waypoints.push_back(p);
        else              pendingDots.waypoints.push_back(p);

        if (showNumbers) {
            // номер точки (з одиниці) праворуч угорі
            // номер точки під курсором білий
            const bool hovered = (i == mission.hoveredIndex);
            const glm::vec4 labelColor = hovered ? glm::vec4(1.0f)
                : (isBlocked ? blockedColor : (visited ? visitedColor : (current ? currentColor : color)));
            MapLabel label;
            label.worldPos = p + glm::vec2(8.0f, -22.0f);
            // зірочка: точка має власні налаштування
            label.text = std::to_string(i + 1) + (mission.hasOwnSettings(i) ? "*" : "");
            label.color = labelColor;
            if (mission.autoOrder) {
                // друге число: порядок відвідування
                label.suffix = std::to_string(mission.orderPosition(i) + 1);
                label.suffixColor = glm::vec4(orderColor.r, orderColor.g, orderColor.b,
                                              orderColor.a * (visited ? VISITED_ALPHA : 1.0f));
            }
            labels.push_back(label);
        }
    }

    // Кільця підсвічування: коло з 24 відрізків
    const float fullTurn = 6.2831853f; // 2 * pi
    selectedRing.renderType = 0;
    selectedRing.style.outlineColor = currentColor;
    selectedRing.style.lineWidth = 1.5f;
    if (mission.validIndex(mission.selectedIndex)) {
        selectedRing.waypoints = arcPoints(mission.pointPos(mission.selectedIndex), RING_RADIUS, 0.0f, fullTurn, 24);
    }
    hoverRing.renderType = 0;
    hoverRing.style.outlineColor = glm::vec4(1.0f);
    hoverRing.style.lineWidth = 2.0f;
    if (mission.validIndex(mission.hoveredIndex)) {
        hoverRing.waypoints = arcPoints(mission.pointPos(mission.hoveredIndex), RING_RADIUS, 0.0f, fullTurn, 24);
    }
}

void MissionOverlay::render(Renderer* renderer) const {
    if (!renderer) return;
    for (const PathEntity* e : { &routeLine, &loopLine, &visitedDots, &pendingDots, &currentDot, &blockedDots, &selectedRing, &hoverRing }) {
        if (!e->waypoints.empty()) renderer->renderEntity(e);
    }
}
