#pragma once

#include <chrono>
#include <string>
#include "ConsoleInput.h"

// Консоль програми: чи це термінал, його розмір, кольори
// Колір і перемальовування рядка лише в терміналі, у файл ідуть звичайні рядки
class Console {
public:
    // Викликати один раз на початку: вмикає кольори і UTF-8
    // Старі налаштування консолі повертаються при виході і на Ctrl+C
    static void init();

    static bool outIsTerminal(); // std::cout іде в термінал
    static bool color();         // фарбувати std::cout (термінал і немає NO_COLOR)
    static bool errColor();      // те саме для std::cerr
    static int width();          // ширина в знаках (80, якщо невідома)
    static int height();         // висота в рядках (25, якщо невідома)

    // І клавіатура, і екран - справжній термінал
    static bool interactive();
    // Чекає на одну клавішу. Якщо не interactive() - одразу EndOfInput
    static ConsoleInput::KeyPress readKey();
};

// Справжній термінал для віджетів і майстрів
class ConsoleTerminal : public ConsoleInput::Terminal {
public:
    ConsoleInput::KeyPress readKey() override { return Console::readKey(); }
    void write(const std::string& text) override;
    int width() const override { return Console::width(); }
    int height() const override { return Console::height(); }
    bool color() const override { return Console::color(); }
};

// Рядок прогресу довгої роботи (benchmark, experiment).
// У терміналі перемальовується на місці, інакше рядок на кожні 10 %
class ProgressLine {
public:
    void begin(const std::string& title, int total);
    void update(int done, const std::string& label = "");
    void finish(); // прибирає рядок із термінала

    double elapsedSeconds() const;

private:
    std::string title;
    int total = 0;
    int lastTenth = -1;   // остання надрукована десята частина (вивід не в термінал)
    bool active = false;
    std::chrono::steady_clock::time_point started;
    std::chrono::steady_clock::time_point lastDraw;
};
