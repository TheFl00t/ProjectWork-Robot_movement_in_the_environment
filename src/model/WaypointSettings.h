#pragma once

#include "MotionModel.h"

// Власні налаштування точки маршруту: параметри руху дорогою до неї
// (без прапорця use... береться значення профілю) і пауза в точці
struct WaypointSettings {
    bool useSpeed = false;
    float speed = 220.0f;            // крейсерська швидкість, px/s
    bool useAccel = false;
    float accel = 400.0f;            // px/s^2
    bool useBrake = false;
    float brake = 800.0f;            // px/s^2
    bool useTurnRate = false;
    float turnRate = 3.14159265f;    // rad/s
    bool useTurnAccel = false;
    float turnAccel = 8.0f;          // rad/s^2
    float waitSeconds = 0.0f;        // пауза в точці, с (0 - не чекати)

    // хоча б один параметр руху свій
    bool changesMotion() const { return useSpeed || useAccel || useBrake || useTurnRate || useTurnAccel; }
    // є хоч якісь власні налаштування
    bool hasOwn() const { return changesMotion() || waitSeconds > 0.0f; }
};

// Найдовша пауза в точці, с
inline constexpr float WAYPOINT_WAIT_MAX = 60.0f;

// Параметри профілю, де позначені замінено значеннями точки
inline MotionParams legMotionParams(const MotionParams& profile, const WaypointSettings& s) {
    MotionParams p = profile;
    if (s.useAccel)     p.linearAccel = s.accel;
    if (s.useBrake)     p.brakeDecel = s.brake;
    if (s.useTurnRate)  p.maxAngularSpeed = s.turnRate;
    if (s.useTurnAccel) p.angularAccel = s.turnAccel;
    return p;
}

inline float legCruiseSpeed(float profileCruise, const WaypointSettings& s) {
    return s.useSpeed ? s.speed : profileCruise;
}
