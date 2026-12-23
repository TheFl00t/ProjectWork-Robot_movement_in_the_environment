#pragma once

#include "AutopilotParams.h"
#include "Entity.h"
#include "MotionModel.h"
#include <string>

// Профіль параметрів робота (robots/*.json)
struct RobotProfile {
    std::string name = "default";

    // Корпус і зовнішній вигляд (body)
    float radius = 15.0f;
    RenderStyle bodyStyle{
        DrawMode::FillAndOutline,
        glm::vec4(0.0f, 1.0f, 0.0f, 0.3f),
        glm::vec4(0.0f, 1.0f, 0.0f, 1.0f),
        2.5f
    };
    glm::vec4 headingColor{ 1.0f, 1.0f, 1.0f, 1.0f }; // колір мітки напрямку

    // Параметри руху (motion)
    float maxSpeed = 300.0f; // максимальна лінійна швидкість (Robot::velocity)
    MotionParams motion;

    // Геометрія сканування лідара (lidar)
    int lidarRayCount = 180;
    float lidarMaxDistance = 300.0f;
    float lidarFov = 6.2831853f; // 360 град у радіанах

    // Налаштування навігації та планувальника (navigation)
    int costmapSource = 0;   // 0 = Global Static Environment, 1 = Live Lidar Scan
    int algorithm = 0;       // номер PathAlgorithm: 0 = A* (Euclidean) ... 4 = Theta*
    float cellSize = 20.0f;
    float safetyMargin = 4.0f; // запас безпеки навколо перешкод, px (додається до радіуса робота)
    AutopilotParams autopilot; // параметри слідування за шляхом
};
