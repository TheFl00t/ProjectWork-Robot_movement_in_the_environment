#pragma once

#include "../model/ActionHints.h"

#include <utility>
#include <initializer_list>
#include <string>
#include <vector>

// Довідкові підказки інтерфейсу: текст із будовою, значок (?), клавіші кнопками

// Одна дія з клавішами: { "Shift", "RMB" } + "add a waypoint"
struct KeyHint {
    std::vector<std::string> keys;  // натискаються разом, між ними "+"
    std::string action;
};

// Довідка про параметр чи розділ, порожні поля не малюються
struct HelpText {
    std::string title;  // перший рядок підказки
    std::string what;   // що це, одне-два речення
    std::string more;   // що буде, якщо значення збільшити
    std::string less;   // що буде, якщо значення зменшити
    std::string note;   // примітка сірим: одиниці, типове значення, застереження
    std::vector<KeyHint> keys; // клавіші й дії миші, таблиця в кінці
    // таблиця "назва - значення", порожня пара = проміжок
    std::vector<std::pair<std::string, std::string>> rows;

    bool empty() const {
        return title.empty() && what.empty() && more.empty() && less.empty() && note.empty() && keys.empty() && rows.empty();
    }
};

namespace HelpUi {
    // Ширина за найдовшим рядком, не більше 560 px, далі текст переноситься
    // Викликати, коли курсор уже над потрібним місцем
    void tooltip(const HelpText& help);

    // Смуги меню і статус-бару, на які підказка не заходить (раз на кадр)
    void setSafeArea(float top, float bottom);

    // Із затримкою і плавною появою
    void delayedTooltip(unsigned int id, bool hovered, const HelpText& help);

    // Значок (?), наведення показує підказку
    void marker(const HelpText& help);

    // Клавіші кнопками в один рядок: [Shift] + [RMB]
    void keyCaps(const std::vector<std::string>& keys);

    // Таблиця "клавіші | дія", width > 0 - задана ширина таблиці
    void keyTable(const char* id, const std::vector<KeyHint>& hints, float width = 0.0f, float stripeAlpha = 0.0f);

    // Підказки в один рядок за важливістю, що не вмістилось - "+N"
    // Повертає кількість намальованих
    int keyLine(const std::vector<KeyHint>& hints, float maxWidth);

    // Рядок підказок із реєстру дій для статус-бару, повертає скільки показано
    int hintLine(const ActionHintLine& line, float maxWidth);

    // Довідка з рядками клавіш із реєстру
    // title / what = nullptr: назва й опис першої дії
    HelpText actionHelp(const char* title, const char* what, std::initializer_list<Action> actions);

    // Підказка із затримкою для щойно намальованого елемента
    void itemTip(const char* title, const char* what, std::initializer_list<Action> actions = {});

    // Підказка з простого тексту (формат printf), викликати над елементом
    void textTip(const char* fmt, ...);

    // Ті самі дії рядками "клавіші | назва"
    std::vector<KeyHint> hintRows(const ActionHintLine& line);
}
