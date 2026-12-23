#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

// Осі графіка: круглі поділки і вікно перегляду (масштаб, зсув, рамка)

// Круглий крок: 1, 2 або 5 на степінь десяти. Перша поділка <= lo, остання >= hi
// поділок не більше maxTicks (+1 через округлення меж)
struct AxisTicks {
    double first = 0.0;
    double step = 1.0;
    int count = 2;       // разом із першою та останньою
    int decimals = 0;    // знаків після коми в підписах
    double last() const { return first + step * static_cast<double>(count - 1); }
};

inline AxisTicks niceAxisTicks(double lo, double hi, int maxTicks) {
    AxisTicks ticks;
    if (hi < lo) std::swap(lo, hi);
    if (hi - lo < 1e-12) { // усі значення однакові: робимо відрізок навколо них
        const double pad = (std::abs(lo) > 1e-12) ? std::abs(lo) * 0.1 : 1.0;
        lo -= pad;
        hi += pad;
    }
    maxTicks = std::max(2, maxTicks);
    const double rough = (hi - lo) / static_cast<double>(maxTicks - 1);
    const double power = std::pow(10.0, std::floor(std::log10(rough)));
    double step = power * 10.0;
    for (double factor : { 1.0, 2.0, 5.0 }) {
        if (power * factor >= rough - 1e-12) { step = power * factor; break; }
    }
    ticks.step = step;
    ticks.first = std::floor(lo / step + 1e-9) * step;
    const double last = std::ceil(hi / step - 1e-9) * step;
    ticks.count = static_cast<int>(std::lround((last - ticks.first) / step)) + 1;
    ticks.decimals = std::clamp(static_cast<int>(std::ceil(-std::log10(step) - 1e-9)), 0, 6);
    return ticks;
}

// Видимий відрізок осі (у одиницях даних)
struct AxisRange {
    double lo = 0.0;
    double hi = 1.0;
    double span() const { return hi - lo; }
};

// поділки у видимому відрізку, при наближенні крок сам дрібнішає
inline std::vector<double> axisTickValues(const AxisRange& view, int maxTicks, int* decimals = nullptr) {
    std::vector<double> values;
    const AxisTicks ticks = niceAxisTicks(view.lo, view.hi, maxTicks);
    if (decimals) *decimals = ticks.decimals;
    const double first = std::ceil(view.lo / ticks.step - 1e-9) * ticks.step;
    for (int i = 0; i < 64; ++i) {
        const double v = first + ticks.step * static_cast<double>(i);
        if (v > view.hi + ticks.step * 1e-9) break;
        values.push_back(std::abs(v) < ticks.step * 1e-9 ? 0.0 : v);
    }
    return values;
}

// anchor лишається на місці, factor < 1 наближає, > 1 віддаляє
// довжина відрізка в межах minSpan..maxSpan
inline AxisRange zoomAxisRange(const AxisRange& range, double anchor, double factor, double minSpan, double maxSpan) {
    const double span = range.span();
    if (span <= 0.0) return range;
    const double newSpan = std::clamp(span * factor, minSpan, maxSpan);
    const double k = newSpan / span;
    return AxisRange{ anchor + (range.lo - anchor) * k, anchor + (range.hi - anchor) * k };
}

inline AxisRange panAxisRange(const AxisRange& range, double delta) {
    return AxisRange{ range.lo + delta, range.hi + delta };
}

// Рамка зі збереженням співвідношення осей: розширюємо її по тій осі,
// де вона займає меншу частку вікна, щоб частки стали однаковими
inline void boxZoomKeepRatio(const AxisRange& viewX, const AxisRange& viewY, AxisRange& boxX, AxisRange& boxY) {
    if (viewX.span() <= 0.0 || viewY.span() <= 0.0) return;
    const double fx = boxX.span() / viewX.span();
    const double fy = boxY.span() / viewY.span();
    const double f = std::max(fx, fy);
    const double cx = (boxX.lo + boxX.hi) * 0.5, cy = (boxY.lo + boxY.hi) * 0.5;
    boxX = AxisRange{ cx - viewX.span() * f * 0.5, cx + viewX.span() * f * 0.5 };
    boxY = AxisRange{ cy - viewY.span() * f * 0.5, cy + viewY.span() * f * 0.5 };
}
