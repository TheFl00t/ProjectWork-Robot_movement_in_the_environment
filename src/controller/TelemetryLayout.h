#pragma once

#include <algorithm>
#include <array>
#include <string>

#include "../model/ChartAxis.h"

// Вкладка Telemetry: висота графіків і вікно перегляду
// Порядок і сховані блоки лежать у SectionOrder.h (група "sim.telemetry")

inline constexpr int TELEMETRY_BLOCKS = 3;
inline constexpr int TELEMETRY_PLOTS = 2;         // блоки 0 і 1 - графіки
inline constexpr int TELEMETRY_BLOCK_V = 0;
inline constexpr int TELEMETRY_BLOCK_W = 1;
inline constexpr int TELEMETRY_BLOCK_METRICS = 2;
inline constexpr float TELEMETRY_PLOT_MIN_H = 60.0f;
inline constexpr float TELEMETRY_PLOT_MAX_H = 800.0f;

struct TelemetryLayout {
    std::array<float, TELEMETRY_PLOTS> plotHeight{ { 0.0f, 0.0f } };         // висота графіка, px. 0 = автоматична
};

inline const char* telemetryBlockKey(int block) {
    switch (block) {
        case TELEMETRY_BLOCK_V: return "v";
        case TELEMETRY_BLOCK_W: return "w";
        case TELEMETRY_BLOCK_METRICS: return "metrics";
        default: return "";
    }
}

// Висота після читання з файлу: 0 (авто) або в межах MIN..MAX
inline TelemetryLayout sanitizeTelemetryLayout(TelemetryLayout layout) {
    for (float& h : layout.plotHeight) {
        if (!(h > 0.0f)) h = 0.0f;
        else h = std::clamp(h, TELEMETRY_PLOT_MIN_H, TELEMETRY_PLOT_MAX_H);
    }
    return layout;
}

// Вікно перегляду графіків, у файли не зберігається
// Вісь часу спільна, масштаб і зсув по Y застосовуються до обох
struct TelemetryPlotView {
    static constexpr double DEFAULT_SPAN = 10.0;  // скільки секунд видно за замовчуванням
    static constexpr double MIN_SPAN = 0.25;
    // Відступ найновішого зразка від правого краю (частка поля)
    static constexpr double RIGHT_GAP = 0.08;

    bool follow = true;          // правий край = найновіший зразок
    double span = DEFAULT_SPAN;
    double end = 0.0;            // час правого краю, коли follow == false
    std::array<bool, TELEMETRY_PLOTS> yCustom{ { false, false } };  // вертикальну вісь змінено
    std::array<AxisRange, TELEMETRY_PLOTS> y{};                    // вона сама (коли yCustom)
    std::array<AxisRange, TELEMETRY_PLOTS> baseY{};                // вертикальна вісь за замовчуванням, оновлюється щокадру
    int panningPlot = -1;        // графік, який тягнуть середньою кнопкою
    double hoverTime = -1.0;     // час зразка під курсором, для другого графіка

    double followEnd(double latest) const { return latest + span * RIGHT_GAP; }
    double viewEnd(double latest) const { return follow ? followEnd(latest) : end; }

    bool changed() const { return !follow || span != DEFAULT_SPAN || yCustom[0] || yCustom[1]; }
};

// Дії над графіками за один кадр, застосовуються до обох
// Курсор заданий частками поля (0..1), бо одиниці осей різні
struct TelemetryPlotAction {
    double zoomX = 1.0, zoomY = 1.0;   // множник видимого відрізка (< 1 наближає)
    double anchorX = 0.5, anchorY = 0.5;
    double panX = 0.0, panY = 0.0;     // зсув у частках поля (додатний: вміст їде праворуч / вгору)
    bool reset = false;                // R
    bool latest = false;               // F
};

// latest / oldest - час найновішого і найстарішого зразка, history - довжина буфера, с
inline void applyTelemetryPlotAction(TelemetryPlotView& view, const TelemetryPlotAction& a, double latest, double oldest, double history) {
    if (a.reset) {
        const std::array<AxisRange, TELEMETRY_PLOTS> base = view.baseY;
        view = TelemetryPlotView{};
        view.baseY = base;
    }
    if (a.latest) view.follow = true;

    if (a.zoomX != 1.0) {
        if (view.follow) {
            // правий край лишається на найновішому зразку
            view.span = std::clamp(view.span * a.zoomX, TelemetryPlotView::MIN_SPAN, history);
        } else {
            const AxisRange now{ view.end - view.span, view.end };
            const AxisRange zoomed = zoomAxisRange(now, now.lo + a.anchorX * now.span(), a.zoomX, TelemetryPlotView::MIN_SPAN, history);
            view.span = zoomed.span();
            view.end = zoomed.hi;
        }
    }
    if (a.panX != 0.0) {
        if (view.follow) {
            view.follow = false;
            view.end = view.followEnd(latest);
        }
        view.end -= a.panX * view.span;
    }
    if (!view.follow) {
        // далі найновішого зразка дивитись нема на що: знову їдемо за даними
        if (view.end >= view.followEnd(latest)) view.follow = true;
        else view.end = std::max(view.end, std::min(latest, oldest + view.span * 0.25));
    }

    for (int p = 0; p < TELEMETRY_PLOTS; ++p) {
        const size_t i = static_cast<size_t>(p);
        if (a.zoomY == 1.0 && a.panY == 0.0) continue;
        if (!view.yCustom[i]) {
            view.y[i] = view.baseY[i];
            view.yCustom[i] = true;
        }
        const double baseSpan = std::max(1e-9, view.baseY[i].span());
        if (a.zoomY != 1.0) {
            view.y[i] = zoomAxisRange(view.y[i], view.y[i].lo + a.anchorY * view.y[i].span(), a.zoomY, baseSpan * 1e-3, baseSpan * 50.0);
        }
        if (a.panY != 0.0) view.y[i] = panAxisRange(view.y[i], -a.panY * view.y[i].span());
    }
}
