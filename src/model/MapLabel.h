#pragma once

#include <glm/glm.hpp>
#include <string>

// текстовий підпис на карті, координати світу
struct MapLabel {
    glm::vec2 worldPos = glm::vec2(0.0f);
    std::string text;
    glm::vec4 color = glm::vec4(1.0f);
    // друге число праворуч від тексту іншим кольором (порожнє - немає)
    std::string suffix;
    glm::vec4 suffixColor = glm::vec4(1.0f);
};
