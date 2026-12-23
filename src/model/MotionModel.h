#pragma once

// Параметри та стан руху робота (модель unicycle)

// Обмеження динаміки (1 світова одиниця = 1 піксель)
struct MotionParams {
    float linearAccel = 400.0f;         // розгін, px/s^2
    float brakeDecel = 800.0f;          // гальмування, px/s^2
    float maxAngularSpeed = 3.14159265f;// rad/s (180 град/с)
    float angularAccel = 8.0f;          // rad/s^2
    float reverseSpeedFactor = 0.5f;    // частка макс. швидкості заднім ходом
};

// Межі повзунків (кути в градусах, як у GUI)
inline constexpr float MOTION_ACCEL_MIN          = 50.0f;
inline constexpr float MOTION_ACCEL_MAX          = 1500.0f;
inline constexpr float MOTION_BRAKE_MIN          = 50.0f;
inline constexpr float MOTION_BRAKE_MAX          = 2500.0f;
inline constexpr float MOTION_TURN_RATE_MIN_DEG  = 30.0f;
inline constexpr float MOTION_TURN_RATE_MAX_DEG  = 540.0f;
inline constexpr float MOTION_TURN_ACCEL_MIN_DEG = 60.0f;
inline constexpr float MOTION_TURN_ACCEL_MAX_DEG = 1800.0f;

// Кінематичний стан (курс theta лежить у Robot::angle)
struct MotionState {
    float v = 0.0f;      // лінійна швидкість уздовж курсу, px/s (< 0 - задній хід)
    float omega = 0.0f;  // кутова швидкість, rad/s (> 0 - за годинниковою, бо вісь Y вниз)
};

// Командні швидкості від ручного керування або автопілота
struct MotionCommand {
    float v = 0.0f;
    float omega = 0.0f;
};
