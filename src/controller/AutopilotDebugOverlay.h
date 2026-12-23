#pragma once

#include <glm/glm.hpp>
#include <string>
#include <vector>

#include "PathFollower.h"
#include "../model/AutopilotDebug.h"
#include "../model/MapLabel.h"
#include "../model/PathEntity.h"

class Renderer;

// Відлагоджувальні шари автопілота: лінії, дуги, підписи з числами
// Лінії малює Renderer, підписи - GuiManager
class AutopilotDebugOverlay {
public:
    // Підпис із числом біля лінії (координати світу)
    using Label = MapLabel;

    AutopilotDebugOverlay();

    // Перебудовує геометрію за останнім кроком автопілота
    // showLookAheadPoint - прапорець шару зі Scene
    void update(const AutopilotDebugInfo& info, const AutopilotDebugLayers& layers, bool showLookAheadPoint,
                const PathFollower& follower, float robotRadius,
                const glm::vec2& arenaPos, float arenaWidth, float arenaHeight);

    void clear();

    void render(Renderer* renderer) const;

    const std::vector<Label>& getLabels() const { return labels; }

private:
    PathEntity lookPointDot;
    PathEntity lookLine;        // робот -> точка випередження
    PathEntity headingRay;
    PathEntity alphaArc;        // дужка кута alpha
    PathEntity pursuitArc;      // дуга до точки випередження
    PathEntity crossTrackLine;  // робот -> його проекція на шлях
    PathEntity projectionDot;
    PathEntity arrivalCircle;
    PathEntity sharpMarks;      // вершини різких поворотів (> 60 град)
    PathEntity kinkMarks;       // вершини помірних зламів (20..60 град)
    std::vector<Label> labels;
};
