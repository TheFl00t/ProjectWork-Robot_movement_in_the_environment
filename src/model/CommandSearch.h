#pragma once

// Пошук команди за назвою для палітри. Сам список і виконання - у GuiPalette.cpp
// Запит "розділ: текст": частина перед двокрапкою вибирає розділи, решта шукається в них

#include "ActionHints.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

struct CommandEntry {
    std::string id;        // сталий ключ команди ("action.ResetRun", "map:maps/maze.json"), для списку недавніх
    std::string category;  // розділ: "Simulation", "View", "Map"...
    std::string name;      // назва команди або файлу
    std::string detail;    // одне речення, що вона робить
    std::string keyText;   // клавіша ("Ctrl+R") або порожньо
    std::string stateText; // стан перемикача ("on" / "off") або порожньо
    bool enabled = true;   // false - зараз недоступна
};

// Ключ команди без клавіші (пункт меню): однаковий у палітрі й у pie-меню
inline std::string menuCommandId(const std::string& category, const std::string& name) {
    return "cmd." + category + "." + name;
}

inline bool commandStateOn(const std::string& stateText) {
    return stateText == "on" || stateText == "shown" || stateText == "current";
}

inline std::string commandLower(const std::string& text) {
    std::string out = text;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

inline bool commandWordChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0;
}

inline void commandMark(std::vector<bool>* mask, size_t from, size_t count = 1) {
    if (!mask) return;
    for (size_t i = from; i < from + count && i < mask->size(); ++i) (*mask)[i] = true;
}

// Оцінка слова запиту проти назви (обидва малими літерами), -1 - не підходить
// mask - які літери назви збіглися (для підсвітки)
inline int commandNameScore(const std::string& name, const std::string& token, std::vector<bool>* mask = nullptr) {
    if (token.empty()) return 0;
    if (name.compare(0, token.size(), token) == 0) {
        commandMark(mask, 0, token.size());
        return 100; // назва починається зі слова запиту
    }
    for (size_t pos = name.find(token); pos != std::string::npos; pos = name.find(token, pos + 1)) {
        if (pos > 0 && !commandWordChar(name[pos - 1])) { // початок слова
            commandMark(mask, pos, token.size());
            return 80;
        }
    }
    if (token.size() >= 2) {
        std::string initials;      // перші літери слів: "reset run" -> "rr"
        std::vector<size_t> where; // де ці літери стоять у назві
        for (size_t i = 0; i < name.size(); ++i) {
            if (commandWordChar(name[i]) && (i == 0 || !commandWordChar(name[i - 1]))) {
                initials += name[i];
                where.push_back(i);
            }
        }
        if (initials.compare(0, token.size(), token) == 0) {
            for (size_t i = 0; i < token.size(); ++i) commandMark(mask, where[i]);
            return 70; // перші літери слів
        }
    }
    const size_t inside = name.find(token);
    if (inside != std::string::npos) {
        commandMark(mask, inside, token.size());
        return 60; // всередині назви
    }
    if (token.size() >= 2) {
        std::vector<size_t> where; // літери запиту в тому самому порядку
        for (size_t i = 0; i < name.size() && where.size() < token.size(); ++i) {
            if (name[i] == token[where.size()]) where.push_back(i);
        }
        if (where.size() == token.size()) {
            for (size_t pos : where) commandMark(mask, pos);
            return 30; // літери в тому ж порядку
        }
    }
    return -1;
}

// Оцінка розділу проти тексту перед двокрапкою, -1 - розділ не зачеплено
// Спершу правила назви (30..100), далі помилка набору: найдовша спільна підпослідовність,
// потрібно щонайменше 3/4 літер запиту і не менше двох. Оцінка = кількість цих літер
inline int commandCategoryScore(const std::string& category, const std::string& prefix, std::vector<bool>* mask = nullptr) {
    const int exact = commandNameScore(category, prefix, mask);
    if (exact >= 0) return exact;
    const size_t n = prefix.size();
    const size_t m = category.size();
    // len[i][j] - спільна підпослідовність перших i літер запиту і перших j літер розділу
    std::vector<std::vector<int>> len(n + 1, std::vector<int>(m + 1, 0));
    for (size_t i = 1; i <= n; ++i) {
        for (size_t j = 1; j <= m; ++j) {
            len[i][j] = prefix[i - 1] == category[j - 1] ? len[i - 1][j - 1] + 1 : std::max(len[i - 1][j], len[i][j - 1]);
        }
    }
    const int common = len[n][m];
    if (common < 2 || common * 4 < static_cast<int>(n) * 3) return -1;
    // які літери розділу збіглися: ідемо таблицею назад
    for (size_t i = n, j = m; i > 0 && j > 0;) {
        if (prefix[i - 1] == category[j - 1] && len[i][j] == len[i - 1][j - 1] + 1) {
            commandMark(mask, j - 1);
            --i;
            --j;
        } else if (len[i - 1][j] >= len[i][j - 1]) {
            --i;
        } else {
            --j;
        }
    }
    return std::min(common, 29); // точний збіг (від 30) завжди вище
}

// Як запит підійшов до команди
struct CommandMatch {
    int score = -1;                 // оцінка тексту запиту, -1 - команда не підходить
    int categoryScore = 0;          // оцінка розділу для "розділ: текст", 0 - запит без двокрапки
    std::vector<bool> nameMask;     // які літери назви збіглися (для підсвітки)
    std::vector<bool> categoryMask; // те саме для назви розділу
};

inline CommandMatch matchCommand(const std::string& query, const CommandEntry& entry) {
    CommandMatch match;
    const std::string name = commandLower(entry.name);
    const std::string category = commandLower(entry.category);
    const std::string detail = commandLower(entry.detail);
    match.nameMask.assign(name.size(), false);
    match.categoryMask.assign(category.size(), false);
    std::string q = commandLower(query);

    // "розділ: текст": частина перед першою двокрапкою вибирає розділ
    bool sectionChosen = false; // текст після двокрапки в назві розділу не шукаємо
    const size_t colon = q.find(':');
    if (colon != std::string::npos) {
        std::string prefix = q.substr(0, colon);
        while (!prefix.empty() && prefix.back() == ' ') prefix.pop_back();
        while (!prefix.empty() && prefix.front() == ' ') prefix.erase(prefix.begin());
        q = q.substr(colon + 1);
        if (!prefix.empty()) {
            match.categoryScore = commandCategoryScore(category, prefix, &match.categoryMask);
            if (match.categoryScore < 0) return match; // команда з іншого розділу
            sectionChosen = true;
        }
    }

    int total = 0;
    size_t pos = 0;
    while (pos < q.size()) {
        while (pos < q.size() && q[pos] == ' ') ++pos;
        size_t end = pos;
        while (end < q.size() && q[end] != ' ') ++end;
        if (end == pos) break;
        const std::string token = q.substr(pos, end - pos);
        pos = end;
        int best = commandNameScore(name, token, &match.nameMask);
        if (best < 0 && !sectionChosen) {
            const size_t inCategory = category.find(token);
            if (inCategory != std::string::npos) {
                commandMark(&match.categoryMask, inCategory, token.size());
                best = 25; // є в назві розділу
            }
        }
        if (best < 0 && detail.find(token) != std::string::npos) best = 15; // є в описі команди
        if (best < 0) return match; // це слово не знайшлося ніде
        total += best;
    }
    match.score = total;
    return match;
}

// Номери команд у порядку показу. Порожній запит: спершу недавні, далі решта
// Із запитом: за оцінкою розділу, потім за оцінкою тексту, за рівних - порядок списку
inline std::vector<size_t> rankCommands(const std::vector<CommandEntry>& entries, const std::string& query,
                                        const std::vector<std::string>& recent) {
    std::vector<size_t> order;
    bool blank = true;
    for (char c : query) blank = blank && (c == ' ' || c == ':');
    if (blank) {
        std::vector<bool> taken(entries.size(), false);
        for (const std::string& id : recent) {
            for (size_t i = 0; i < entries.size(); ++i) {
                if (!taken[i] && entries[i].id == id) {
                    order.push_back(i);
                    taken[i] = true;
                }
            }
        }
        for (size_t i = 0; i < entries.size(); ++i) {
            if (!taken[i]) order.push_back(i);
        }
        return order;
    }
    std::vector<int> scores(entries.size(), -1);
    std::vector<int> sections(entries.size(), 0);
    for (size_t i = 0; i < entries.size(); ++i) {
        const CommandMatch match = matchCommand(query, entries[i]);
        scores[i] = match.score;
        sections[i] = match.categoryScore;
        if (scores[i] >= 0) order.push_back(i);
    }
    std::stable_sort(order.begin(), order.end(), [&scores, &sections](size_t a, size_t b) {
        if (sections[a] != sections[b]) return sections[a] > sections[b];
        return scores[a] > scores[b];
    });
    return order;
}

// Виконана команда стає першою в недавніх, список не довший за limit
inline void rememberCommand(std::vector<std::string>& recent, const std::string& id, size_t limit = 8) {
    recent.erase(std::remove(recent.begin(), recent.end(), id), recent.end());
    recent.insert(recent.begin(), id);
    if (recent.size() > limit) recent.resize(limit);
}

// ---------- Дії реєстру в палітрі ----------

// Розділ, під яким дія реєстру стоїть у палітрі
inline const char* paletteCategory(ActionScope scope) {
    switch (scope) {
        case ActionScope::Global: return "General";
        case ActionScope::MapView: return "View";
        case ActionScope::Editor: return "Map Editor";
        case ActionScope::Experiments: return "Experiments";
        default: break;
    }
    return "Simulation";
}

// З палітри виконується лише одне натискання клавіші: не жест мишею і не утримання
// Сама палітра і дії рівня Never теж ні
inline bool actionRunsFromPalette(const ActionInfo& info) {
    if (info.id == Action::CommandPalette) return false;
    if (info.hint == HintLevel::Never) return false;
    if (info.key.gesture != InputGesture::Press) return false;
    return info.key.key != InputKey::None && !isMouseKey(info.key.key);
}

struct RegistryCommand {
    Action action = Action::Count;
    CommandEntry entry;
};

// Дії реєстру, що працюють у місці ctx (ті самі області, що й у статус-барі)
inline std::vector<RegistryCommand> registryCommands(ActionHintContext ctx) {
    ctx.mode = KeyHintMode::All;
    ctx.heldMods = ModNone;
    std::vector<RegistryCommand> out;
    for (const ActionHint& hint : buildActionHints(ctx).hints) {
        for (Action action : hint.actions) {
            const ActionInfo& info = actionInfo(action);
            if (!actionRunsFromPalette(info)) continue;
            RegistryCommand cmd;
            cmd.action = action;
            cmd.entry.id = std::string("action.") + info.name;
            cmd.entry.category = paletteCategory(info.scope);
            cmd.entry.name = info.name;
            cmd.entry.detail = info.detail;
            cmd.entry.keyText = actionKeyText(action);
            cmd.entry.enabled = !actionInList(ctx.disabled, action);
            out.push_back(cmd);
        }
    }
    return out;
}

// ---------- Місце палітри у вікні програми ----------

// Top - під рядком меню, Center - посередині вікна
enum class PalettePlace { Top, Center };

inline const char* palettePlaceKey(PalettePlace place) {
    return place == PalettePlace::Center ? "center" : "top";
}

// Невідомий текст дає запасне значення
inline PalettePlace palettePlaceFromKey(const std::string& key, PalettePlace fallback = PalettePlace::Top) {
    if (key == "top") return PalettePlace::Top;
    if (key == "center") return PalettePlace::Center;
    return fallback;
}

// Для Center рахуємо від повної висоти: інакше поле пошуку стрибає, коли список коротшає
// topLimit - вище ставити не можна (рядок меню)
inline float palettePopupTop(PalettePlace place, float windowHeight, float topLimit, float fullHeight) {
    if (place == PalettePlace::Top) return topLimit;
    return std::max(topLimit, (windowHeight - fullHeight) * 0.5f);
}
