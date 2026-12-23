#include "ActionInput.h"
#include "imgui.h"
#include "imgui_internal.h"

namespace {

// Код GLFW для клавіші реєстру, -1 якщо це не клавіатура
int glfwKeyOf(InputKey key) {
    switch (key) {
        case InputKey::A: return GLFW_KEY_A;
        case InputKey::B: return GLFW_KEY_B;
        case InputKey::D: return GLFW_KEY_D;
        case InputKey::F: return GLFW_KEY_F;
        case InputKey::O: return GLFW_KEY_O;
        case InputKey::P: return GLFW_KEY_P;
        case InputKey::Q: return GLFW_KEY_Q;
        case InputKey::R: return GLFW_KEY_R;
        case InputKey::S: return GLFW_KEY_S;
        case InputKey::T: return GLFW_KEY_T;
        case InputKey::V: return GLFW_KEY_V;
        case InputKey::W: return GLFW_KEY_W;
        case InputKey::Y: return GLFW_KEY_Y;
        case InputKey::Z: return GLFW_KEY_Z;
        case InputKey::Space: return GLFW_KEY_SPACE;
        case InputKey::Enter: return GLFW_KEY_ENTER;
        case InputKey::Tab: return GLFW_KEY_TAB;
        case InputKey::Escape: return GLFW_KEY_ESCAPE;
        case InputKey::Delete: return GLFW_KEY_DELETE;
        case InputKey::Backspace: return GLFW_KEY_BACKSPACE;
        case InputKey::Home: return GLFW_KEY_HOME;
        case InputKey::Up: return GLFW_KEY_UP;
        case InputKey::Down: return GLFW_KEY_DOWN;
        case InputKey::F11: return GLFW_KEY_F11;
        case InputKey::Period: return GLFW_KEY_PERIOD;
        case InputKey::LeftBracket: return GLFW_KEY_LEFT_BRACKET;
        case InputKey::RightBracket: return GLFW_KEY_RIGHT_BRACKET;
        case InputKey::Backquote: return GLFW_KEY_GRAVE_ACCENT;
        case InputKey::None:
        case InputKey::MouseLeft:
        case InputKey::MouseRight:
        case InputKey::MouseMiddle:
        case InputKey::Wheel:
            break;
    }
    return -1;
}

// Те саме для ImGui
ImGuiKey imguiKeyOf(InputKey key) {
    switch (key) {
        case InputKey::A: return ImGuiKey_A;
        case InputKey::B: return ImGuiKey_B;
        case InputKey::D: return ImGuiKey_D;
        case InputKey::F: return ImGuiKey_F;
        case InputKey::O: return ImGuiKey_O;
        case InputKey::P: return ImGuiKey_P;
        case InputKey::Q: return ImGuiKey_Q;
        case InputKey::R: return ImGuiKey_R;
        case InputKey::S: return ImGuiKey_S;
        case InputKey::T: return ImGuiKey_T;
        case InputKey::V: return ImGuiKey_V;
        case InputKey::W: return ImGuiKey_W;
        case InputKey::Y: return ImGuiKey_Y;
        case InputKey::Z: return ImGuiKey_Z;
        case InputKey::Space: return ImGuiKey_Space;
        case InputKey::Enter: return ImGuiKey_Enter;
        case InputKey::Tab: return ImGuiKey_Tab;
        case InputKey::Escape: return ImGuiKey_Escape;
        case InputKey::Delete: return ImGuiKey_Delete;
        case InputKey::Backspace: return ImGuiKey_Backspace;
        case InputKey::Home: return ImGuiKey_Home;
        case InputKey::Up: return ImGuiKey_UpArrow;
        case InputKey::Down: return ImGuiKey_DownArrow;
        case InputKey::F11: return ImGuiKey_F11;
        case InputKey::Period: return ImGuiKey_Period;
        case InputKey::LeftBracket: return ImGuiKey_LeftBracket;
        case InputKey::RightBracket: return ImGuiKey_RightBracket;
        case InputKey::Backquote: return ImGuiKey_GraveAccent;
        case InputKey::None:
        case InputKey::MouseLeft:
        case InputKey::MouseRight:
        case InputKey::MouseMiddle:
        case InputKey::Wheel:
            break;
    }
    return ImGuiKey_None;
}

bool uiBindingPressed(const ActionBinding& binding, bool repeat) {
    const ImGuiKey key = imguiKeyOf(binding.key);
    if (key == ImGuiKey_None) return false;
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeyCtrl != ((binding.mods & ModCtrl) != 0)) return false;
    if ((binding.mods & ModShift) && !io.KeyShift) return false;
    if ((binding.mods & ModAlt) && !io.KeyAlt) return false;
    // Enter на цифровому блоці теж рахуємо
    if (binding.key == InputKey::Enter && ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, repeat)) return true;
    return ImGui::IsKeyPressed(key, repeat);
}

bool eitherDown(GLFWwindow* window, int left, int right) {
    return glfwGetKey(window, left) == GLFW_PRESS || glfwGetKey(window, right) == GLFW_PRESS;
}

} // namespace

Action ActionInput::queuedAction = Action::Count;
int ActionInput::queuedFrames = 0;
Action ActionInput::firedAction = Action::Count;
bool ActionInput::exclusive = false;

bool ActionInput::blocked(Action action) {
    if (!exclusive) return false;
    const ActionScope scope = actionInfo(action).scope;
    return scope != ActionScope::Pie && scope != ActionScope::Menus;
}

void ActionInput::trigger(Action action) {
    queuedAction = action;
    queuedFrames = 0;
}

void ActionInput::beginFrame(GLFWwindow* window) {
    // Дія з палітри команд живе один кадр
    firedAction = Action::Count;
    if (queuedAction != Action::Count) {
        // Чекаємо, поки поле пошуку відпустить клавіатуру (не довше 10 кадрів)
        ++queuedFrames;
        const ImGuiIO& io = ImGui::GetIO();
        if (queuedFrames >= 2 && ((!io.WantTextInput && !io.WantCaptureKeyboard) || queuedFrames > 10)) {
            firedAction = queuedAction;
            queuedAction = Action::Count;
        }
    }
    wasDown = down;
    for (size_t i = 0; i < KEY_COUNT; ++i) {
        const int code = glfwKeyOf(static_cast<InputKey>(i));
        down[i] = (code >= 0) && glfwGetKey(window, code) == GLFW_PRESS;
    }
    // Numpad Enter = Enter
    if (glfwGetKey(window, GLFW_KEY_KP_ENTER) == GLFW_PRESS) down[static_cast<size_t>(InputKey::Enter)] = true;
    ctrl = eitherDown(window, GLFW_KEY_LEFT_CONTROL, GLFW_KEY_RIGHT_CONTROL);
    shift = eitherDown(window, GLFW_KEY_LEFT_SHIFT, GLFW_KEY_RIGHT_SHIFT);
    alt = eitherDown(window, GLFW_KEY_LEFT_ALT, GLFW_KEY_RIGHT_ALT);

    // Забираємо Tab собі, інакше ImGui переходить ним між елементами вікна
    // У полі введення Tab лишається за ImGui
    if (ImGui::GetCurrentContext() != nullptr && !ImGui::GetIO().WantTextInput) {
        ImGui::SetKeyOwner(ImGuiKey_Tab, ImHashStr("##ActionInputTab"));
    }
}

bool ActionInput::modsMatch(const ActionBinding& binding, bool exactCtrl) const {
    const bool wantCtrl = (binding.mods & ModCtrl) != 0;
    if (exactCtrl ? (ctrl != wantCtrl) : (wantCtrl && !ctrl)) return false;
    if ((binding.mods & ModShift) && !shift) return false;
    if ((binding.mods & ModAlt) && !alt) return false;
    return true;
}

bool ActionInput::bindingPressed(const ActionBinding& binding) const {
    if (glfwKeyOf(binding.key) < 0) return false;
    const size_t i = static_cast<size_t>(binding.key);
    return down[i] && !wasDown[i] && modsMatch(binding, true);
}

bool ActionInput::pressed(Action action) const {
    if (action == firedAction) return true; // запит з палітри команд
    if (blocked(action)) return false;
    const ActionInfo& info = actionInfo(action);
    return bindingPressed(info.key) || bindingPressed(info.altKey);
}

bool ActionInput::keyDown(Action action) const {
    const ActionBinding& binding = actionInfo(action).key;
    if (glfwKeyOf(binding.key) < 0) return false;
    return down[static_cast<size_t>(binding.key)];
}

bool ActionInput::held(Action action) const {
    if (blocked(action)) return false;
    const ActionBinding& binding = actionInfo(action).key;
    if (glfwKeyOf(binding.key) < 0) return false;
    return down[static_cast<size_t>(binding.key)] && modsMatch(binding, false);
}

bool ActionInput::uiPressed(Action action, bool repeat) {
    if (action == firedAction) return true;
    if (blocked(action)) return false;
    const ActionInfo& info = actionInfo(action);
    return uiBindingPressed(info.key, repeat) || uiBindingPressed(info.altKey, repeat);
}

namespace {
bool uiBindingDown(const ActionBinding& binding) {
    if (binding.empty()) return false;
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeyCtrl != ((binding.mods & ModCtrl) != 0)) return false;
    if (io.KeyShift != ((binding.mods & ModShift) != 0)) return false;
    if (io.KeyAlt != ((binding.mods & ModAlt) != 0)) return false;
    switch (binding.key) {
        case InputKey::None: return binding.mods != ModNone; // лише модифікатор
        case InputKey::MouseLeft: return ImGui::IsMouseDown(ImGuiMouseButton_Left);
        case InputKey::MouseRight: return ImGui::IsMouseDown(ImGuiMouseButton_Right);
        case InputKey::MouseMiddle: return ImGui::IsMouseDown(ImGuiMouseButton_Middle);
        case InputKey::Wheel: return io.MouseWheel != 0.0f;
        default: break;
    }
    const ImGuiKey key = imguiKeyOf(binding.key);
    return key != ImGuiKey_None && ImGui::IsKeyDown(key);
}
} // namespace

bool ActionInput::uiDown(Action action) {
    const ActionInfo& info = actionInfo(action);
    return uiBindingDown(info.key) || uiBindingDown(info.altKey);
}
