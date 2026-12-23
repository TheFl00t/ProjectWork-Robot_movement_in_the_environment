#pragma once

#include <functional>
#include <string>
#include <vector>

#include "HelpUi.h"
#include "SectionOrder.h"

// Спільний вигляд розділів панелей: заголовок зі зведенням, згортання, перетягування
// Рядки параметрів "підпис | елемент" з однаковою межею колонок на всіх рівнях

struct SectionUiOptions {
    int summaryMode = 1;      // зведення праворуч: 0 - ніколи, 1 - коли згорнуто, 2 - завжди
    bool accordion = false;   // розкрити розділ = згорнути решту групи
    bool gripOnly = false;    // тягнути лише за ручку "::" праворуч, інакше за весь заголовок
    bool guideLines = true;   // вертикальна лінія вздовж вмісту розкритого розділу
    float indent = 24.0f;     // відступ вмісту розділу, px
    float labelShare = 0.4f;  // частка ширини панелі під підписи параметрів
    float compactWidth = 120.0f; // повзунок, вужчий за це, стає кнопкою зі значенням
    float minLabel = 90.0f;   // найменша ширина підпису, px
};

// Елемент зведення розділу: значення параметра коротким текстом
// key збігається з ключем рядка параметра (SectionField)
struct SectionSummaryItem {
    std::string key;
    std::string text;
    bool byDefault = true;    // показується, поки користувач не змінив вибір
};

// Особливості окремого розділу (addEx), усе необов'язкове
struct SectionExtras {
    bool alwaysOpen = false;     // не згортається, але перетягувати можна
    bool alwaysSummary = false;  // зведення видно й у розкритому розділі
    bool noIndent = false;       // вміст на всю ширину панелі, без відступу і лінії
    std::string tooltip;         // підказка заголовка
    HelpText help;               // довідка розділу: значок (?) праворуч у заголовку
};

class SectionGroup {
public:
    // id - ключ групи у сховищі ("robot", "robot/planner"), level - глибина
    SectionGroup(const std::string& id, SectionStore& store, const SectionUiOptions& options, int level = 0);

    // summary - усі значення, які можна показати в заголовку
    // body малює вміст, може створити вкладену SectionGroup з level + 1
    void add(const std::string& key, const std::string& title, const std::vector<SectionSummaryItem>& summary,
             const std::function<void()>& body, bool defaultOpen = true);

    // Розділ із галочкою в заголовку. body == nullptr - рядок без вмісту
    void addToggle(const std::string& key, const std::string& title, bool* toggle,
                   const std::vector<SectionSummaryItem>& summary, const std::function<void()>& body,
                   const SectionExtras& extras = SectionExtras());

    void addEx(const std::string& key, const std::string& title, const std::vector<SectionSummaryItem>& summary,
               const std::function<void()>& body, const SectionExtras& extras, bool defaultOpen = true);

    // Малює розділи в порядку користувача і виконує перетягування
    void render();

private:
    struct Item {
        std::string key, title;
        std::vector<SectionSummaryItem> summary;
        std::function<void()> body;
        bool defaultOpen = true;
        bool* toggle = nullptr; // галочка в заголовку, nullptr - звичайний розділ
        SectionExtras extras;
    };
    std::string id;
    SectionStore& store;
    const SectionUiOptions& options;
    int level = 0;
    std::vector<Item> items;
};

// Рядок параметра: ліворуч підпис, праворуч елемент
// Межа колонок рахується від ширини всієї панелі, а не від відступу розділу
namespace SectionField {
    // Малює підпис, повертає ширину для елемента (вже задана через SetNextItemWidth)
    // Після виклику треба намалювати один елемент
    float label(const char* key, const char* text, const SectionUiOptions& options);

    // Довідка для наступного рядка параметра, викликати перед sliderFloat / combo / label
    void help(const HelpText& text);

    // Коли місця мало, замість повзунка кнопка зі значенням і віконце
    bool sliderFloat(const char* key, const char* text, float* value, float lo, float hi, const char* format,
                     const SectionUiOptions& options);
    bool sliderInt(const char* key, const char* text, int* value, int lo, int hi, const SectionUiOptions& options);
    bool combo(const char* key, const char* text, int* value, const char* const names[], int count,
               const SectionUiOptions& options);
    bool checkbox(const char* key, const char* text, bool* value, const SectionUiOptions& options);

    // Текст значення рядка після label(), для зведення розділу
    // sliderFloat / sliderInt / combo / checkbox викликають це самі
    void value(const char* fmt, ...);
    // значення списку ImGui::Combo("A\0B\0") за номером index
    void valueOf(int index, const char* zeroSeparated);
    // колір як "#RRGGBB", у заголовку малюється квадратиком
    void valueColor(const float* rgb);
}
