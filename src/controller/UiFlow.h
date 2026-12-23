#pragma once

#include "imgui.h"

// Розкладка в рядок із перенесенням, щоб у вузькому вікні нічого не обрізалось
namespace UiFlow {
    // Ширина тексту без частини після "##"
    inline float textWidth(const char* label) { return ImGui::CalcTextSize(label, nullptr, true).x; }
    inline float buttonWidth(const char* label) { return textWidth(label) + ImGui::GetStyle().FramePadding.x * 2.0f; }
    inline float checkWidth(const char* label) {
        return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + textWidth(label);
    }
    // Викликати після елемента: SameLine і true, якщо наступний (nextWidth) вміщається
    // курсор уже на новому рядку, тому правий край = курсор + вільна ширина
    inline bool sameLine(float nextWidth, float spacing = -1.0f) {
        const float gap = (spacing < 0.0f) ? ImGui::GetStyle().ItemSpacing.x : spacing;
        const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        if (ImGui::GetItemRectMax().x + gap + nextWidth > right) return false;
        ImGui::SameLine(0.0f, gap);
        return true;
    }
}
