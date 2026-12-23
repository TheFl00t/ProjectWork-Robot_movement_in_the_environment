#pragma once

#include <algorithm>
#include <cmath>

// Симуляційний час і фіксований крок фізики
class FixedStepper {
public:
    static constexpr float FIXED_DT = 1.0f / 120.0f;
    static constexpr int BASE_MAX_STEPS_PER_FRAME = 8;  // ліміт кроків за кадр при x1
    static constexpr int MAX_STEPS_PER_FRAME_CAP = 40;  // верхня межа кроків за кадр (для x10)
    static constexpr float MAX_FRAME_DT = 0.1f;         // обмеження реального dt кадру, с
    static constexpr float MIN_TIME_SCALE = 0.1f;
    static constexpr float MAX_TIME_SCALE = 10.0f;
    static constexpr int NUM_SCALES = 12;
    static constexpr float TIME_SCALES[NUM_SCALES] = {
        0.1f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 10.0f
    };

    bool paused = false;             // Пауза симуляційного часу
    float timeScale = 1.0f;          // Множник швидкості часу (x0.1 .. x10)
    float effectiveTimeScale = 1.0f; // Досягнута швидкість часу (середня за ~0.25 с)
    bool speedCapped = false;        // вперлись у ліміт кроків за кадр
    double simTime = 0.0;            // Симуляційний час заїзду, с

    void setPaused(bool p) {
        paused = p;
        accumulator = 0.0f;
        resetSpeedMonitor();
        if (!paused) {
            pendingSingleSteps = 0;
        }
    }

    void togglePause() {
        setPaused(!paused);
    }

    // Один фіксований крок під час паузи
    void requestSingleStep() {
        if (paused) {
            pendingSingleSteps = 1;
        }
    }

    // Найближча сходинка шкали в логарифмічному просторі
    static float snapToLadder(float scale) {
        if (!std::isfinite(scale)) return 1.0f;
        float clamped = std::clamp(scale, MIN_TIME_SCALE, MAX_TIME_SCALE);
        float logVal = std::log(clamped);
        float best = TIME_SCALES[0];
        float bestDist = std::abs(logVal - std::log(TIME_SCALES[0]));
        for (int i = 1; i < NUM_SCALES; ++i) {
            float d = std::abs(logVal - std::log(TIME_SCALES[i]));
            if (d < bestDist) {
                bestDist = d;
                best = TIME_SCALES[i];
            }
        }
        return best;
    }

    void setTimeScale(float scale) {
        if (!std::isfinite(scale)) return;
        float clamped = std::clamp(scale, MIN_TIME_SCALE, MAX_TIME_SCALE);
        if (std::abs(clamped - timeScale) > 1e-4f) {
            timeScale = clamped;
            resetSpeedMonitor();
        }
    }

    void stepDownTimeScale() {
        for (int i = NUM_SCALES - 1; i >= 0; --i) {
            if (TIME_SCALES[i] < timeScale - 1e-4f) {
                setTimeScale(TIME_SCALES[i]);
                return;
            }
        }
        setTimeScale(TIME_SCALES[0]);
    }

    void stepUpTimeScale() {
        for (int i = 0; i < NUM_SCALES; ++i) {
            if (TIME_SCALES[i] > timeScale + 1e-4f) {
                setTimeScale(TIME_SCALES[i]);
                return;
            }
        }
        setTimeScale(TIME_SCALES[NUM_SCALES - 1]);
    }

    // Повертає кількість кроків FIXED_DT за цей кадр
    int beginFrame(float frameDt) {
        if (paused) {
            accumulator = 0.0f;
            effectiveTimeScale = 0.0f;
            speedCapped = false;
            if (pendingSingleSteps > 0) {
                int steps = pendingSingleSteps;
                pendingSingleSteps = 0;
                simTime += static_cast<double>(steps) * static_cast<double>(FIXED_DT);
                return steps;
            }
            return 0;
        }

        pendingSingleSteps = 0;
        float clampedDt = std::clamp(frameDt, 0.0f, MAX_FRAME_DT);
        float scaledScale = std::clamp(timeScale, MIN_TIME_SCALE, MAX_TIME_SCALE);
        accumulator += clampedDt * scaledScale;

        int maxSteps = std::clamp(static_cast<int>(std::ceil(BASE_MAX_STEPS_PER_FRAME * scaledScale)),
                                  BASE_MAX_STEPS_PER_FRAME,
                                  MAX_STEPS_PER_FRAME_CAP);
        int steps = 0;
        // Допуск 1e-6 с проти накопичення похибки float
        while (accumulator + 1e-6f >= FIXED_DT && steps < maxSteps) {
            accumulator = std::max(0.0f, accumulator - FIXED_DT);
            ++steps;
        }

        bool hitCapThisFrame = (steps == maxSteps && accumulator >= FIXED_DT) || (frameDt > MAX_FRAME_DT + 1e-4f);
        if (steps == maxSteps && accumulator >= FIXED_DT) {
            accumulator = 0.0f;
        }

        double simDelta = static_cast<double>(steps) * static_cast<double>(FIXED_DT);
        simTime += simDelta;

        // Реальний множник часу за вікном ~0.25 с
        if (frameDt > 1e-6f) {
            measWallSec += static_cast<double>(frameDt);
            measSimSec += simDelta;
            if (hitCapThisFrame) {
                ++cappedFramesInWindow;
            }
            if (measWallSec >= 0.25) {
                effectiveTimeScale = static_cast<float>(measSimSec / measWallSec);
                speedCapped = (cappedFramesInWindow > 0) && (effectiveTimeScale < scaledScale * 0.92f);
                measWallSec = 0.0;
                measSimSec = 0.0;
                cappedFramesInWindow = 0;
            }
        }

        return steps;
    }

    // Скидає лише залишок кадру, simTime і paused лишаються
    void reset() {
        accumulator = 0.0f;
        pendingSingleSteps = 0;
        resetSpeedMonitor();
    }

    // Повне скидання таймера заїзду
    void resetClock() {
        accumulator = 0.0f;
        pendingSingleSteps = 0;
        simTime = 0.0;
        resetSpeedMonitor();
    }

    // Обнуляє лише годинник симуляції
    void resetSimTime() {
        simTime = 0.0;
    }

private:
    float accumulator = 0.0f;
    int pendingSingleSteps = 0;
    double measWallSec = 0.0;
    double measSimSec = 0.0;
    int cappedFramesInWindow = 0;

    void resetSpeedMonitor() {
        measWallSec = 0.0;
        measSimSec = 0.0;
        cappedFramesInWindow = 0;
        effectiveTimeScale = paused ? 0.0f : timeScale;
        speedCapped = false;
    }
};
