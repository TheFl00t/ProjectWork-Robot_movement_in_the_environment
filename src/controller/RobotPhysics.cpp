#include "RobotPhysics.h"
#include <algorithm>
#include <cmath>

float RobotPhysics::moveTowards(float value, float target, float maxDelta) {
    if (target > value) return std::min(value + maxDelta, target);
    return std::max(value - maxDelta, target);
}

float RobotPhysics::wrapAngle(float a) {
    const float PI = 3.14159265f;
    while (a > PI) a -= 2.0f * PI;
    while (a < -PI) a += 2.0f * PI;
    return a;
}

void RobotPhysics::applyManualInput(Robot& robot, float throttle, float turn) {
    const MotionParams& p = robot.motionParams;
    float maxV = robot.getVelocity();
    // Назад повільніше: reverseSpeedFactor
    robot.command.v = (throttle >= 0.0f) ? (throttle * maxV) : (throttle * maxV * p.reverseSpeedFactor);
    robot.command.omega = turn * p.maxAngularSpeed;
}

RobotPhysics::StepResult RobotPhysics::step(Robot& robot, Environment& env, float dt) {
    // обмеження: профіль робота або налаштування точки маршруту
    const MotionParams& p = robot.activeMotion();
    MotionState& s = robot.motion;

    // 1. Обмежуємо командні швидкості лімітами робота
    float maxV = robot.getVelocity();
    float vCmd = std::clamp(robot.command.v, -maxV * p.reverseSpeedFactor, maxV);
    float wCmd = std::clamp(robot.command.omega, -p.maxAngularSpeed, p.maxAngularSpeed);

    // 2. Лінійна швидкість: при реверсі спочатку гальмуємо до 0 (brakeDecel),
    //    залишок кроку розганяємо з linearAccel
    if (s.v * vCmd < 0.0f) {
        float decelDelta = p.brakeDecel * dt;
        if (std::abs(s.v) > decelDelta) {
            s.v = moveTowards(s.v, 0.0f, decelDelta);
        } else {
            float remDt = dt - (std::abs(s.v) / std::max(p.brakeDecel, 1e-4f));
            s.v = moveTowards(0.0f, vCmd, p.linearAccel * remDt);
        }
    } else {
        bool slowing = std::abs(vCmd) < std::abs(s.v);
        float linRate = slowing ? p.brakeDecel : p.linearAccel;
        s.v = moveTowards(s.v, vCmd, linRate * dt);
    }

    // 3. Кутова швидкість: |d(omega)| <= angularAccel * dt
    s.omega = moveTowards(s.omega, wCmd, p.angularAccel * dt);

    // 4. Кінематика (напівнеявний метод Ейлера):
    //    theta_{k+1} = theta_k + omega * dt
    //    pos_{k+1}   = pos_k + v * (cos theta_{k+1}, sin theta_{k+1}) * dt
    robot.setAngle(wrapAngle(robot.getAngle() + s.omega * dt));

    StepResult result;
    if (std::abs(s.v) > 1e-6f) {
        glm::vec2 totalMove = robot.getHeading() * s.v * dt;
        result = moveWithCollisions(robot, env, totalMove);
        if (result.collided) {
            s.v = 0.0f; // зіткнення гасить лінійну швидкість
        }
    }
    return result;
}

CollisionInfo RobotPhysics::checkAt(Robot& robot, Environment& env, const glm::vec2& pos) {
    glm::vec2 oldPos = robot.entityPos;
    robot.entityPos = pos;
    CollisionInfo info = env.checkCollisionResult(&robot);
    robot.entityPos = oldPos;
    return info;
}

// Підкроки (<= 0.5 радіуса) + бісекція (8 ітерацій) до контакту зі стіною
RobotPhysics::StepResult RobotPhysics::moveWithCollisions(Robot& robot, Environment& env, const glm::vec2& totalMove) {
    StepResult result;
    float moveDist = glm::length(totalMove);

    int subSteps = std::max(1, static_cast<int>(std::ceil(moveDist / std::max(1.0f, robot.getRadius() * 0.5f))));
    subSteps = std::min(subSteps, 32);
    glm::vec2 subMove = totalMove / static_cast<float>(subSteps);

    for (int i = 0; i < subSteps; ++i) {
        glm::vec2 nextPos = robot.entityPos + subMove;
        CollisionInfo info = checkAt(robot, env, nextPos);

        if (!info.collided) {
            robot.entityPos = nextPos;
        } else {
            glm::vec2 low = robot.entityPos;
            glm::vec2 high = nextPos;

            for (int j = 0; j < 8; ++j) {
                glm::vec2 diff = high - low;
                if (glm::dot(diff, diff) < 0.01f) break;

                glm::vec2 mid = (low + high) * 0.5f;
                if (!checkAt(robot, env, mid).collided) {
                    low = mid;
                } else {
                    high = mid;
                }
            }
            robot.entityPos = low;
            result.collision = checkAt(robot, env, high);
            result.collided = true;
            break;
        }
    }
    return result;
}
