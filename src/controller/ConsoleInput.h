#pragma once

#include <algorithm>
#include <cctype>
#include <deque>
#include <string>
#include <vector>

// Введення з консолі: клавіші, інтерфейс термінала, рядок із курсором, фільтр
// Без Win32 і без виводу на екран, справжній термінал - ConsoleTerminal (Console.h)
namespace ConsoleInput {

enum class Key {
    None, Char, Enter, Escape, Backspace, Delete, Up, Down, Left, Right, Home, End, PageUp, PageDown, Tab,
    EndOfInput // клавіш більше не буде (введення закрите)
};

struct KeyPress {
    Key key = Key::None;
    std::string text; // для Key::Char - сама літера в UTF-8
};

// Те, що потрібно віджетам від термінала
class Terminal {
public:
    virtual ~Terminal() = default;
    virtual KeyPress readKey() = 0;                // чекає на клавішу
    virtual void write(const std::string& text) = 0;
    virtual int width() const = 0;                 // у знаках
    virtual int height() const = 0;                // у рядках
    virtual bool color() const = 0;
};

// Термінал із заданими наперед клавішами, вивід збирається в рядок
class ScriptedTerminal : public Terminal {
public:
    std::deque<KeyPress> keys;
    std::string output;
    int columns = 80;
    int lines = 30;
    bool colors = false;

    void press(Key key) { keys.push_back({ key, "" }); }
    // кожна літера тексту - окреме натискання (лише ASCII)
    void type(const std::string& text) {
        for (char c : text) keys.push_back({ Key::Char, std::string(1, c) });
    }

    KeyPress readKey() override {
        if (keys.empty()) return { Key::EndOfInput, "" };
        const KeyPress k = keys.front();
        keys.pop_front();
        return k;
    }
    void write(const std::string& text) override { output += text; }
    int width() const override { return columns; }
    int height() const override { return lines; }
    bool color() const override { return colors; }
};

// Кількість літер у тексті UTF-8 (байти-продовження 10xxxxxx не рахуються)
inline size_t letterCount(const std::string& text) {
    size_t n = 0;
    for (unsigned char c : text) {
        if ((c & 0xC0) != 0x80) ++n;
    }
    return n;
}

// Номер байта, з якого починається літера з номером index (index = кількість літер -> кінець тексту)
inline size_t letterOffset(const std::string& text, size_t index) {
    size_t n = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) {
            if (n == index) return i;
            ++n;
        }
    }
    return text.size();
}

// Рядок тексту з курсором
// Курсор рахується в літерах, а не в байтах (кирилиця - два байти на літеру)
struct LineEdit {
    std::string text;
    size_t cursor = 0;

    void set(const std::string& value) {
        text = value;
        cursor = letterCount(text);
    }

    // true - клавіша належала рядку
    bool handle(const KeyPress& k) {
        const size_t count = letterCount(text);
        switch (k.key) {
            case Key::Char: {
                text.insert(letterOffset(text, cursor), k.text);
                cursor += letterCount(k.text);
                return true;
            }
            case Key::Backspace:
                if (cursor > 0) {
                    const size_t from = letterOffset(text, cursor - 1), to = letterOffset(text, cursor);
                    text.erase(from, to - from);
                    --cursor;
                }
                return true;
            case Key::Delete:
                if (cursor < count) {
                    const size_t from = letterOffset(text, cursor), to = letterOffset(text, cursor + 1);
                    text.erase(from, to - from);
                }
                return true;
            case Key::Left:  if (cursor > 0) --cursor; return true;
            case Key::Right: if (cursor < count) ++cursor; return true;
            case Key::Home:  cursor = 0; return true;
            case Key::End:   cursor = count; return true;
            default: return false;
        }
    }
};

inline std::string lowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Фільтр списку: лишаються рядки, де є кожне слово запиту (без урахування регістру)
// texts[i] - усе, за чим шукають у рядку i. Порядок рядків не змінюється
inline std::vector<int> filterRows(const std::vector<std::string>& texts, const std::string& query) {
    std::vector<std::string> words;
    std::string word;
    for (char c : lowerAscii(query)) {
        if (c == ' ') {
            if (!word.empty()) words.push_back(word);
            word.clear();
        } else {
            word += c;
        }
    }
    if (!word.empty()) words.push_back(word);

    std::vector<int> kept;
    for (size_t i = 0; i < texts.size(); ++i) {
        const std::string hay = lowerAscii(texts[i]);
        bool all = true;
        for (const std::string& w : words) {
            if (hay.find(w) == std::string::npos) { all = false; break; }
        }
        if (all) kept.push_back(static_cast<int>(i));
    }
    return kept;
}

// Список команд рядка сесії: відкритий, поки текст починається з "/" і не має пробілу
// Спершу команди, що починаються з набраного, потім ті, де воно всередині
struct CommandMatches {
    bool open = false;
    std::vector<int> rows;
};
inline CommandMatches matchCommands(const std::vector<std::string>& names, const std::string& typed) {
    CommandMatches m;
    if (typed.empty() || typed[0] != '/' || typed.find(' ') != std::string::npos) return m;
    m.open = true;
    const std::string query = lowerAscii(typed.substr(1));
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t i = 0; i < names.size(); ++i) {
            const size_t at = lowerAscii(names[i]).find(query);
            const bool prefix = (at == 0);
            if (at == std::string::npos || prefix != (pass == 0)) continue;
            m.rows.push_back(static_cast<int>(i));
        }
    }
    return m;
}

// Який рядок списку показати першим, щоб вибраний був видимий
// Вікно зсувається, лише коли вибраний рядок виходить за його межі
inline int listWindowStart(int selected, int count, int rows, int start) {
    if (rows <= 0 || count <= rows) return 0;
    if (selected < start) start = selected;
    if (selected >= start + rows) start = selected - rows + 1;
    return std::clamp(start, 0, count - rows);
}

} // namespace ConsoleInput
