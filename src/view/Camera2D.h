#pragma once

#include <glm/glm.hpp>

// Прямокутник: лівий верхній кут + розміри, вісь Y вниз
#include <algorithm>

struct Rect2D {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};

// 2D-камера: перетворення між світом і екраном, без OpenGL
class Camera2D {
public:
    static constexpr float MIN_ZOOM = 0.2f;
    static constexpr float MAX_ZOOM = 8.0f;

    glm::vec2 center{ 512.0f, 384.0f };              // Центр камери у світі
    float zoom = 1.0f;                               // Екранних пікселів на 1 світову одиницю
    Rect2D viewport{ 0.0f, 0.0f, 1024.0f, 768.0f };  // Область перегляду на екрані
    bool followRobot = false;
    bool lockViewOnLayoutChange = false;             // Карта не зсувається на екрані при зміні viewport

    void setViewport(const Rect2D& vp);
    void setZoom(float newZoom);

    glm::vec2 screenCenter() const;

    // Перетворення координат між світом і екраном
    glm::vec2 worldToScreen(const glm::vec2& worldPoint) const;
    glm::vec2 screenToWorld(const glm::vec2& screenPoint) const;

    // Ортографічна проєкція видимої області (вісь Y вниз)
    glm::mat4 getProjection() const;

    // Масштаб навколо курсора (точка під курсором лишається на місці)
    void zoomAt(const glm::vec2& screenPoint, float factor);

    void pan(const glm::vec2& screenDelta);

    // Вписуємо прямокутник світу у viewport з відступом margin (пікселі)
    void fit(const Rect2D& worldRect, float margin = 24.0f);

    void centerOn(const glm::vec2& worldPoint);

private:
    // Останній коректний центр viewport для Lock View (переживає згортання 0x0)
    glm::vec2 lastValidScreenCenter{ 512.0f, 384.0f };
    bool hasLastValidScreenCenter = true;
};

// Прямокутник для "показати вибране": межі об'єкта з запасом x1.6
// Сторона не менша за minSide, бо точка маршруту чи спавн не мають розміру
inline Rect2D frameRectAround(const glm::vec2& minBounds, const glm::vec2& maxBounds, float minSide = 240.0f) {
    const glm::vec2 center = (minBounds + maxBounds) * 0.5f;
    const float w = std::max((maxBounds.x - minBounds.x) * 1.6f, minSide);
    const float h = std::max((maxBounds.y - minBounds.y) * 1.6f, minSide);
    return Rect2D{ center.x - w * 0.5f, center.y - h * 0.5f, w, h };
}
