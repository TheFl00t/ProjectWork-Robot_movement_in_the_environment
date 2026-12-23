#pragma once

#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

// Проміжні розрахунки автопілота для показу на карті (лише дані й геометрія)

// Що зараз обмежує командну швидкість автопілота
enum class SpeedLimitReason {
    None,          // автопілот не працює
    Cruise,
    Turn,          // поворот: обмеження кутової швидкості
    Goal,          // гальмування перед кінцем шляху
    SharpCorner,   // гальмування перед різким поворотом
    Kink,          // гальмування перед помірним зламом
    RotateInPlace, // розворот на місці: v = 0
    Arrival        // доїзд до цілі по прямій без керма
};

inline const char* speedLimitName(SpeedLimitReason reason) {
    switch (reason) {
        case SpeedLimitReason::Cruise:        return "cruise";
        case SpeedLimitReason::Turn:          return "turn";
        case SpeedLimitReason::Goal:          return "goal";
        case SpeedLimitReason::SharpCorner:   return "sharp corner";
        case SpeedLimitReason::Kink:          return "kink";
        case SpeedLimitReason::RotateInPlace: return "rotate in place";
        case SpeedLimitReason::Arrival:       return "arrival";
        case SpeedLimitReason::None:
        default:                              return "-";
    }
}

// Величини одного кроку керування
struct AutopilotDebugInfo {
    bool valid = false;                       // false: автопілот не веде робота
    glm::vec2 robotPos = glm::vec2(0.0f);
    float heading = 0.0f;                     // курс робота, рад
    glm::vec2 closestPoint = glm::vec2(0.0f); // проекція робота на шлях
    float crossTrack = 0.0f;                  // відхилення від шляху, px
    glm::vec2 lookAhead = glm::vec2(0.0f);
    float lookDist = 0.0f;                    // відстань до неї L_d, px
    float alpha = 0.0f;                       // похибка курсу, рад
    float kappa = 0.0f;                       // кривизна дуги, 1/px
    bool rotating = false;
    float vCmd = 0.0f;                        // командна швидкість, px/s
    float omegaCmd = 0.0f;                    // командна кутова швидкість, рад/с
    SpeedLimitReason limit = SpeedLimitReason::None; // що обмежило vCmd
};

// ---------- Вигляд шарів ----------

// Шари автопілота, порядок як у вкладці Layers
enum class DebugLayerId {
    LookPoint,
    LookLine,    // робот -> точка випередження
    Heading,     // промінь курсу + дужка кута alpha
    PursuitArc,
    Projection,  // проекція на шлях + відрізок до неї
    Corners,     // різкі повороти і злами
    SpeedLimit,  // підпис із командною швидкістю
    Arrival,
    Count
};
constexpr int DEBUG_LAYER_COUNT = static_cast<int>(DebugLayerId::Count);

enum class LinePattern { Solid, Dashed, Dotted };

inline const char* linePatternName(LinePattern pattern) {
    switch (pattern) {
        case LinePattern::Dashed: return "dashed";
        case LinePattern::Dotted: return "dotted";
        case LinePattern::Solid:
        default:                  return "solid";
    }
}

// Невідома назва -> суцільна лінія
inline LinePattern linePatternFromName(const char* name) {
    if (name && std::strcmp(name, "dashed") == 0) return LinePattern::Dashed;
    if (name && std::strcmp(name, "dotted") == 0) return LinePattern::Dotted;
    return LinePattern::Solid;
}

// Вигляд одного шару. Які поля шар використовує - debugLayerFields()
struct DebugLayerStyle {
    glm::vec4 color = glm::vec4(1.0f);
    glm::vec4 color2 = glm::vec4(1.0f);       // другий колір (шари з двома елементами)
    float lineWidth = 1.5f;                   // px екрана (1..5)
    LinePattern pattern = LinePattern::Solid;
    float pointRadius = 4.0f;                 // px світу (2..10)
    bool showLabel = true;                    // підпис із числом біля лінії
};

// Поля стилю, які шар використовує (основний колір є в кожного)
enum DebugStyleField : unsigned {
    DSF_COLOR2  = 1u << 0,
    DSF_WIDTH   = 1u << 1,
    DSF_PATTERN = 1u << 2,
    DSF_POINT   = 1u << 3,
    DSF_LABEL   = 1u << 4  // підпис можна сховати
};

inline unsigned debugLayerFields(DebugLayerId id) {
    switch (id) {
        case DebugLayerId::LookPoint:  return DSF_POINT;
        case DebugLayerId::LookLine:   return DSF_WIDTH | DSF_PATTERN | DSF_LABEL;
        case DebugLayerId::Heading:    return DSF_COLOR2 | DSF_WIDTH | DSF_PATTERN | DSF_LABEL;
        case DebugLayerId::PursuitArc: return DSF_WIDTH | DSF_PATTERN | DSF_LABEL;
        case DebugLayerId::Projection: return DSF_WIDTH | DSF_PATTERN | DSF_POINT | DSF_LABEL;
        case DebugLayerId::Corners:    return DSF_COLOR2 | DSF_POINT;
        case DebugLayerId::SpeedLimit: return 0u; // лише колір тексту
        case DebugLayerId::Arrival:    return DSF_WIDTH | DSF_PATTERN | DSF_LABEL;
        default:                       return 0u;
    }
}

// Ключ шару в settings.json (layers.debug.style)
inline const char* debugLayerKey(DebugLayerId id) {
    switch (id) {
        case DebugLayerId::LookPoint:  return "look_ahead_point";
        case DebugLayerId::LookLine:   return "look_ahead_line";
        case DebugLayerId::Heading:    return "heading_error";
        case DebugLayerId::PursuitArc: return "pursuit_arc";
        case DebugLayerId::Projection: return "path_projection";
        case DebugLayerId::Corners:    return "corner_marks";
        case DebugLayerId::SpeedLimit: return "speed_limit";
        case DebugLayerId::Arrival:    return "arrival_circle";
        default:                       return "";
    }
}

// Вигляд усіх шарів, конструктор задає типові значення
struct AutopilotDebugStyle {
    std::array<DebugLayerStyle, DEBUG_LAYER_COUNT> layers;
    float labelScale = 1.0f; // розмір тексту підписів (0.75..2)

    AutopilotDebugStyle() {
        of(DebugLayerId::LookPoint).color = glm::vec4(0.2f, 0.9f, 1.0f, 1.0f);
        of(DebugLayerId::LookLine).color = glm::vec4(0.25f, 0.65f, 1.0f, 1.0f);
        of(DebugLayerId::Heading).color = glm::vec4(0.25f, 0.9f, 0.45f, 1.0f);   // промінь курсу
        of(DebugLayerId::Heading).color2 = glm::vec4(1.0f, 0.35f, 0.35f, 1.0f);  // дужка кута alpha
        of(DebugLayerId::PursuitArc).color = glm::vec4(1.0f, 0.85f, 0.2f, 1.0f);
        of(DebugLayerId::PursuitArc).lineWidth = 2.0f;
        of(DebugLayerId::Projection).color = glm::vec4(1.0f, 0.45f, 0.85f, 1.0f);
        of(DebugLayerId::Corners).color = glm::vec4(1.0f, 0.3f, 0.3f, 1.0f);     // різкий поворот
        of(DebugLayerId::Corners).color2 = glm::vec4(1.0f, 0.85f, 0.2f, 1.0f);   // помірний злам
        of(DebugLayerId::SpeedLimit).color = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
        of(DebugLayerId::Arrival).color = glm::vec4(0.85f, 0.85f, 0.85f, 0.9f);
    }

    DebugLayerStyle& of(DebugLayerId id) { return layers[static_cast<size_t>(id)]; }
    const DebugLayerStyle& of(DebugLayerId id) const { return layers[static_cast<size_t>(id)]; }
};

// Які відлагоджувальні шари показувати
struct AutopilotDebugLayers {
    bool enabled = true;          // вимикач усієї групи
    bool lookAheadLine = false;   // робот -> точка випередження (L_d)
    bool headingError = false;    // промінь курсу і дужка кута alpha
    bool pursuitArc = false;      // дуга радіуса R = 1 / kappa
    bool pathProjection = false;
    bool cornerMarks = false;
    bool speedLimit = false;      // командна швидкість і що її обмежило
    bool arrivalCircle = false;
    AutopilotDebugStyle style;
};

// Штрихова лінія з ламаної: пари точок (початок і кінець кожного штриха).
// Штрих на вершині ламаної ділиться на два відрізки
inline std::vector<glm::vec2> dashSegments(const std::vector<glm::vec2>& line, float dash, float gap) {
    std::vector<glm::vec2> out;
    if (line.size() < 2 || dash <= 0.0f || gap <= 0.0f) return out;
    bool drawing = true; // штрих (true) чи проміжок (false)
    float left = dash;   // лишилося до кінця штриха / проміжку
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        const glm::vec2 a = line[i];
        const float len = glm::distance(a, line[i + 1]);
        if (len < 1e-6f) continue;
        const glm::vec2 dir = (line[i + 1] - a) / len;
        float pos = 0.0f; // пройдено вздовж поточного відрізка
        while (pos < len) {
            const float step = std::min(left, len - pos);
            if (drawing) {
                out.push_back(a + dir * pos);
                out.push_back(a + dir * (pos + step));
            }
            pos += step;
            left -= step;
            if (left <= 1e-6f) {
                drawing = !drawing;
                left = drawing ? dash : gap;
            }
        }
    }
    return out;
}

// Дуга кола від кута a0 до a1 (рад).
// Вісь Y вниз, тому кут росте за годинниковою стрілкою
inline std::vector<glm::vec2> arcPoints(const glm::vec2& center, float radius, float a0, float a1, int segments) {
    std::vector<glm::vec2> pts;
    if (segments < 1) segments = 1;
    pts.reserve(static_cast<size_t>(segments) + 1);
    for (int i = 0; i <= segments; ++i) {
        const float a = a0 + (a1 - a0) * (static_cast<float>(i) / static_cast<float>(segments));
        pts.push_back(center + glm::vec2(std::cos(a), std::sin(a)) * radius);
    }
    return pts;
}

// Дуга Pure Pursuit: коло, дотичне до курсу в pos, через точку випередження.
//   радіус R = 1 / kappa (зі знаком),
//   центр  C = pos + n * R, n = (-sin(heading), cos(heading)),
//   дуга охоплює кут 2 * alpha (кут між дотичною і хордою = половина центрального).
// Майже нульова кривизна -> відрізок
inline std::vector<glm::vec2> pursuitArcPoints(const glm::vec2& pos, float heading, float kappa, float alpha,
                                               const glm::vec2& lookAhead, int segments = 24) {
    if (std::abs(kappa) < 1e-4f) {
        return { pos, lookAhead };
    }
    const float radius = 1.0f / kappa;
    const glm::vec2 normal(-std::sin(heading), std::cos(heading));
    const glm::vec2 center = pos + normal * radius;
    const float a0 = std::atan2(pos.y - center.y, pos.x - center.x); // кут напрямку центр -> робот
    return arcPoints(center, std::abs(radius), a0, a0 + 2.0f * alpha, segments);
}
