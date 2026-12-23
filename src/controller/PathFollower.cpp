#include "PathFollower.h"
#include "RobotPhysics.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

// --- Сталі контролера ---

// Похибка курсу, вище якої робот розвертається на місці
const float ROTATE_ENTER_ANGLE = glm::radians(38.0f);
// Вихід з розвороту на місці: похибка менша за цей кут
// Гістерезис: вхід 38 град, вихід 10 град
const float ROTATE_EXIT_ANGLE = glm::radians(10.0f);

// Час випередження T у формулі L = max(L_min, T * |v|), с
// Підсилення керма 2*v/L, при L = T*v воно стале (2/T)
const float LOOKAHEAD_TIME = 0.35f;

// Різкий поворот: кут > 60 град (cos < 0.5), розворот на місці
// Помірний злам: 20..60 град (cos < 0.94), проїзд по дузі
const float SHARP_CORNER_COS = 0.50f;
const float KINK_COS = 0.94f;
// Відстань до вершини повороту, де точка випередження йде далі, px
const float CORNER_RELEASE_DIST = 8.0f;
// Швидкості повороту і зламу: AutopilotParams::cornerSpeed, kinkSpeed

// Нижня межа v у формулі omega = v * kappa, px/s
const float STEER_MIN_SPEED = 55.0f;
// Гальмуємо з 80 % сповільнення: запас на крок фізики
const float BRAKE_MARGIN = 0.8f;
// У повороті потрібна omega <= 65 % максимальної
const float TURN_RATE_MARGIN = 0.65f;
// Нижче цієї швидкості робот вважається зупиненим, px/s
const float STOPPED_SPEED = 3.0f;
// Мінімальна відстань у формулі кривизни (проти ділення на ~0), px
const float MIN_LOOK_DIST = 10.0f;
// Скільки відрізків уперед переглядаємо, шукаючи найближчий
const size_t PROGRESS_WINDOW = 6;

// Проекція p на відрізок ab, t у [0, 1]
glm::vec2 projectOnSegment(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b, float& outT) {
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    if (len2 < 1e-6f) {
        outT = 0.0f;
        return a;
    }
    outT = std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f);
    return a + ab * outT;
}

// Швидкість, з якої можна загальмувати до vEnd: v^2 = vEnd^2 + 2*a*s
float speedBefore(float dist, float decel, float vEnd = 0.0f) {
    return std::sqrt(vEnd * vEnd + 2.0f * decel * std::max(0.0f, dist));
}

} // namespace

void PathFollower::setPath(const glm::vec2& startPos, const std::vector<glm::vec2>& waypoints) {
    polyline.clear();
    segmentIdx = 0;
    if (waypoints.empty()) return;

    polyline.reserve(waypoints.size() + 1);
    polyline.push_back(startPos);
    for (const glm::vec2& wp : waypoints) {
        // точки, що майже збігаються з попередньою, пропускаємо
        if (glm::distance(polyline.back(), wp) > 1.0f) {
            polyline.push_back(wp);
        }
    }
    if (polyline.size() == 1) {
        polyline.push_back(waypoints.back()); // робот уже стоїть у єдиній точці шляху
    }
    lastLookAhead = polyline.back();
}

void PathFollower::clear() {
    polyline.clear();
    segmentIdx = 0;
    rotating = false;
}

float PathFollower::lookAheadFor(float speed) const {
    const float minL = std::max(params.lookAheadDistance, MIN_LOOK_DIST);
    if (!params.antiOscillation) return minL;
    return std::max(minL, LOOKAHEAD_TIME * std::abs(speed));
}

float PathFollower::brakingOmega(float alpha, float angularAccel) {
    return std::sqrt(2.0f * BRAKE_MARGIN * std::max(angularAccel, 0.0f) * std::abs(alpha));
}

float PathFollower::distanceToPolyline(const glm::vec2& p, const std::vector<glm::vec2>& poly) {
    if (poly.empty()) return 0.0f;
    if (poly.size() == 1) return glm::distance(p, poly[0]);
    float best = std::numeric_limits<float>::infinity();
    for (size_t i = 0; i + 1 < poly.size(); ++i) {
        float t = 0.0f;
        const glm::vec2 q = projectOnSegment(p, poly[i], poly[i + 1], t);
        best = std::min(best, glm::distance(p, q));
    }
    return best;
}

float PathFollower::cornerCos(size_t i) const {
    if (i == 0 || i + 1 >= polyline.size()) return 1.0f; // крайні точки зламу не мають
    const glm::vec2 d1 = polyline[i] - polyline[i - 1];
    const glm::vec2 d2 = polyline[i + 1] - polyline[i];
    const float l1 = glm::length(d1);
    const float l2 = glm::length(d2);
    if (l1 < 1e-4f || l2 < 1e-4f) return 1.0f;
    return glm::dot(d1 / l1, d2 / l2);
}

bool PathFollower::isSharpCorner(size_t i) const {
    return cornerCos(i) < SHARP_CORNER_COS;
}

bool PathFollower::isKink(size_t i) const {
    const float c = cornerCos(i);
    return c < KINK_COS && c >= SHARP_CORNER_COS;
}

void PathFollower::cornersAhead(std::vector<glm::vec2>& sharp, std::vector<glm::vec2>& kinks) const {
    sharp.clear();
    kinks.clear();
    for (size_t i = segmentIdx + 1; i + 1 < polyline.size(); ++i) {
        if (isSharpCorner(i)) sharp.push_back(polyline[i]);
        else if (isKink(i)) kinks.push_back(polyline[i]);
    }
}

PathFollower::Output PathFollower::computeCommand(const Robot& robot) {
    Output out;
    if (!hasPath()) {
        out.arrived = true;
        return out;
    }

    const glm::vec2 pos = robot.entityPos;
    const glm::vec2 goal = polyline.back();
    const MotionParams& mp = robot.activeMotion(); // профіль або налаштування точки маршруту
    const size_t lastSeg = polyline.size() - 2;

    // 1. ПРОГРЕС: найближчий відрізок серед наступних (індекс лише вперед)
    float bestDist = std::numeric_limits<float>::infinity();
    size_t bestIdx = segmentIdx;
    float t = 0.0f;
    const size_t searchEnd = std::min(lastSeg, segmentIdx + PROGRESS_WINDOW);
    for (size_t i = segmentIdx; i <= searchEnd; ++i) {
        float ti = 0.0f;
        const glm::vec2 proj = projectOnSegment(pos, polyline[i], polyline[i + 1], ti);
        const float d = glm::distance(pos, proj);
        if (d < bestDist - 0.5f) { // дальший відрізок лише якщо помітно ближчий
            bestDist = d;
            bestIdx = i;
            t = ti;
        }
    }
    segmentIdx = bestIdx;
    // Кінець відрізка -> наступний
    while (segmentIdx < lastSeg && t > 0.98f) {
        ++segmentIdx;
        projectOnSegment(pos, polyline[segmentIdx], polyline[segmentIdx + 1], t);
    }
    const glm::vec2 closestPt = projectOnSegment(pos, polyline[segmentIdx], polyline[segmentIdx + 1], t);

    // Дані для шарів Debug, на керування не впливають
    out.debug.valid = true;
    out.debug.robotPos = pos;
    out.debug.heading = robot.getAngle();
    out.debug.closestPoint = closestPt;
    out.debug.crossTrack = glm::distance(pos, closestPt);

    // 2. ЗАЛИШОК ШЛЯХУ до кінця, до різкого повороту і до зламу
    float remaining = glm::distance(closestPt, polyline[segmentIdx + 1]);
    float distToSharp = -1.0f; // -1 = попереду немає
    float distToKink = -1.0f;
    for (size_t i = segmentIdx + 1; i + 1 < polyline.size(); ++i) {
        if (distToSharp < 0.0f && isSharpCorner(i)) distToSharp = remaining;
        if (distToKink < 0.0f && isKink(i)) distToKink = remaining;
        remaining += glm::distance(polyline[i], polyline[i + 1]);
    }
    const float directDist = glm::distance(pos, goal);
    out.distToGoal = std::max(remaining, directDist);

    // крейсерська швидкість: профіль або своя для точки, не більша за макс.
    const float cruise = (cruiseOverride > 0.0f) ? cruiseOverride : params.cruiseSpeed;
    const float vCruise = std::min(cruise, robot.getVelocity());
    const float decel = BRAKE_MARGIN * mp.brakeDecel;

    // 3. ПРИБУТТЯ: у радіусі arrivalTolerance omega = 0,
    // робот доїжджає по прямій і зупиняється
    if (segmentIdx == lastSeg && directDist <= params.arrivalTolerance) {
        const float along = glm::dot(goal - pos, robot.getHeading()); // скільки ще їхати вперед, px
        out.cmd.v = (along > 0.0f) ? std::min(vCruise, speedBefore(along, decel)) : 0.0f;
        out.cmd.omega = 0.0f;
        out.arrived = out.cmd.v <= STOPPED_SPEED && std::abs(robot.motion.v) <= STOPPED_SPEED;
        out.lookAhead = goal;
        lastLookAhead = goal;
        rotating = false;
        out.debug.lookAhead = goal;
        out.debug.lookDist = directDist;
        out.debug.limit = SpeedLimitReason::Arrival;
        out.debug.vCmd = out.cmd.v;
        out.debug.omegaCmd = out.cmd.omega;
        return out;
    }

    // 4. ТОЧКА ВИПЕРЕДЖЕННЯ: відстань L уздовж ламаної від проекції
    // За різкий поворот не заглядаємо: ціль на продовженні відрізка
    const float L = lookAheadFor(robot.motion.v);
    glm::vec2 lookAhead = goal;
    {
        float left = L;            // скільки ще треба відкласти
        float travelled = 0.0f;    // пройдено вздовж ламаної від проекції робота
        glm::vec2 segStart = closestPt;
        for (size_t i = segmentIdx; i <= lastSeg; ++i) {
            const glm::vec2 segEnd = polyline[i + 1];
            const float segLen = glm::distance(segStart, segEnd);
            if (segLen >= left && segLen > 1e-5f) {
                lookAhead = segStart + (segEnd - segStart) * (left / segLen);
                break;
            }
            left -= segLen;
            travelled += segLen;
            if (i == lastSeg) break; // далі шляху немає
            if (isSharpCorner(i + 1) && travelled > CORNER_RELEASE_DIST) {
                const glm::vec2 dir = glm::normalize(polyline[i + 1] - polyline[i]);
                lookAhead = segEnd + dir * left;
                break;
            }
            segStart = segEnd;
        }
    }
    lastLookAhead = lookAhead;
    out.lookAhead = lookAhead;

    // 5. ПОХИБКА КУРСУ alpha: кут до точки випередження, [-pi, pi]
    const glm::vec2 toLook = lookAhead - pos;
    const float alpha = RobotPhysics::wrapAngle(std::atan2(toLook.y, toLook.x) - robot.getAngle());
    const float absAlpha = std::abs(alpha);
    const float turnSign = (alpha >= 0.0f) ? 1.0f : -1.0f;
    out.debug.lookAhead = lookAhead;
    out.debug.lookDist = glm::length(toLook);
    out.debug.alpha = alpha;

    // 6. РОЗВОРОТ НА МІСЦІ при великій похибці курсу
    if (params.antiOscillation) {
        // гістерезис: вхід > 38 град, вихід < 10 град і обертання пригальмоване
        if (!rotating && absAlpha > ROTATE_ENTER_ANGLE) {
            rotating = true;
        } else if (rotating && absAlpha < ROTATE_EXIT_ANGLE
                   && std::abs(robot.motion.omega) <= brakingOmega(ROTATE_EXIT_ANGLE, mp.angularAccel) + 0.05f) {
            rotating = false;
        }
    } else {
        rotating = absAlpha > ROTATE_ENTER_ANGLE; // один поріг, без гістерезису
    }

    if (rotating) {
        float omega = mp.maxAngularSpeed;
        if (params.antiOscillation) {
            // не обертаємось швидше, ніж встигнемо зупинитись до alpha = 0
            omega = std::min(omega, brakingOmega(alpha, mp.angularAccel));
        }
        out.cmd.v = 0.0f;
        out.cmd.omega = turnSign * omega;
        out.debug.rotating = true;
        out.debug.limit = SpeedLimitReason::RotateInPlace;
        out.debug.omegaCmd = out.cmd.omega;
        return out;
    }

    // 7. ШВИДКІСТЬ: крейсерська, обмежена поворотом, ціллю і зламами
    // Pure Pursuit: дуга кола через робота і точку випередження,
    // кривизна kappa = 2 * sin(alpha) / Ld, Ld - відстань до точки
    const float Ld = std::max(glm::length(toLook), MIN_LOOK_DIST);
    const float kappa = 2.0f * std::sin(alpha) / Ld;

    // Командна швидкість = найменше з обмежень (причину запам'ятовуємо)
    float vCmd = vCruise;
    SpeedLimitReason limitReason = SpeedLimitReason::Cruise;
    auto limitSpeed = [&](float limit, SpeedLimitReason reason) {
        if (limit < vCmd) {
            vCmd = limit;
            limitReason = reason;
        }
    };
    if (std::abs(kappa) > 1e-4f) {
        // на дузі omega = v * kappa, тому v <= omega_max / |kappa|
        limitSpeed(TURN_RATE_MARGIN * mp.maxAngularSpeed / std::abs(kappa), SpeedLimitReason::Turn);
    }
    // перед ціллю: встигнути зупинитись у кінці шляху
    limitSpeed(speedBefore(out.distToGoal, decel), SpeedLimitReason::Goal);
    // перед різким поворотом: скинути до cornerSpeed
    if (distToSharp >= 0.0f) {
        limitSpeed(speedBefore(distToSharp - CORNER_RELEASE_DIST, decel, params.cornerSpeed), SpeedLimitReason::SharpCorner);
    }
    // перед зламом: скинути до kinkSpeed за відстань випередження
    if (distToKink >= 0.0f) {
        limitSpeed(speedBefore(distToKink - lookAheadFor(0.0f), decel, params.kinkSpeed), SpeedLimitReason::Kink);
    }
    out.cmd.v = std::max(0.0f, vCmd);

    // 8. КУТОВА ШВИДКІСТЬ: omega = v * kappa (v не менша за STEER_MIN_SPEED)
    const float vRef = std::max(std::abs(robot.motion.v), STEER_MIN_SPEED);
    float omega = vRef * kappa;
    if (params.antiOscillation) {
        const float limit = brakingOmega(alpha, mp.angularAccel);
        omega = std::clamp(omega, -limit, limit);
    }
    out.cmd.omega = std::clamp(omega, -mp.maxAngularSpeed, mp.maxAngularSpeed);
    out.debug.kappa = kappa;
    out.debug.limit = limitReason;
    out.debug.vCmd = out.cmd.v;
    out.debug.omegaCmd = out.cmd.omega;
    return out;
}
