#pragma once

#include "AppState.h"

class Scene;
class FixedStepper;
class StatusLog;

namespace ModeSwitch {
    // Єдине місце, де перемикається режим, пише одне повідомлення Mode: ...
    bool switchMode(AppState& state, AppState targetMode, Scene* scene, FixedStepper& stepper, StatusLog& statusLog);

    // Test drive: перехід у Simulation і запуск автопілота (або підказка)
    void startTestDrive(AppState& state, Scene* scene, FixedStepper& stepper, StatusLog& statusLog);
}
