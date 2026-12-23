#pragma once

#include <glm/glm.hpp>
#include <vector>

#include "../model/AutopilotDebug.h"
#include "../model/AutopilotParams.h"
#include "../model/Robot.h"

// Слідування за шляхом (Pure Pursuit): видає команди (v_cmd, omega_cmd)
// Робота не рухає, команди виконує RobotPhysics
class PathFollower {
public:
    AutopilotParams params;
    // > 0: своя крейсерська швидкість до поточної точки, px/s (задає Scene)
    float cruiseOverride = 0.0f;

    // Ламана = позиція робота + точки планувальника
    void setPath(const glm::vec2& startPos, const std::vector<glm::vec2>& waypoints);

    void clear();

    bool hasPath() const { return polyline.size() >= 2; }
    size_t getSegmentIndex() const { return segmentIdx; }
    const std::vector<glm::vec2>& getPolyline() const { return polyline; }
    glm::vec2 getLookAheadPoint() const { return lastLookAhead; }
    bool isRotatingInPlace() const { return rotating; }

    // Результат одного кроку керування
    struct Output {
        MotionCommand cmd;                     // командні v та omega
        bool arrived = false;                  // робот стоїть у кінці шляху
        glm::vec2 lookAhead = glm::vec2(0.0f);
        float distToGoal = 0.0f;               // залишок шляху до кінця, px
        AutopilotDebugInfo debug;              // проміжні величини кроку (шари Debug)
    };

    // Команди для поточного стану робота, раз на крок фізики
    Output computeCommand(const Robot& robot);

    // Відстань випередження: L = max(L_min, T * |v|),
    // без захисту від розгойдування L = L_min
    float lookAheadFor(float speed) const;

    // Кутова швидкість, з якої ще можна загальмувати поворот за кут alpha:
    // omega^2 = 2 * angularAccel * |alpha|
    static float brakingOmega(float alpha, float angularAccel);

    // Вершини попереду: різкі повороти (> 60 град) і злами (20..60 град)
    void cornersAhead(std::vector<glm::vec2>& sharp, std::vector<glm::vec2>& kinks) const;

    // Відстань від p до ламаної (cross-track error)
    static float distanceToPolyline(const glm::vec2& p, const std::vector<glm::vec2>& poly);

private:
    std::vector<glm::vec2> polyline;
    size_t segmentIdx = 0;                       // відрізок [i, i+1] під роботом, лише вперед
    glm::vec2 lastLookAhead = glm::vec2(0.0f);
    bool rotating = false;                       // розворот на місці (гістерезис)

    // Косинус кута зламу у вершині i: 1 - прямо, 0.707 - 45 град, 0 - 90 град
    float cornerCos(size_t i) const;
    bool isSharpCorner(size_t i) const;   // > 60 град: розворот на місці
    bool isKink(size_t i) const;          // 20..60 град: пригальмувати, по дузі
};
