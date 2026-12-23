#pragma once

#include <glm/glm.hpp>
#include <vector>

#include "../model/MapLabel.h"
#include "../model/Mission.h"
#include "../model/PathEntity.h"

class Renderer;

// Маркери точок маршруту: лінія, кружечки, номери
// Лінії й кружечки малює Renderer, номери - GuiManager
class MissionOverlay {
public:
    // Перебудовує маркери за станом місії
    // dimmed - усі точки тьмяні, blocked[i] - точка i в заблокованій клітинці
    void update(const Mission& mission, const glm::vec4& color, const glm::vec4& orderColor, bool showNumbers,
                const glm::vec2& arenaPos, float arenaWidth, float arenaHeight,
                bool dimmed = false, const std::vector<bool>* blocked = nullptr);

    void clear();

    void render(Renderer* renderer) const;

    const std::vector<MapLabel>& getLabels() const { return labels; }
    // Кільця підсвічування (порожні, якщо точку не підсвічено)
    const PathEntity& getHoverRing() const { return hoverRing; }
    const PathEntity& getSelectedRing() const { return selectedRing; }

    static constexpr float DOT_RADIUS = 5.0f;      // радіус кружечка точки, px світу
    static constexpr float CURRENT_RADIUS = 7.0f;  // радіус кружечка поточної точки
    static constexpr float VISITED_ALPHA = 0.35f;  // у скільки разів тьмяніша пройдена точка
    static constexpr float RING_RADIUS = 12.0f;    // радіус кільця підсвічування

private:
    PathEntity routeLine;    // лінія через точки в порядку об'їзду
    PathEntity loopLine;     // штрихова лінія повернення (loop)
    PathEntity visitedDots;
    PathEntity pendingDots;
    PathEntity currentDot;
    PathEntity blockedDots;  // точки в заблокованих клітинках (редактор карт)
    PathEntity hoverRing;    // біле кільце: точка під курсором
    PathEntity selectedRing; // кільце кольору шару: вибрана точка
    std::vector<MapLabel> labels;
};
