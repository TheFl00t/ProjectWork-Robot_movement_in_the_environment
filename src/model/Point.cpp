#include "Point.h"

Point::Point(glm::vec2 pos, glm::vec4 col)
    : Entity(pos)
{
    style.mode = DrawMode::Outline;
    style.outlineColor = col;
}

Point::~Point() {}

void Point::update(float dt) {}

void Point::setAlpha(float alpha) {
    style.outlineColor.a = alpha;
}