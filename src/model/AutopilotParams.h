#pragma once

// Параметри автопілота (профіль робота, блок "navigation")
struct AutopilotParams {
    float lookAheadDistance = 40.0f;  // мінімальна відстань випередження L_min, px
    float cruiseSpeed = 220.0f;       // крейсерська швидкість, px/s
    float arrivalTolerance = 10.0f;   // радіус прибуття, px
    float kinkSpeed = 80.0f;          // швидкість на помірному зламі (20..60 град), px/s
                                      // (при 110 робота виносить на ~3.5 px убік)
    float cornerSpeed = 55.0f;        // під'їзд до різкого повороту (> 60 град), px/s
    bool antiOscillation = true;      // захист від розгойдування курсу
};

// Межі повзунків і значень із файлів профілю
inline constexpr float AUTOPILOT_LOOKAHEAD_MIN = 15.0f;
inline constexpr float AUTOPILOT_LOOKAHEAD_MAX = 150.0f;
inline constexpr float AUTOPILOT_CRUISE_MIN    = 20.0f;
inline constexpr float AUTOPILOT_CRUISE_MAX    = 600.0f;
inline constexpr float AUTOPILOT_TOLERANCE_MIN = 4.0f;
inline constexpr float AUTOPILOT_TOLERANCE_MAX = 40.0f;
inline constexpr float AUTOPILOT_KINK_SPEED_MIN   = 20.0f;
inline constexpr float AUTOPILOT_KINK_SPEED_MAX   = 400.0f;
inline constexpr float AUTOPILOT_CORNER_SPEED_MIN = 20.0f;
inline constexpr float AUTOPILOT_CORNER_SPEED_MAX = 200.0f;
