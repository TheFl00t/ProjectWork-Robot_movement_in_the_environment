#pragma once

// Які дії показати користувачу в цю мить. Статус-бар клавіш не знає, лише каже активні області
// Правила відбору:
// 1. Області від найвужчої до найширшої: клавішу, зайняту вужчою, ширша не показує
// 2. Дії однієї групи зливаються в один запис: [W][A][S][D] Drive
// 3. Порядок за важливістю (priority), далі миша перед клавішами, скасування (Esc) останнє
// 4. Із затиснутим модифікатором лишаються дії з ним (accent), сам він показується раз ліворуч
// 5. Недоступна дія лишається на місці з enabled = false
// 6. KeyHintMode: Essential - рівень Essential з найвужчої області + stateActions,
// All - усе, крім рівня Never, Off - нічого

#include "ActionRegistry.h"

#include <algorithm>
#include <string>
#include <vector>

// Налаштування Key hints (View -> Key Hints, settings.json -> ui.key_hints)
enum class KeyHintMode { Essential, All, Off };

inline const char* keyHintModeKey(KeyHintMode mode) {
    switch (mode) {
        case KeyHintMode::All: return "all";
        case KeyHintMode::Off: return "off";
        case KeyHintMode::Essential: break;
    }
    return "essential";
}

inline KeyHintMode keyHintModeFromKey(const std::string& key, KeyHintMode fallback = KeyHintMode::Essential) {
    if (key == "essential") return KeyHintMode::Essential;
    if (key == "all") return KeyHintMode::All;
    if (key == "off") return KeyHintMode::Off;
    return fallback;
}

struct ActionHintContext {
    std::vector<ActionScope> scopes; // активні області, найвужча перша
    std::string title;               // до чого належать підказки: "Waypoint #3", "Move to"
    unsigned heldMods = ModNone;     // модифікатори, які зараз тримають
    std::vector<Action> hidden;      // дії, яких у цій ситуації немає взагалі
    std::vector<Action> disabled;    // дії, які є, але зараз недоступні
    KeyHintMode mode = KeyHintMode::All; // скільки показувати (правило 6)
    // Дії тимчасового стану (скасування): з рядка не зникають
    std::vector<Action> stateActions;
};

struct ActionHint {
    std::vector<Action> actions;                 // одна дія або всі дії групи
    std::vector<std::vector<std::string>> keys;  // клавіші кожної дії, порожньо - лишився сам модифікатор
    std::vector<std::string> altKeys;            // друга клавіша тієї самої дії (Space / P)
    std::string name;                            // назва дії або групи
    int priority = 0;
    int scopeOrder = 0;                          // номер області в контексті (0 - найвужча)
    ActionGroup group = ActionGroup::None;
    bool enabled = true;
    bool accent = false;                         // дія з модифікатором, який зараз тримають
    HintLevel level = HintLevel::Extended;       // рівень із реєстру
    bool mouse = false;                          // жест мишею
    bool cancel = false;                         // скасування (Esc)
    bool pinned = false;                         // дія тимчасового стану
};

struct ActionHintLine {
    std::string title;
    std::vector<std::string> heldCaps; // затиснуті модифікатори: "Ctrl", "Shift", "Alt"
    std::vector<ActionHint> hints;
    int moreCount = 0;                 // скільки ще дій тут працює, але в Essential не показано
};

inline bool actionInList(const std::vector<Action>& list, Action action) {
    return std::find(list.begin(), list.end(), action) != list.end();
}

inline bool isMouseKey(InputKey key) {
    return key == InputKey::MouseLeft || key == InputKey::MouseRight || key == InputKey::MouseMiddle || key == InputKey::Wheel;
}

inline ActionHintLine buildActionHints(const ActionHintContext& ctx) {
    ActionHintLine line;
    if (ctx.mode == KeyHintMode::Off) return line; // правило 6: підказки вимкнено
    line.title = ctx.title;
    if (ctx.heldMods & ModCtrl) line.heldCaps.push_back("Ctrl");
    if (ctx.heldMods & ModShift) line.heldCaps.push_back("Shift");
    if (ctx.heldMods & ModAlt) line.heldCaps.push_back("Alt");

    std::vector<ActionBinding> taken; // клавіші, які вже зайняли вужчі області

    for (size_t scopeIndex = 0; scopeIndex < ctx.scopes.size(); ++scopeIndex) {
        std::vector<ActionBinding> takenHere;
        for (Action action : actionsInScope(ctx.scopes[scopeIndex])) {
            const ActionInfo& info = actionInfo(action);
            if (actionInList(ctx.hidden, action)) continue;
            if (std::find(taken.begin(), taken.end(), info.key) != taken.end()) continue; // правило 1
            takenHere.push_back(info.key);
            if (info.hint == HintLevel::Never) continue; // клавішу займає, але в рядку не пояснюємо

            // правило 4: усі затиснуті модифікатори є в клавіші дії (друга клавіша теж рахується)
            bool accent = false;
            ActionBinding shown = info.key;
            if (ctx.heldMods != ModNone) {
                if ((info.key.mods & ctx.heldMods) == ctx.heldMods) {
                    accent = true;
                } else if (!info.altKey.empty() && (info.altKey.mods & ctx.heldMods) == ctx.heldMods) {
                    accent = true;
                    shown = info.altKey;
                }
            }
            if (accent) shown.mods &= ~ctx.heldMods;
            const std::vector<std::string> caps = bindingKeyCaps(shown);
            const bool enabled = !actionInList(ctx.disabled, action);

            // правило 2: шукаємо вже початий запис тієї самої групи
            ActionHint* joined = nullptr;
            if (info.group != ActionGroup::None) {
                for (ActionHint& hint : line.hints) {
                    if (hint.group == info.group) joined = &hint;
                }
            }
            if (joined) {
                joined->actions.push_back(action);
                if (!caps.empty()) joined->keys.push_back(caps);
                joined->priority = std::min(joined->priority, info.priority);
                joined->enabled = joined->enabled || enabled;
                continue;
            }

            ActionHint hint;
            hint.actions.push_back(action);
            if (!caps.empty()) hint.keys.push_back(caps);
            hint.name = (info.group != ActionGroup::None) ? actionGroupName(info.group) : info.name;
            hint.priority = info.priority;
            hint.scopeOrder = static_cast<int>(scopeIndex);
            hint.group = info.group;
            hint.enabled = enabled;
            hint.accent = accent;
            hint.level = info.hint;
            hint.mouse = isMouseKey(shown.key);
            hint.cancel = info.key.key == InputKey::Escape;
            hint.pinned = actionInList(ctx.stateActions, action);
            // друга клавіша поруч, поки модифікатор не тримають: [Space] / [P] Pause
            if (ctx.heldMods == ModNone && !info.altKey.empty() && info.group == ActionGroup::None) {
                hint.altKeys = bindingKeyCaps(info.altKey);
            }
            line.hints.push_back(hint);
        }
        taken.insert(taken.end(), takenHere.begin(), takenHere.end());
    }

    // правило 4: поки тримають модифікатор, лишаються тільки дії з ним
    if (ctx.heldMods != ModNone) {
        line.hints.erase(std::remove_if(line.hints.begin(), line.hints.end(),
                                        [](const ActionHint& h) { return !h.accent; }), line.hints.end());
    }
    // правило 6, Essential: рівень Essential з найвужчої області та дії тимчасового стану
    // решту лише рахуємо (рядок покаже "+N")
    if (ctx.mode == KeyHintMode::Essential && ctx.heldMods == ModNone) {
        const size_t before = line.hints.size();
        line.hints.erase(std::remove_if(line.hints.begin(), line.hints.end(), [](const ActionHint& h) {
            return !(h.level == HintLevel::Essential && (h.scopeOrder == 0 || h.pinned));
        }), line.hints.end());
        line.moreCount = static_cast<int>(before - line.hints.size());
        if (line.hints.empty()) line.title.clear(); // назва місця без жодної підказки не потрібна
    }
    std::stable_sort(line.hints.begin(), line.hints.end(), [](const ActionHint& a, const ActionHint& b) {
        if (a.accent != b.accent) return a.accent;
        if (a.cancel != b.cancel) return b.cancel;                    // скасування останнє
        if (a.priority != b.priority) return a.priority < b.priority;
        if (a.mouse != b.mouse) return a.mouse;                       // миша перед клавішами
        return a.scopeOrder < b.scopeOrder;
    });
    return line;
}

// Клавіші одного запису текстом: "Shift+RMB", для групи "W A S D"
inline std::string actionHintKeysText(const ActionHint& hint) {
    std::string out;
    for (size_t i = 0; i < hint.keys.size(); ++i) {
        if (i > 0) out += " ";
        for (size_t k = 0; k < hint.keys[i].size(); ++k) out += (k > 0 ? "+" : "") + hint.keys[i][k];
    }
    if (!hint.altKeys.empty()) {
        out += " / ";
        for (size_t k = 0; k < hint.altKeys.size(); ++k) out += (k > 0 ? "+" : "") + hint.altKeys[k];
    }
    return out;
}

// Увесь рядок текстом: "Waypoint #3: LMB+Drag Move Point, Alt+LMB Point Window"
inline std::string actionHintLineText(const ActionHintLine& line) {
    std::string out;
    if (!line.title.empty()) out += line.title + ": ";
    for (const std::string& cap : line.heldCaps) out += cap + ": ";
    for (size_t i = 0; i < line.hints.size(); ++i) {
        if (i > 0) out += ", ";
        const std::string keys = actionHintKeysText(line.hints[i]);
        out += keys + (keys.empty() ? "" : " ") + line.hints[i].name;
    }
    return out;
}
