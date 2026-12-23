#pragma once

#include "../model/Robot.h"
#include "../model/Environment.h"

// фізика руху робота: кінематика unicycle, обмеження прискорень,
// зіткнення (sub-stepping + бісекція)
class RobotPhysics {
public:
    struct StepResult {
        bool collided = false;
        CollisionInfo collision;
    };

    // один фіксований крок інтегрування тривалістю dt
    static StepResult step(Robot& robot, Environment& env, float dt);

    // танкове керування: throttle і turn у [-1, 1]
    static void applyManualInput(Robot& robot, float throttle, float turn);

    // наближення value до target, зміна не більша за maxDelta
    static float moveTowards(float value, float target, float maxDelta);

    // кут у діапазон [-pi, pi]
    static float wrapAngle(float a);

    // перевірка колізії в точці pos без зміни позиції робота
    static CollisionInfo checkAt(Robot& robot, Environment& env, const glm::vec2& pos);

private:
    static StepResult moveWithCollisions(Robot& robot, Environment& env, const glm::vec2& totalMove);
};
