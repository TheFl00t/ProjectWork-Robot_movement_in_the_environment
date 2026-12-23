#pragma once

#include <functional>
#include <string>
#include <vector>
#include "ConsoleInput.h"

// Віджети консолі: список із фільтром і рядок введення
// Перемальовуються лише кілька нижніх рядків, не весь екран
namespace ConsoleWidgets {

struct Row {
    std::string label; // що показано
    std::string note;  // пояснення тьмянішим кольором
    std::string value; // що повертається (для майстра - значення ключа)
};

enum class Outcome {
    Done,   // відповідь дано (Enter)
    Back,   // Esc: до попереднього запитання
    Closed  // введення закрите, клавіш більше не буде
};

// Ділянка термінала, яку перемальовує майстер: head + рядки віджета
class Frame {
public:
    explicit Frame(ConsoleInput::Terminal& terminal) : terminal(terminal) {}

    ConsoleInput::Terminal& terminal;
    std::vector<std::string> head;

    // Малює head і body замість намальованого минулого разу
    // cursorLine >= 0: курсор у цьому рядку body, стовпчик cursorColumn (від нуля)
    void draw(const std::vector<std::string>& body, int cursorLine = -1, int cursorColumn = 0);
    // Лишає на екрані тільки head
    void close();

    // Скільки рядків списку вміститься у вікно термінала
    int listRows() const;

private:
    int drawn = 0;    // скільки рядків намальовано минулого разу
    int cursorUp = 0; // на скільки рядків курсор стоїть вище за кінець ділянки
};

// Список із фільтром. selected - номер рядка в rows (на вході - з якого почати)
Outcome chooseRow(Frame& frame, const std::string& title, const std::vector<Row>& rows, int& selected);

// Рядок тексту. check повертає порожній рядок або пояснення, що не так
Outcome askLine(Frame& frame, const std::string& title, std::string& text,
                const std::function<std::string(const std::string&)>& check, const std::string& hint);

// Рядок команд сесії зі списком під ним. Esc на порожньому рядку - Back
// commands: label - назва без "/", note - пояснення. history: найновіший останній
Outcome promptLine(Frame& frame, const std::vector<Row>& commands, const std::vector<std::string>& history, std::string& text);

} // namespace ConsoleWidgets
