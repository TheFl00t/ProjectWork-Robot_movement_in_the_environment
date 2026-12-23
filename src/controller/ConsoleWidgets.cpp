#include "ConsoleWidgets.h"
#include "ConsoleText.h"

#include <algorithm>

using namespace ConsoleInput;
using ConsoleText::paint;
namespace Style = ConsoleText::Style;

namespace ConsoleWidgets {

namespace {
// послідовності VT: ESC [ n A - вгору на n рядків, ESC [ n G - у стовпчик n (від 1),
// ESC [ J - стерти від курсора до кінця екрана, ESC [ ?25 h / l - показати / сховати курсор
std::string cursorUpCode(int n) { return n > 0 ? "\x1b[" + std::to_string(n) + "A" : ""; }
std::string cursorDownCode(int n) { return n > 0 ? "\x1b[" + std::to_string(n) + "B" : ""; }
const char* const SHOW_CURSOR = "\x1b[?25h";
const char* const HIDE_CURSOR = "\x1b[?25l";
} // namespace

void Frame::draw(const std::vector<std::string>& body, int cursorLine, int cursorColumn) {
    std::string out;
    // спершу в кінець ділянки (курсор міг стояти в рядку введення), потім на її початок
    out += cursorDownCode(cursorUp);
    out += cursorUpCode(drawn);
    out += "\r\x1b[J";

    // рядок не довший за вікно: інакше термінал перенесе його, і рахунок рядків зіб'ється
    const size_t width = static_cast<size_t>(std::max(10, terminal.width() - 1));
    int count = 0;
    for (const std::string& line : head) { out += ConsoleText::fitPainted(line, width) + "\n"; ++count; }
    for (const std::string& line : body) { out += ConsoleText::fitPainted(line, width) + "\n"; ++count; }
    drawn = count;

    if (cursorLine >= 0 && cursorLine < static_cast<int>(body.size())) {
        cursorUp = static_cast<int>(body.size()) - cursorLine;
        out += cursorUpCode(cursorUp) + "\x1b[" + std::to_string(cursorColumn + 1) + "G" + SHOW_CURSOR;
    } else {
        cursorUp = 0;
        out += HIDE_CURSOR;
    }
    terminal.write(out);
}

void Frame::close() {
    draw({});
    terminal.write(SHOW_CURSOR);
    drawn = 0; // ці рядки лишаються на екрані, наступний draw почне нижче
}

int Frame::listRows() const {
    // заголовок, рядок "ще N нижче", підказка клавіш і запас в один рядок
    const int free = terminal.height() - static_cast<int>(head.size()) - 5;
    return std::clamp(free, 3, 10);
}

Outcome chooseRow(Frame& frame, const std::string& title, const std::vector<Row>& rows, int& selected) {
    const bool color = frame.terminal.color();
    std::vector<std::string> searchTexts;
    for (const Row& r : rows) searchTexts.push_back(r.label + " " + r.note);

    std::string filter;
    std::vector<int> shown = filterRows(searchTexts, filter);
    // позиція у відфільтрованому списку
    int position = 0;
    for (size_t i = 0; i < shown.size(); ++i) {
        if (shown[i] == selected) position = static_cast<int>(i);
    }
    int start = 0;

    for (;;) {
        const int visible = frame.listRows();
        const int count = static_cast<int>(shown.size());
        position = std::clamp(position, 0, std::max(0, count - 1));
        start = listWindowStart(position, count, visible, start);

        std::vector<std::string> body;
        std::string top = paint(title, Style::Bold, color);
        if (!filter.empty()) top += paint("   filter: ", Style::Dim, color) + filter;
        body.push_back(top);

        if (count == 0) {
            body.push_back(paint("    nothing matches", Style::Dim, color));
        } else {
            const int end = std::min(count, start + visible);
            size_t labelWidth = 0;
            for (int i = start; i < end; ++i) labelWidth = std::max(labelWidth, ConsoleText::displayWidth(rows[shown[i]].label));
            for (int i = start; i < end; ++i) {
                const Row& r = rows[shown[i]];
                const bool current = (i == position);
                // номери 1-9 лише без фільтра (з фільтром цифра - частина тексту)
                const int number = i - start + 1;
                std::string prefix = current ? "> " : "  ";
                prefix += (filter.empty() && number <= 9) ? std::to_string(number) + ". " : "   ";
                std::string line = paint(prefix, current ? Style::Cyan : Style::Dim, color)
                                 + paint(r.label, current ? Style::Bold : "0", color);
                if (!r.note.empty()) {
                    line += std::string(labelWidth - ConsoleText::displayWidth(r.label) + 2, ' ') + paint(r.note, Style::Dim, color);
                }
                body.push_back(line);
            }
            if (end < count || start > 0) {
                body.push_back(paint("    " + std::to_string(position + 1) + " of " + std::to_string(count), Style::Dim, color));
            }
        }
        body.push_back(paint("  Up/Down move   Enter choose   type to filter   Esc back", Style::Dim, color));
        frame.draw(body);

        const KeyPress k = frame.terminal.readKey();
        switch (k.key) {
            case Key::EndOfInput: return Outcome::Closed;
            case Key::Escape:
                if (filter.empty()) return Outcome::Back;
                filter.clear(); // перший Esc прибирає фільтр, другий - крок назад
                shown = filterRows(searchTexts, filter);
                position = 0;
                break;
            case Key::Enter:
                if (count == 0) break;
                selected = shown[position];
                return Outcome::Done;
            case Key::Up:       --position; break;
            case Key::Down:     ++position; break;
            case Key::PageUp:   position -= visible; break;
            case Key::PageDown: position += visible; break;
            case Key::Home:     position = 0; break;
            case Key::End:      position = count - 1; break;
            case Key::Backspace:
                if (!filter.empty()) {
                    filter.erase(letterOffset(filter, letterCount(filter) - 1));
                    shown = filterRows(searchTexts, filter);
                    position = 0;
                }
                break;
            case Key::Char: {
                if (filter.empty() && k.text.size() == 1 && k.text[0] >= '1' && k.text[0] <= '9') {
                    const int wanted = start + (k.text[0] - '1');
                    if (wanted < count) {
                        selected = shown[wanted];
                        return Outcome::Done;
                    }
                    break;
                }
                if (filter.empty() && k.text == " ") break;
                filter += k.text;
                shown = filterRows(searchTexts, filter);
                position = 0;
                break;
            }
            default: break;
        }
    }
}

Outcome askLine(Frame& frame, const std::string& title, std::string& text,
                const std::function<std::string(const std::string&)>& check, const std::string& hint) {
    const bool color = frame.terminal.color();
    LineEdit edit;
    edit.set(text);
    std::string error;

    for (;;) {
        std::vector<std::string> body;
        body.push_back(paint(title, Style::Bold, color));
        body.push_back(paint("> ", Style::Cyan, color) + edit.text);
        if (!error.empty()) body.push_back("  " + paint(error, Style::Red, color));
        else if (!hint.empty()) body.push_back(paint("  " + hint, Style::Dim, color));
        body.push_back(paint("  Enter accept   Esc back", Style::Dim, color));
        frame.draw(body, 1, 2 + static_cast<int>(edit.cursor)); // курсор у рядку введення, після "> "

        const KeyPress k = frame.terminal.readKey();
        if (k.key == Key::EndOfInput) return Outcome::Closed;
        if (k.key == Key::Escape) return Outcome::Back;
        if (k.key == Key::Enter) {
            error = check ? check(edit.text) : std::string();
            if (error.empty()) {
                text = edit.text;
                return Outcome::Done;
            }
            continue;
        }
        if (edit.handle(k)) error.clear(); // після правки старе зауваження вже не про цей текст
    }
}

Outcome promptLine(Frame& frame, const std::vector<Row>& commands, const std::vector<std::string>& history, std::string& text) {
    const bool color = frame.terminal.color();
    std::vector<std::string> names;
    size_t nameWidth = 0;
    for (const Row& r : commands) {
        names.push_back(r.label);
        nameWidth = std::max(nameWidth, ConsoleText::displayWidth(r.label));
    }

    LineEdit edit;
    edit.set(text);
    int selected = 0, start = 0;
    size_t historyAt = history.size(); // history.size() = новий рядок, який ще набирається
    std::string draft;                 // він же, поки переглядають старі рядки
    bool recalled = false;             // рядок узято з історії й ще не змінено: список команд не відкриваємо,
                                       // інакше стрілки ходили б списком, а не історією

    for (;;) {
        const CommandMatches matches = recalled ? CommandMatches() : matchCommands(names, edit.text);
        const int count = static_cast<int>(matches.rows.size());
        // команд небагато: показуємо всі, якщо вікно досить високе
        const int visible = std::clamp(frame.terminal.height() - static_cast<int>(frame.head.size()) - 6, 3, 12);
        selected = std::clamp(selected, 0, std::max(0, count - 1));
        start = listWindowStart(selected, count, visible, start);

        std::vector<std::string> body;
        body.push_back(paint("> ", Style::Cyan, color) + edit.text);
        if (matches.open) {
            if (count == 0) body.push_back(paint("    no such command", Style::Dim, color));
            for (int i = start; i < std::min(count, start + visible); ++i) {
                const Row& r = commands[static_cast<size_t>(matches.rows[static_cast<size_t>(i)])];
                const bool current = (i == selected);
                body.push_back(paint(current ? "  > " : "    ", Style::Cyan, color)
                               + paint("/" + r.label, current ? Style::Bold : "0", color)
                               + std::string(nameWidth - ConsoleText::displayWidth(r.label) + 2, ' ') + paint(r.note, Style::Dim, color));
            }
            if (count > visible) body.push_back(paint("    " + std::to_string(selected + 1) + " of " + std::to_string(count), Style::Dim, color));
            body.push_back(paint("  Up/Down choose   Tab complete   Enter run   Esc clear", Style::Dim, color));
        } else {
            body.push_back(paint("  / commands   Enter run   Up/Down earlier lines   Esc clear", Style::Dim, color));
        }
        frame.draw(body, 0, 2 + static_cast<int>(edit.cursor));

        const KeyPress k = frame.terminal.readKey();
        const bool pick = matches.open && count > 0;
        switch (k.key) {
            case Key::EndOfInput: return Outcome::Closed;
            case Key::Enter:
                text = pick ? "/" + commands[static_cast<size_t>(matches.rows[static_cast<size_t>(selected)])].label : edit.text;
                return Outcome::Done;
            case Key::Tab:
                // дописати назву і пробіл: список закривається
                if (pick) edit.set("/" + commands[static_cast<size_t>(matches.rows[static_cast<size_t>(selected)])].label + " ");
                break;
            case Key::Up:
                if (matches.open) { --selected; break; }
                if (historyAt > 0) {
                    if (historyAt == history.size()) draft = edit.text;
                    edit.set(history[--historyAt]);
                    recalled = true;
                }
                break;
            case Key::Down:
                if (matches.open) { ++selected; break; }
                if (historyAt < history.size()) {
                    ++historyAt;
                    edit.set(historyAt == history.size() ? draft : history[historyAt]);
                    recalled = (historyAt != history.size());
                }
                break;
            case Key::Escape:
                if (edit.text.empty()) return Outcome::Back;
                edit.set("");
                selected = 0;
                recalled = false;
                historyAt = history.size();
                break;
            default:
                if (edit.handle(k)) {
                    selected = 0;
                    // правка тексту (не рух курсора) - це вже новий рядок
                    if (k.key == Key::Char || k.key == Key::Backspace || k.key == Key::Delete) recalled = false;
                }
                break;
        }
    }
}

} // namespace ConsoleWidgets
