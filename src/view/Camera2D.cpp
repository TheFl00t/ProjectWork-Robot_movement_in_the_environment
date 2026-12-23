#include "Camera2D.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

void Camera2D::setViewport(const Rect2D& vp) {
    Rect2D nextVp;
    nextVp.x = std::isfinite(vp.x) ? vp.x : 0.0f;
    nextVp.y = std::isfinite(vp.y) ? vp.y : 0.0f;
    nextVp.w = (std::isfinite(vp.w) && vp.w > 0.0f) ? vp.w : 0.0f;
    nextVp.h = (std::isfinite(vp.h) && vp.h > 0.0f) ? vp.h : 0.0f;

    viewport = nextVp;

    if (nextVp.w > 0.0f && nextVp.h > 0.0f) {
        glm::vec2 newScreenCenter = screenCenter();
        if (lockViewOnLayoutChange && hasLastValidScreenCenter) {
            float safeZoom = (std::isfinite(zoom) && zoom > 1e-6f) ? zoom : 1.0f;
            // Зсуваємо центр так, щоб карта на екрані лишилась на місці
            center += (newScreenCenter - lastValidScreenCenter) / safeZoom;
        }
        lastValidScreenCenter = newScreenCenter;
        hasLastValidScreenCenter = true;
    }
}

void Camera2D::setZoom(float newZoom) {
    if (!std::isfinite(newZoom)) return;
    zoom = std::clamp(newZoom, MIN_ZOOM, MAX_ZOOM);
}

glm::vec2 Camera2D::screenCenter() const {
    return glm::vec2(viewport.x + viewport.w * 0.5f, viewport.y + viewport.h * 0.5f);
}

glm::vec2 Camera2D::worldToScreen(const glm::vec2& worldPoint) const {
    float safeZoom = (std::isfinite(zoom) && zoom > 1e-6f) ? zoom : 1.0f;
    // screen = screenCenter + (world - center) * zoom
    return screenCenter() + (worldPoint - center) * safeZoom;
}

glm::vec2 Camera2D::screenToWorld(const glm::vec2& screenPoint) const {
    float safeZoom = (std::isfinite(zoom) && zoom > 1e-6f) ? zoom : 1.0f;
    // world = center + (screen - screenCenter) / zoom
    return center + (screenPoint - screenCenter()) / safeZoom;
}

glm::mat4 Camera2D::getProjection() const {
    // Захист від ділення на нуль при згорнутому вікні (viewport 0x0)
    if (viewport.w <= 0.0f || viewport.h <= 0.0f || !std::isfinite(zoom) || zoom <= 1e-6f) {
        return glm::mat4(1.0f);
    }

    float halfW = (viewport.w * 0.5f) / zoom;
    float halfH = (viewport.h * 0.5f) / zoom;

    float left   = center.x - halfW;
    float right  = center.x + halfW;
    float top    = center.y - halfH;
    float bottom = center.y + halfH;

    return glm::ortho(left, right, bottom, top, -1.0f, 1.0f);
}

void Camera2D::zoomAt(const glm::vec2& screenPoint, float factor) {
    if (!std::isfinite(factor) || factor <= 0.0f) return;

    // Запам'ятовуємо світову точку під курсором до зміни масштабу
    glm::vec2 worldUnderCursor = screenToWorld(screenPoint);
    zoom = std::clamp(zoom * factor, MIN_ZOOM, MAX_ZOOM);

    // Новий центр підбираємо так, щоб worldToScreen(worldUnderCursor) == screenPoint
    center = worldUnderCursor - (screenPoint - screenCenter()) / zoom;
}

void Camera2D::pan(const glm::vec2& screenDelta) {
    if (!std::isfinite(screenDelta.x) || !std::isfinite(screenDelta.y)) return;
    float safeZoom = (std::isfinite(zoom) && zoom > 1e-6f) ? zoom : 1.0f;
    center -= screenDelta / safeZoom;
}

void Camera2D::fit(const Rect2D& worldRect, float margin) {
    if (worldRect.w > 0.0f && worldRect.h > 0.0f &&
        std::isfinite(worldRect.x) && std::isfinite(worldRect.y) &&
        std::isfinite(worldRect.w) && std::isfinite(worldRect.h)) {
        center = glm::vec2(worldRect.x + worldRect.w * 0.5f, worldRect.y + worldRect.h * 0.5f);
    } else {
        return;
    }

    if (viewport.w <= 0.0f || viewport.h <= 0.0f) {
        return;
    }

    float safeMargin = std::isfinite(margin) ? std::max(0.0f, margin) : 0.0f;
    safeMargin = std::min(safeMargin, 0.4f * std::min(viewport.w, viewport.h));

    float availW = std::max(1.0f, viewport.w - 2.0f * safeMargin);
    float availH = std::max(1.0f, viewport.h - 2.0f * safeMargin);

    float zoomX = availW / worldRect.w;
    float zoomY = availH / worldRect.h;
    zoom = std::clamp(std::min(zoomX, zoomY), MIN_ZOOM, MAX_ZOOM);
}

void Camera2D::centerOn(const glm::vec2& worldPoint) {
    if (!std::isfinite(worldPoint.x) || !std::isfinite(worldPoint.y)) return;
    center = worldPoint;
}
