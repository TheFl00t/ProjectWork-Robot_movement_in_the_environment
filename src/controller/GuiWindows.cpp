// Окремі вікна: Controls, Configure Debug Layers
#include "GuiManager.h"
#include "GuiManagerInternal.h"

using namespace GuiInternal;

void GuiManager::renderControlsHelpWindow() {
    if (!showControlsWindow) return;

    // усі клавіші й дії миші, групами
    ImGui::SetNextWindowSize(ImVec2(520.0f, 560.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Controls Cheat Sheet", &showControlsWindow)) {
        // список будується з реєстру дій (ActionRegistry.h)
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("The status bar shows the part of this list that works at the place under the cursor.");
        ImGui::PopTextWrapPos();
        for (int scopeIndex = 0; scopeIndex < static_cast<int>(ActionScope::Count); ++scopeIndex) {
            const ActionScope scope = static_cast<ActionScope>(scopeIndex);
            std::vector<KeyHint> rows;
            for (Action action : actionsInScope(scope)) {
                const ActionInfo& info = actionInfo(action);
                std::string text = std::string(info.name) + " - " + info.detail;
                if (!info.altKey.empty()) text += " Also: " + bindingKeyText(info.altKey) + ".";
                rows.push_back(KeyHint{ bindingKeyCaps(info.key), text });
            }
            if (rows.empty()) continue;
            if (!ImGui::CollapsingHeader(actionScopeName(scope), ImGuiTreeNodeFlags_DefaultOpen)) continue;
            HelpUi::keyTable((std::string("##keys") + std::to_string(scopeIndex)).c_str(), rows, 0.0f, 0.06f);
            ImGui::Spacing();
        }
    }
    ImGui::End();
}

// вікно Configure Debug Layers: ліворуч шари, праворуч вигляд вибраного
void GuiManager::renderDebugConfigWindow(Scene* scene) {
    if (!showDebugConfigWindow || !scene) return;

    if (focusDebugConfigNextFrame) {
        ImGui::SetNextWindowFocus();
        focusDebugConfigNextFrame = false;
    }
    centerNextWindowOnAppearing();
    ImGui::SetNextWindowSize(ImVec2(560.0f, 420.0f), ImGuiCond_FirstUseEver);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse;
    if (ImGui::Begin("Configure Debug Layers", &showDebugConfigWindow, flags)) {
        AutopilotDebugLayers& debug = scene->debugLayers;
        const std::array<DebugLayerRow, 8> layerRows = autopilotDebugRows(scene);
        const int rowCount = static_cast<int>(layerRows.size());
        debugConfigSelected = std::clamp(debugConfigSelected, 0, rowCount - 1);

        ImGui::PushTextWrapPos(0.0f);
        if (!debug.enabled) {
            ImGui::TextColored(UiTheme::ColorImportant, "The Debug group is hidden now (Layers -> Debug).");
        }
        ImGui::TextDisabled("Pick a layer on the left and change its look on the right. The layers are drawn on the map "
                            "while the autopilot is driving; pause (P) keeps the last step on screen.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();

        // під списками місце на два рядки: Label Size і кнопки
        const float footerHeight = 2.0f * ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;

        // --- Ліворуч: шари підгрупи ---
        if (ImGui::BeginChild("##DebugLayerList", ImVec2(210.0f, -footerHeight), ImGuiChildFlags_Borders)) {
            ImGui::TextColored(UiTheme::ColorAccent, "Autopilot calculations");
            // текст по центру висоти рядка
            ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
            for (int i = 0; i < rowCount; ++i) {
                const DebugLayerRow& row = layerRows[static_cast<size_t>(i)];
                ImGui::PushID(i);
                ImGui::Checkbox("##Visible", row.flag);
                HelpUi::itemTip(*row.flag ? "Hide Layer" : "Show Layer", row.label);
                ImGui::SameLine();
                if (ImGui::Selectable(row.label, debugConfigSelected == i, ImGuiSelectableFlags_None,
                                      ImVec2(0.0f, ImGui::GetFrameHeight()))) {
                    debugConfigSelected = i;
                }
                ImGui::PopID();
            }
            ImGui::PopStyleVar();
        }
        ImGui::EndChild();

        ImGui::SameLine();

        // --- Праворуч: вигляд вибраного шару ---
        if (ImGui::BeginChild("##DebugLayerLook", ImVec2(0.0f, -footerHeight), ImGuiChildFlags_Borders)) {
            const DebugLayerRow& row = layerRows[static_cast<size_t>(debugConfigSelected)];
            ImGui::TextColored(UiTheme::ColorAccent, "%s", row.label);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("%s", row.tooltip);
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
            debugLayerStyleSettings(row, debug.style.of(row.id));
        }
        ImGui::EndChild();

        // --- Спільне для всіх шарів ---
        layerSettingLabel("Label Size:");
        ImGui::SliderFloat("##DebugLabelScale", &debug.style.labelScale, 0.75f, 2.0f, "x%.2f");
        HelpUi::itemTip("Label Size", "Text size of all debug labels on the map.");

        if (ImGui::Button("Reset look to defaults")) {
            debug.style = AutopilotDebugStyle();
        }
        HelpUi::itemTip("Reset Look to Defaults", "Colours, line widths, line styles, point sizes and labels of all layers. The checkboxes are not changed.");
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 80.0f);
        if (ImGui::Button("Close", ImVec2(80.0f, 0.0f))) {
            showDebugConfigWindow = false;
        }
    }
    ImGui::End();
}
