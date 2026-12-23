#include "AutopilotDebugOverlay.h"
#include "../view/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

const float PI = 3.14159265f;

// Довжини штриха і проміжку, px світу
const float DASH_LENGTH = 8.0f;
const float DASH_GAP = 6.0f;
const float DOT_LENGTH = 2.0f;
const float DOT_GAP = 5.0f;

// Лінія шару: суцільна або окремі відрізки (renderType 3)
void setLine(PathEntity& e, const std::vector<glm::vec2>& points, const glm::vec4& color, float width, LinePattern pattern) {
    e.style.outlineColor = color;
    e.style.lineWidth = width;
    switch (pattern) {
        case LinePattern::Dashed:
            e.renderType = 3;
            e.waypoints = dashSegments(points, DASH_LENGTH, DASH_GAP);
            break;
        case LinePattern::Dotted:
            e.renderType = 3;
            e.waypoints = dashSegments(points, DOT_LENGTH, DOT_GAP);
            break;
        case LinePattern::Solid:
        default:
            e.renderType = 0;
            e.waypoints = points;
            break;
    }
}

// Кружечки шару (renderType 1)
void setDots(PathEntity& e, const std::vector<glm::vec2>& points, const glm::vec4& color, float radius) {
    e.renderType = 1;
    e.style.outlineColor = color;
    e.dotRadius = radius;
    e.waypoints = points;
}

// Число з decimals знаками після коми
std::string num(double value, int decimals) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, value);
    return buf;
}

} // namespace

AutopilotDebugOverlay::AutopilotDebugOverlay() {}

void AutopilotDebugOverlay::clear() {
    for (PathEntity* e : { &lookPointDot, &lookLine, &headingRay, &alphaArc, &pursuitArc, &crossTrackLine,
                           &projectionDot, &arrivalCircle, &sharpMarks, &kinkMarks }) {
        e->waypoints.clear();
    }
    labels.clear();
}

void AutopilotDebugOverlay::update(const AutopilotDebugInfo& info, const AutopilotDebugLayers& layers, bool showLookAheadPoint,
                                   const PathFollower& follower, float robotRadius,
                                   const glm::vec2& arenaPos, float arenaWidth, float arenaHeight) {
    clear();
    if (!info.valid || !layers.enabled) return;

    // Кружечки (renderType 1) малюються лише в межах арени
    for (PathEntity* e : { &lookPointDot, &projectionDot, &sharpMarks, &kinkMarks }) {
        e->arenaPos = arenaPos;
        e->arenaWidth = arenaWidth;
        e->arenaHeight = arenaHeight;
    }

    const AutopilotDebugStyle& style = layers.style;
    const glm::vec2 pos = info.robotPos;
    const glm::vec2 headingDir(std::cos(info.heading), std::sin(info.heading));

    // Точка випередження
    if (showLookAheadPoint) {
        const DebugLayerStyle& st = style.of(DebugLayerId::LookPoint);
        setDots(lookPointDot, { info.lookAhead }, st.color, st.pointRadius);
    }

    // Відрізок до точки випередження, його довжина = L_d
    if (layers.lookAheadLine) {
        const DebugLayerStyle& st = style.of(DebugLayerId::LookLine);
        setLine(lookLine, { pos, info.lookAhead }, st.color, st.lineWidth, st.pattern);
        if (st.showLabel) {
            labels.push_back({ (pos + info.lookAhead) * 0.5f + glm::vec2(0.0f, -10.0f),
                               "L = " + num(info.lookDist, 0) + " px", st.color });
        }
    }

    // Похибка курсу alpha: кут між курсом і напрямком на точку
    // Дужка кута завжди суцільна
    if (layers.headingError) {
        const DebugLayerStyle& st = style.of(DebugLayerId::Heading);
        const float rayLen = std::max(info.lookDist, robotRadius + 15.0f);
        setLine(headingRay, { pos, pos + headingDir * rayLen }, st.color, st.lineWidth, st.pattern);
        const float arcRadius = std::clamp(0.5f * info.lookDist, robotRadius + 6.0f, robotRadius + 30.0f);
        setLine(alphaArc, arcPoints(pos, arcRadius, info.heading, info.heading + info.alpha, 16),
                st.color2, st.lineWidth, LinePattern::Solid);
        if (st.showLabel) {
            const float midAngle = info.heading + 0.5f * info.alpha;
            labels.push_back({ pos + glm::vec2(std::cos(midAngle), std::sin(midAngle)) * (arcRadius + 12.0f),
                               "alpha = " + num(glm::degrees(info.alpha), 0) + " deg", st.color2 });
        }
    }

    // Дуга Pure Pursuit (при розвороті на місці й доїзді її нема)
    if (layers.pursuitArc && !info.rotating && info.limit != SpeedLimitReason::Arrival) {
        const DebugLayerStyle& st = style.of(DebugLayerId::PursuitArc);
        const std::vector<glm::vec2> arc = pursuitArcPoints(pos, info.heading, info.kappa, info.alpha, info.lookAhead);
        setLine(pursuitArc, arc, st.color, st.lineWidth, st.pattern);
        if (st.showLabel) {
            const glm::vec2 mid = arc[arc.size() / 2];
            const std::string text = (std::abs(info.kappa) < 1e-4f)
                ? std::string("straight")
                : "R = " + num(1.0 / std::abs(info.kappa), 0) + " px";
            labels.push_back({ mid + glm::vec2(0.0f, 12.0f), text, st.color });
        }
    }

    // Проекція робота на шлях
    if (layers.pathProjection) {
        const DebugLayerStyle& st = style.of(DebugLayerId::Projection);
        setLine(crossTrackLine, { pos, info.closestPoint }, st.color, st.lineWidth, st.pattern);
        setDots(projectionDot, { info.closestPoint }, st.color, st.pointRadius);
        if (st.showLabel) {
            labels.push_back({ info.closestPoint + glm::vec2(8.0f, 8.0f),
                               "off path " + num(info.crossTrack, 1) + " px", st.color });
        }
    }

    // Вершини шляху попереду: різкі повороти і злами
    if (layers.cornerMarks) {
        const DebugLayerStyle& st = style.of(DebugLayerId::Corners);
        std::vector<glm::vec2> sharp, kinks;
        follower.cornersAhead(sharp, kinks);
        setDots(sharpMarks, sharp, st.color, st.pointRadius);
        setDots(kinkMarks, kinks, st.color2, st.pointRadius);
    }

    // Коло допуску прибуття
    if (layers.arrivalCircle && follower.hasPath()) {
        const DebugLayerStyle& st = style.of(DebugLayerId::Arrival);
        const glm::vec2 goal = follower.getPolyline().back();
        const float tolerance = follower.params.arrivalTolerance;
        setLine(arrivalCircle, arcPoints(goal, tolerance, 0.0f, 2.0f * PI, 40), st.color, st.lineWidth, st.pattern);
        if (st.showLabel) {
            labels.push_back({ goal + glm::vec2(tolerance + 4.0f, -tolerance - 4.0f),
                               "tolerance " + num(tolerance, 0) + " px", st.color });
        }
    }

    // Командна швидкість і її обмеження (лише підпис)
    if (layers.speedLimit) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "v cmd %.0f px/s: %s", info.vCmd, speedLimitName(info.limit));
        labels.push_back({ pos + glm::vec2(-robotRadius, robotRadius + 8.0f), buf, style.of(DebugLayerId::SpeedLimit).color });
    }
}

void AutopilotDebugOverlay::render(Renderer* renderer) const {
    if (!renderer) return;
    for (const PathEntity* e : { &arrivalCircle, &sharpMarks, &kinkMarks, &crossTrackLine, &projectionDot,
                                 &lookLine, &headingRay, &pursuitArc, &alphaArc, &lookPointDot }) {
        if (!e->waypoints.empty()) renderer->renderEntity(e);
    }
}
