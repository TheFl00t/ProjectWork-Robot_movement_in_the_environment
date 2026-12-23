#pragma once

// Visitor для об'єктів моделі, реалізацію (малювання) дає View
class Robot;
class Environment;
class CircleObstacle;
class RectObstacle;
class Line;
class Point;
class PathEntity;
class TargetPoint;

class IEntityVisitor {
public:
    virtual ~IEntityVisitor() = default;

    virtual void visit(const Robot& robot) = 0;
    virtual void visit(const Environment& env) = 0;
    virtual void visit(const CircleObstacle& circle) = 0;
    virtual void visit(const RectObstacle& rect) = 0;
    virtual void visit(const Line& line) = 0;
    virtual void visit(const Point& point) = 0;
    virtual void visit(const PathEntity& path) = 0;
    virtual void visit(const TargetPoint& target) = 0;
};
