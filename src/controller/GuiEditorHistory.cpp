// Undo / Redo редактора карти
#include "GuiManager.h"
#include "GuiManagerInternal.h"

using namespace GuiInternal;

// раз на кадр у Map Editor, до обробки інструментів і меню цього кадру
void GuiManager::updateEditorHistory(Scene* scene, MapEditor* editor, SessionContext& session) {
    if (!scene || !editor || !scene->getRobot() || !scene->getEnvironmentPointer()) return;
    ImGuiIO& io = ImGui::GetIO();

    if (editorHistoryScene != scene || editorHistoryResetRequest || editorHistory.empty()) {
        editorHistoryScene = scene;
        editorHistoryResetRequest = false;
        editorHistory.reset(EditorHistory::capture(*scene));
        // з чим порівнювати "карта збережена": невідомо, якщо карту вже змінено
        editorSavedMap = session.mapDirty ? std::string() : editorHistory.now()->map;
    }

    // посеред перетягування чи введення проміжні стани не записуємо
    const bool quiet = !ImGui::IsAnyMouseDown() && !ImGui::IsAnyItemActive();
    if (quiet) {
        const EditorSnapshot nowState = EditorHistory::capture(*scene);
        if (!session.mapDirty) editorSavedMap = nowState.map; // карта зараз така, як у файлі
        editorHistory.observe(nowState);

        // не в текстовому полі і не поверх відкритого меню
        // Redo першим: його друга клавіша - та сама Z із Shift
        int request = editorUndoRequest; // пункт меню Edit
        editorUndoRequest = 0;
        // Move to... пам'ятає об'єкти під курсором, тому історію не рухаємо
        if (movePick.active) request = 0;
        if (request == 0 && !io.WantTextInput && !popupAtFrameStart && !movePick.active) {
            if (ActionInput::uiPressed(Action::EditorRedo, true)) request = 1;
            else if (ActionInput::uiPressed(Action::EditorUndo, true)) request = -1;
        }

        if (request != 0) {
            const EditorSnapshot before = *editorHistory.now();
            const EditorSnapshot* target = (request < 0) ? editorHistory.undo() : editorHistory.redo();
            if (!target) {
                session.statusLog.info(request < 0 ? "Nothing to undo" : "Nothing to redo");
            } else {
                const bool mapChanges = (before.map != target->map);
                Environment* env = scene->getEnvironmentPointer();
                // карта перебудовується: вибір запам'ятовуємо за номером перешкоди,
                // сітки старих перешкод звільняємо (прив'язані до адреси об'єкта)
                const PileItem selected = editorSelectionItem(scene, editor);
                int selectedObstacle = -1;
                if (mapChanges) {
                    const auto& obstacles = env->getObstacles();
                    for (size_t i = 0; i < obstacles.size(); ++i) {
                        if (obstacles[i].get() == selected.entity && selected.kind == 3) selectedObstacle = static_cast<int>(i);
                        Renderer::getInstance()->freeEntityMesh(obstacles[i].get());
                    }
                    if (selected.kind == 3 && selected.entity != env) editor->setSelectedEntity(nullptr);
                    flashTarget = nullptr;
                }

                std::string error;
                if (!EditorHistory::restore(*scene, *target, &error)) {
                    // не мало б статися, історію починаємо з того, що є
                    session.statusLog.error("Undo failed: " + error);
                    editorHistory.reset(EditorHistory::capture(*scene));
                } else {
                    // та сама за номером перешкода / точка маршруту, якщо ще є
                    if (mapChanges && selectedObstacle >= 0 && selectedObstacle < static_cast<int>(env->getObstacles().size())) {
                        editor->setSelectedEntity(env->getObstacles()[static_cast<size_t>(selectedObstacle)].get());
                    }
                    if (!scene->mission.validIndex(scene->mission.selectedIndex)) scene->mission.selectedIndex = -1;
                    if (selected.kind == 0 && scene->mission.validIndex(selected.index)) scene->mission.selectedIndex = selected.index;
                    session.mapDirty = (target->map != editorSavedMap); // повернулись до збереженого стану - зірочки немає
                    const std::string what = (request < 0) ? EditorHistory::describe(*target, before) : EditorHistory::describe(before, *target);
                    session.statusLog.info(std::string(request < 0 ? "Undo: " : "Redo: ") + what);
                }
            }
        }
    }
    statusEditorCanUndo = editorHistory.canUndo();
    statusEditorCanRedo = editorHistory.canRedo();
}
