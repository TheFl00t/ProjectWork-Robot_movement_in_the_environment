#pragma once

#include "Entity.h"
#include "Lidar.h"
#include "MotionModel.h"

class Robot : public Entity {
private:
    float radius;
    float velocity;      // макс. лінійна швидкість ("velocity" у config.json)
    float angle = 0.0f;  // курс theta, rad (0 = вправо, вісь Y вниз)
    Lidar lidar;

public:
    MotionParams motionParams;   // обмеження динаміки з профілю робота
    // Обмеження на шляху до точки з власними налаштуваннями (підставляє Scene)
    MotionParams legMotion;
    bool legMotionActive = false;
    // Чинні обмеження: їх читають фізика і автопілот
    const MotionParams& activeMotion() const { return legMotionActive ? legMotion : motionParams; }
    MotionState motion;          // поточні v та omega
    MotionCommand command;       // командні v та omega

    // Колір мітки напрямку (відрізок від центра до краю корпусу)
    glm::vec4 headingMarkColor{ 1.0f, 1.0f, 1.0f, 1.0f };

    // Значення для функції Reset
    glm::vec2 startPos;
    float startRadius;
    float startVelocity;
    float startAngle = 0.0f;

    Robot(glm::vec2 pos, float radius, float velocity);
    ~Robot();

    void update(float dt) override;
    bool containsPoint(glm::vec2 point) override;

    bool getBounds(glm::vec2& outMin, glm::vec2& outMax) const override;
    void resizeByGizmo(const glm::vec2& mousePos) override;
    void accept(IEntityVisitor& visitor) const override { visitor.visit(*this); }

    Lidar& getLidar() { return lidar; }
    const Lidar& getLidar() const { return lidar; }

    float getRadius() const { return radius; }
    float getVelocity() const { return velocity; }
    float getAngle() const { return angle; }

    // Одиничний вектор курсу (cos theta, sin theta)
    glm::vec2 getHeading() const { return glm::vec2(std::cos(angle), std::sin(angle)); }
    // Вектор швидкості у світових координатах
    glm::vec2 getVelocityVector() const { return getHeading() * motion.v; }

    void setRadius(float newRadius);
    void setVelocity(float newVelocity);
    void setAngle(float a) { angle = a; }

    // Плавне гальмування: команди = 0, фізика сповільнить із brakeDecel
    void stopCommand() { command = MotionCommand{}; }
    // Миттєве обнулення швидкостей
    void haltImmediately() { command = MotionCommand{}; motion = MotionState{}; }
    // Скидання: позиція, курс, швидкості
    void resetToStart() {
        entityPos = startPos;
        angle = startAngle;
        haltImmediately();
    }
};