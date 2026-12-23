#include "Console.h"
#include "ConsoleText.h"

#include <cstdlib>
#include <iostream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

bool outTerminal = false;
bool errTerminal = false;
bool inTerminal = false;
bool colorAllowed = false;
bool initialised = false;

#ifdef _WIN32
// старі налаштування консолі, повертаємо при виході
HANDLE outHandle = INVALID_HANDLE_VALUE;
HANDLE errHandle = INVALID_HANDLE_VALUE;
HANDLE inHandle = INVALID_HANDLE_VALUE;
DWORD savedOutMode = 0;
DWORD savedErrMode = 0;
UINT savedCodePage = 0;

void restoreConsole() {
    if (outTerminal) SetConsoleMode(outHandle, savedOutMode);
    if (errTerminal) SetConsoleMode(errHandle, savedErrMode);
    if (savedCodePage != 0) SetConsoleOutputCP(savedCodePage);
}

// Ctrl+C: програма завершується не через main, тому консоль повертаємо тут
// FALSE - далі працює стандартна обробка (процес завершується)
BOOL WINAPI onConsoleBreak(DWORD) {
    if (outTerminal) {
        // з нового рядка, колір скинути, курсор показати
        const char reset[] = "\x1b[0m\x1b[?25h\n";
        DWORD written = 0;
        WriteFile(outHandle, reset, sizeof(reset) - 1, &written, nullptr);
    }
    restoreConsole();
    return FALSE;
}

// потік іде в консоль, якщо для нього читається режим (для файла і конвеєра помилка)
// тут же вмикаємо обробку послідовностей VT
bool setupStream(HANDLE handle, DWORD& savedMode) {
    DWORD mode = 0;
    if (handle == INVALID_HANDLE_VALUE || handle == nullptr || !GetConsoleMode(handle, &mode)) return false;
    savedMode = mode;
    return SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0; // стара консоль без VT - як файл
}
#endif

} // namespace

void Console::init() {
    if (initialised) return;
    initialised = true;
#ifdef _WIN32
    outHandle = GetStdHandle(STD_OUTPUT_HANDLE);
    errHandle = GetStdHandle(STD_ERROR_HANDLE);
    outTerminal = setupStream(outHandle, savedOutMode);
    errTerminal = setupStream(errHandle, savedErrMode);
    // клавіатура - консоль, якщо для неї читається режим
    // режим не змінюємо: ReadConsoleInputW і так віддає кожну клавішу, Ctrl+C лишається системі
    inHandle = GetStdHandle(STD_INPUT_HANDLE);
    DWORD inMode = 0;
    inTerminal = (inHandle != INVALID_HANDLE_VALUE && inHandle != nullptr && GetConsoleMode(inHandle, &inMode));
    if (outTerminal || errTerminal) {
        savedCodePage = GetConsoleOutputCP();
        SetConsoleOutputCP(CP_UTF8); // назви файлів і смужка прогресу друкуються як UTF-8
        SetConsoleCtrlHandler(onConsoleBreak, TRUE);
        std::atexit(restoreConsole);
    }
#endif
    // https://no-color.org: будь-яке непорожнє значення NO_COLOR вимикає колір
    const char* noColor = std::getenv("NO_COLOR");
    colorAllowed = !(noColor && noColor[0] != '\0');
}

bool Console::outIsTerminal() { return outTerminal; }
bool Console::color() { return outTerminal && colorAllowed; }
bool Console::errColor() { return errTerminal && colorAllowed; }

int Console::width() {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (outTerminal && GetConsoleScreenBufferInfo(outHandle, &info)) {
        const int w = info.srWindow.Right - info.srWindow.Left + 1;
        if (w > 20) return w;
    }
#endif
    return 80;
}

int Console::height() {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (outTerminal && GetConsoleScreenBufferInfo(outHandle, &info)) {
        const int h = info.srWindow.Bottom - info.srWindow.Top + 1;
        if (h > 5) return h;
    }
#endif
    return 25;
}

bool Console::interactive() { return inTerminal && outTerminal; }

ConsoleInput::KeyPress Console::readKey() {
    using ConsoleInput::Key;
    ConsoleInput::KeyPress press;
    press.key = Key::EndOfInput;
    if (!interactive()) return press;
#ifdef _WIN32
    wchar_t highSurrogate = 0; // перша половина знака з двох слів UTF-16
    for (;;) {
        INPUT_RECORD record;
        DWORD read = 0;
        if (!ReadConsoleInputW(inHandle, &record, 1, &read) || read == 0) return press; // введення закрите
        // події миші, зміни розміру вікна і відпускання клавіш пропускаємо
        if (record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown) continue;
        const KEY_EVENT_RECORD& key = record.Event.KeyEvent;
        switch (key.wVirtualKeyCode) {
            case VK_RETURN: press.key = Key::Enter; return press;
            case VK_ESCAPE: press.key = Key::Escape; return press;
            case VK_BACK:   press.key = Key::Backspace; return press;
            case VK_DELETE: press.key = Key::Delete; return press;
            case VK_UP:     press.key = Key::Up; return press;
            case VK_DOWN:   press.key = Key::Down; return press;
            case VK_LEFT:   press.key = Key::Left; return press;
            case VK_RIGHT:  press.key = Key::Right; return press;
            case VK_HOME:   press.key = Key::Home; return press;
            case VK_END:    press.key = Key::End; return press;
            case VK_PRIOR:  press.key = Key::PageUp; return press;
            case VK_NEXT:   press.key = Key::PageDown; return press;
            case VK_TAB:    press.key = Key::Tab; return press;
            default: break;
        }
        const wchar_t ch = key.uChar.UnicodeChar;
        if (ch < 0x20 || ch == 0x7F) continue; // Shift, Ctrl, F-клавіші: знака немає
        if (ch >= 0xD800 && ch <= 0xDBFF) { highSurrogate = ch; continue; } // друга половина прийде наступною подією
        wchar_t units[2] = { ch, 0 };
        int unitCount = 1;
        if (ch >= 0xDC00 && ch <= 0xDFFF) {
            if (highSurrogate == 0) continue;
            units[0] = highSurrogate;
            units[1] = ch;
            unitCount = 2;
        }
        highSurrogate = 0;
        char utf8[8];
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, units, unitCount, utf8, sizeof(utf8), nullptr, nullptr);
        if (bytes <= 0) continue;
        press.key = Key::Char;
        press.text.assign(utf8, static_cast<size_t>(bytes));
        return press;
    }
#else
    return press;
#endif
}

void ConsoleTerminal::write(const std::string& text) {
    std::cout << text << std::flush;
}

void ProgressLine::begin(const std::string& titleText, int totalCount) {
    title = titleText;
    total = totalCount;
    lastTenth = -1;
    active = true;
    started = std::chrono::steady_clock::now();
    lastDraw = started - std::chrono::seconds(1); // щоб перше оновлення малювалось одразу
}

double ProgressLine::elapsedSeconds() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
}

void ProgressLine::update(int done, const std::string& label) {
    if (!active || total <= 0) return;
    const double elapsed = elapsedSeconds();

    if (!Console::outIsTerminal()) {
        // у файл: рядок на кожні 10 % (і останній)
        const int tenth = done * 10 / total;
        if (tenth == lastTenth) return;
        lastTenth = tenth;
        std::cout << "[" << title << "] " << ConsoleText::progressNumbers(done, total, elapsed) << std::endl;
        return;
    }

    // у терміналі: не частіше 10 разів на секунду (останнє завжди)
    const auto now = std::chrono::steady_clock::now();
    if (done < total && now - lastDraw < std::chrono::milliseconds(100)) return;
    lastDraw = now;

    const bool color = Console::color();
    const int width = Console::width() - 1; // останній стовпчик не займаємо: там рядок переноситься сам
    const ConsoleText::ProgressBar bar = ConsoleText::progressBar(done, total, 24);
    const std::string numbers = ConsoleText::progressNumbers(done, total, elapsed);
    std::string tail = "  " + numbers;
    if (!label.empty()) tail += "  " + label;
    // смужка 24 знаки + відступ 2, решта обрізається до ширини вікна
    const int room = std::max(0, width - 2 - 24);
    tail = ConsoleText::fitToWidth(tail, static_cast<size_t>(room));

    // \r - на початок рядка, ESC[K - стерти старий хвіст
    std::cout << "\r  " << ConsoleText::paint(bar.filled, ConsoleText::Style::Green, color)
              << ConsoleText::paint(bar.empty, ConsoleText::Style::Dim, color) << tail << "\x1b[K" << std::flush;
}

void ProgressLine::finish() {
    if (!active) return;
    active = false;
    if (Console::outIsTerminal()) std::cout << "\r\x1b[K" << std::flush;
}
