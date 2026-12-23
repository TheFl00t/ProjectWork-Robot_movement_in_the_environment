#include "../model/ActionRegistry.h"
#include "ModeSwitch.h"
#include "Scene.h"
#include "FixedStepper.h"
#include "StatusLog.h"
#include "LidarProcessor.h"

namespace ModeSwitch {

bool switchMode(AppState& state, AppState targetMode, Scene* scene, FixedStepper& stepper, StatusLog& statusLog) {
    if (state == targetMode) {
        return false;
    }

    state = targetMode;
    stepper.reset();

    if (targetMode == AppState::Experiments) {
        // Сцену не чіпаємо, вона просто не оновлюється
        statusLog.info("Mode: Experiments (simulation is paused)");
        return true;
    }

    if (targetMode == AppState::Editor) {
        if (scene) {
            if (scene->getRobot()) {
                scene->getRobot()->haltImmediately();
            }
            scene->stopTask();
        }
        statusLog.info("Mode: Map Editor");
    } else {
        statusLog.info("Mode: Simulation");
        if (scene) {
            scene->requestGridClear = true;
            scene->requestPathUpdate();
            if (Robot* robot = scene->getRobot()) {
                // Робота не переносимо, навіть якщо він стоїть у перешкоді. Лише попереджаємо
                if (scene->checkCollision(robot->entityPos)) {
                    statusLog.warning("Robot is inside an obstacle - move it in the Map Editor or press "
                                      + actionKeyText(Action::ResetRun));
                }
                if (scene->getEnvironmentPointer()) {
                    LidarProcessor::updateLidar(*robot, *scene->getEnvironmentPointer());
                }
            }
        }
    }

    return true;
}

void startTestDrive(AppState& state, Scene* scene, FixedStepper& stepper, StatusLog& statusLog) {
    switchMode(state, AppState::Simulation, scene, stepper, statusLog);
    stepper.setPaused(false);
    stepper.resetClock();

    if (scene) {
        scene->autonomousMode = true;
        if (scene->targetPoint && scene->targetPoint->active) {
            scene->startTask();
            statusLog.success("Test drive started");
        } else {
            statusLog.info("Test drive: right-click to set a target");
        }
    }
}

} // namespace ModeSwitch
