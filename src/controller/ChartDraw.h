#pragma once

#include "../model/ChartAxis.h"
#include "../model/ExperimentResults.h"

#include "imgui.h"

#include <set>
#include <string>
#include <vector>

// Малювання діаграми результатів (ImDrawList): вкладка Charts і картинка Save chart image
// миші тут немає, вона в ExperimentResultsView
namespace ChartDraw {

// Кольори діаграми (екран / картинка)
struct Palette {
    ImU32 text = 0, dim = 0;        // текст і другорядний текст
    ImU32 grid = 0, axis = 0;       // сітка, осі
    ImU32 box = 0;                  // тло підписів і легенди
    ImU32 mark = 0;                 // позначки розкиду
    ImU32 accent = 0;               // еталон порівняння
    ImU32 label = 0, labelStrong = 0; // підписи порівняння
    int barAlpha = 205;             // непрозорість стовпчика
    int markAlpha = 200;
};
Palette screenPalette();
Palette picturePalette(bool light);

// Колір серії (лінії / групи стовпчиків)
ImU32 seriesColor(size_t index);
inline ImU32 withAlpha(ImU32 color, int alpha) { return (color & 0x00FFFFFF) | (static_cast<ImU32>(alpha) << 24); }

// Поле графіка і видима область в од. даних
// X: на числовій осі саме значення, інакше номер значення (крок 1)
struct Field {
    ImVec2 p0, p1;                  // кути поля: лівий верхній, правий нижній
    AxisRange x, y;
    bool bars = false;              // стовпчики, інакше лінія з точками
    bool numericAxis = false;       // точки на числовій осі

    float width() const { return p1.x - p0.x; }
    float height() const { return p1.y - p0.y; }
    float xToScreen(double v) const { return p0.x + static_cast<float>((v - x.lo) / x.span()) * width(); }
    float yToScreen(double v) const { return p1.y - static_cast<float>((v - y.lo) / y.span()) * height(); }
    double xFromScreen(float sx) const { return x.lo + static_cast<double>((sx - p0.x) / width()) * x.span(); }
    double yFromScreen(float sy) const { return y.lo + static_cast<double>((p1.y - sy) / height()) * y.span(); }
    double xData(const ResultChart& chart, size_t i) const { return numericAxis ? chart.xNumbers[i] : static_cast<double>(i); }
};

// Виділені значення осі X, решта блякла
struct Focus {
    const std::set<std::string>* labels = nullptr;
    bool on = false;                // виділення діє
    bool has(const ResultChart& chart, size_t x) const { return !on || (labels && labels->count(chart.xLabels[x]) > 0); }
};

// Точка або стовпчик на екрані
struct Mark {
    size_t series = 0, x = 0;
    float px = 0.0f, py = 0.0f;           // точка (у стовпчика середина верху)
    float top = 0.0f, bottom = 0.0f;      // кінці позначки розкиду
    bool hasSpread = false;
    float left = 0.0f, right = 0.0f;      // межі стовпчика
    bool visible = false;
};

// Екранні коорд. точок / стовпчиків, barWidth - ширина одного стовпчика
std::vector<Mark> buildMarks(const ResultChart& chart, const Field& field, bool spreadOn, float* barWidth);

void dashedLine(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 color, float thickness, float dash, float gap);
void spreadMark(ImDrawList* dl, const Mark& m, ImU32 color, float thickness);
// Пунктир від точки до осі Y, на лінії ще й до осі X
void ruler(ImDrawList* dl, const Field& field, const Mark& m, float y, ImU32 color, float dash, float gap);
// Текст, повернутий на 90 град проти год. стрілки, center - його центр
void textVertical(ImDrawList* dl, ImVec2 center, ImU32 color, const char* text);

// Сітка, осі, підписи поділок Y і значень X, назва осі X
struct AxesOptions {
    bool grid = true;               // сітка (лінія нуля є завжди)
    bool underlinePicked = false;
    int hotX = -1;                  // значення X під курсором
};
void drawAxes(ImDrawList* dl, const ResultChart& chart, const Field& field, const Palette& pal, const Focus& focus,
              const std::vector<double>& yTicks, int yTickDecimals, const std::string& xName, const AxesOptions& options);

// Стовпчики або лінії з точками. hover: -1 немає, dashesInstead: риски замість точок
// Викликати всередині обрізання по полю
struct MarksOptions {
    int hover = -1;
    bool dashesInstead = false;
};
void drawMarks(ImDrawList* dl, const ResultChart& chart, const Field& field, const std::vector<Mark>& marks,
               const Palette& pal, const Focus& focus, const MarksOptions& options);

// Порівняння з еталоном: рівень, рамка / кільце, підписи "x1.84". Викликати всередині обрізання
// Черга підписів: під курсором, еталон, виділені X, решта (лише з allLabels)
struct ComparisonOptions {
    int hover = -1;
    bool allLabels = true;
    RatioFormat format = RatioFormat::Times;
    float barWidth = 0.0f;
};
void drawComparison(ImDrawList* dl, const ResultChart& chart, const Field& field, const std::vector<Mark>& marks,
                    const Palette& pal, const Focus& focus, int baseIdx, const ComparisonOptions& options);

// Число біля осі Y у рамці. minLeft - лівіше рамка не виходить
void yAxisLabel(ImDrawList* dl, const Field& field, const Palette& pal, float y, double value, int decimals, ImU32 border,
                bool faint = false, float minLeft = -1e9f);

// Числа всіх точок біля осі Y, ті що перекриваються пропускаємо
struct RulerLabelOptions {
    std::vector<float> taken;       // центри зайнятих підписів по Y
    int skip = -1;                  // цю позначку не підписувати
    int borderAlpha = 200;
    bool faint = false;
    float minLeft = -1e9f;
    int decimals = 1;
};
void drawRulerLabels(ImDrawList* dl, const ResultChart& chart, const Field& field, const std::vector<Mark>& marks,
                     const Palette& pal, const Focus& focus, const RulerLabelOptions& options);

// Легенда від pos, нижче bottomLimit рядки не малюються
void drawLegend(ImDrawList* dl, const ResultChart& chart, const Palette& pal, const std::string& title, ImVec2 pos, float bottomLimit);

} // namespace ChartDraw
