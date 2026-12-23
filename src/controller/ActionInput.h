#pragma once

// Опитування клавіатури через реєстр дій (ActionRegistry.h)
// Мишу й колесо тут не читаємо, жести мають свій код

#include "../config.h"
#include "../model/ActionRegistry.h"
#include <array>

class ActionInput {
public:
    // Раз на кадр перед обробкою вводу
    void beginFrame(GLFWwindow* window);

    // Клавішу дії натиснули в цьому кадрі (altKey теж перевіряємо)
    // Ctrl має збігатися точно, зайвий Shift чи Alt не заважає
    bool pressed(Action action) const;

    // Клавішу тримають (W A S D)
    bool held(Action action) const;

    // Те саме для вікон ImGui, стан клавіш беремо в нього
    // repeat = true: повтор, поки клавішу тримають
    static bool uiPressed(Action action, bool repeat = false);

    // Клавішу або кнопку миші тримають, потрібно для підсвітки в статус-барі
    static bool uiDown(Action action);

    // Дія з палітри команд: спрацює за кілька кадрів, коли поле пошуку відпустить клавіатуру
    static void trigger(Action action);

    // Дію попросили за назвою, а не клавішею
    static bool fired(Action action) { return action == firedAction; }

    // Фізична клавіша GLFW затиснута (без модифікаторів, розкладка не впливає)
    bool keyDown(Action action) const;

    // Поки відкрите pie-меню, відповідаємо лише за дії Pie та Esc
    static void setExclusive(bool active) { exclusive = active; }

    bool ctrlDown() const { return ctrl; }
    bool shiftDown() const { return shift; }
    bool altDown() const { return alt; }

private:
    static constexpr size_t KEY_COUNT = static_cast<size_t>(InputKey::Wheel) + 1;

    static Action queuedAction;  // дія з палітри (Action::Count = немає)
    static int queuedFrames;     // скільки кадрів чекає
    static Action firedAction;   // спрацьовує в цьому кадрі
    static bool exclusive;       // клавіатуру забрало pie-меню
    static bool blocked(Action action);

    bool bindingPressed(const ActionBinding& binding) const;
    bool modsMatch(const ActionBinding& binding, bool exactCtrl) const;

    std::array<bool, KEY_COUNT> down{};
    std::array<bool, KEY_COUNT> wasDown{};
    bool ctrl = false;
    bool shift = false;
    bool alt = false;
};
