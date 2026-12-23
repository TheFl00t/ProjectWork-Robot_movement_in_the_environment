#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

// Дані заїзду: слід, історія швидкостей для графіків, метрики

// ---------- Слід фактично пройденого шляху ----------

inline constexpr float TRAIL_MIN_STEP = 3.0f;       // нова точка сліду кожні 3 px
inline constexpr std::size_t TRAIL_MAX_POINTS = 5000; // найбільше точок у сліді (близько 15 000 px шляху)
inline constexpr float TRAIL_JUMP = 50.0f;          // за крок робот стільки не проїде: його переставили

// Додає позицію робота до сліду, true - точку додано.
// Стрибок -> слід заново, переповнення -> мінус найстаріша чверть
inline bool appendTrailPoint(std::vector<glm::vec2>& trail, const glm::vec2& pos) {
    if (!trail.empty()) {
        const float d = glm::distance(trail.back(), pos);
        if (d < TRAIL_MIN_STEP) return false;
        if (d > TRAIL_JUMP) trail.clear();
    }
    if (trail.size() >= TRAIL_MAX_POINTS) {
        trail.erase(trail.begin(), trail.begin() + static_cast<std::ptrdiff_t>(TRAIL_MAX_POINTS / 4));
    }
    trail.push_back(pos);
    return true;
}

inline float polylineLength(const std::vector<glm::vec2>& points) {
    float length = 0.0f;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        length += glm::distance(points[i], points[i + 1]);
    }
    return length;
}

// ---------- Історія швидкостей для графіків v(t) та omega(t) ----------

// Кільцевий буфер останніх SIZE зразків.
// Зразок раз на SAMPLE_INTERVAL часу симуляції (на паузі графік стоїть)
struct PlotHistory {
    static constexpr int SIZE = 3600; // 120 с
    static constexpr float SAMPLE_INTERVAL = 1.0f / 30.0f;
    using Series = std::array<float, SIZE>;

    Series v{};         // фактична лінійна швидкість, px/s
    Series vCmd{};      // командна лінійна швидкість, px/s
    Series omega{};     // фактична кутова швидкість, rad/s
    Series omegaCmd{};  // командна кутова швидкість, rad/s
    int next = 0;       // комірка для наступного зразка
    int count = 0;      // зразків записано (не більше SIZE)
    long long total = 0; // зразків від очищення (для часу зразка)
    float timer = 0.0f; // час від останнього зразка, с

    static float windowSeconds() { return SIZE * SAMPLE_INTERVAL; }

    // Кожен крок фізики, зразок лише раз на SAMPLE_INTERVAL
    void addStep(float dt, float vNow, float vCommand, float omegaNow, float omegaCommand) {
        timer += dt;
        if (timer + 1e-6f < SAMPLE_INTERVAL) return;
        timer -= SAMPLE_INTERVAL;
        v[static_cast<std::size_t>(next)] = vNow;
        vCmd[static_cast<std::size_t>(next)] = vCommand;
        omega[static_cast<std::size_t>(next)] = omegaNow;
        omegaCmd[static_cast<std::size_t>(next)] = omegaCommand;
        next = (next + 1) % SIZE;
        count = std::min(count + 1, SIZE);
        ++total;
    }

    // Час зразка i (0 - найстаріший), с від очищення історії
    double timeAt(int i) const {
        return static_cast<double>(total - count + i + 1) * static_cast<double>(SAMPLE_INTERVAL);
    }
    double latestTime() const { return static_cast<double>(total) * static_cast<double>(SAMPLE_INTERVAL); }

    // i = 0 - найстаріший зразок, i = count - 1 - найновіший
    float at(const Series& series, int i) const {
        const int oldest = (next - count + SIZE) % SIZE;
        return series[static_cast<std::size_t>((oldest + i) % SIZE)];
    }

    void clear() { *this = PlotHistory(); }
};

// ---------- Метрики заїзду ----------

// Рахуються, поки автопілот виконує завдання (на STOP завмирають).
// Новий заїзд починає їх з нуля
struct RunMetrics {
    // double: тисячі малих доданків (крок 1/120 с), у float похибка
    // округлення на 15 с уже 2 мс
    double taskTime = 0.0;        // час завдання, с (разом із паузами в точках)
    double waitTime = 0.0;        // з нього стоянка в точках, с
    double drivenDistance = 0.0;  // пройдений шлях, px
    // Сума довжин запланованих шляхів до кожної цілі, px (перепланування не рахуються)
    float plannedLength = 0.0f;
    int legs = 0;                 // цілей уже планувалось (відрізків маршруту)
    int plans = 0;                // планувань шляху разом із переплануваннями
    double lastPlanMs = 0.0;
    int lastPlanExpanded = 0;     // клітинок розкрито за останнє планування
    long long expandedTotal = 0;  // те саме за всі планування заїзду
    double planMsTotal = 0.0;
    float lastPlanLength = 0.0f;
    int collisions = 0;           // дотиків до перешкод (один дотик = одна подія)

    // Cross-track error: відстань від робота до ламаної шляху на кожному кроці
    double crossTrackSquares = 0.0;
    int crossTrackSamples = 0;
    float crossTrackMax = 0.0f;

    glm::vec2 plannedGoal = glm::vec2(0.0f); // ціль, до якої планували востаннє
    bool hasPlannedGoal = false;

    // Крок фізики під час завдання, moved - зсув робота за крок
    void addStep(float dt, float moved, bool waiting) {
        taskTime += dt;
        if (waiting) waitTime += dt;
        drivenDistance += moved;
    }

    void addCrossTrack(float distance) {
        crossTrackSquares += static_cast<double>(distance) * distance;
        ++crossTrackSamples;
        crossTrackMax = std::max(crossTrackMax, distance);
    }

    // Шлях до goal сплановано за ms мілісекунд.
    // Нова ціль -> новий відрізок маршруту, його довжина додається до запланованої
    void addPlan(float pathLength, const glm::vec2& goal, double ms, int expanded = 0) {
        ++plans;
        lastPlanMs = ms;
        lastPlanExpanded = expanded;
        planMsTotal += ms;
        expandedTotal += expanded;
        lastPlanLength = pathLength;
        if (!hasPlannedGoal || goal != plannedGoal) {
            ++legs;
            plannedLength += pathLength;
            plannedGoal = goal;
            hasPlannedGoal = true;
        }
    }

    int replans() const { return plans - legs; }

    // Середня швидкість: шлях / час без стоянок у точках
    float averageSpeed() const {
        const double movingTime = taskTime - waitTime;
        return (movingTime > 1e-3) ? static_cast<float>(drivenDistance / movingTime) : 0.0f;
    }

    // Середньоквадратичне відхилення від шляху: sqrt(сума d^2 / n)
    float crossTrackRms() const {
        return (crossTrackSamples > 0) ? static_cast<float>(std::sqrt(crossTrackSquares / crossTrackSamples)) : 0.0f;
    }

    // Пройдений шлях у відсотках від запланованого, 100 = однакові
    float drivenToPlannedPercent() const {
        return (plannedLength > 1.0f) ? static_cast<float>(100.0 * drivenDistance / plannedLength) : 0.0f;
    }
};
