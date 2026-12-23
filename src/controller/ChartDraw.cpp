#include "ChartDraw.h"

#include <algorithm>
#include <cmath>

namespace ChartDraw {

Palette screenPalette() {
    Palette pal;
    pal.text = ImGui::GetColorU32(ImGuiCol_Text);
    pal.dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    pal.grid = IM_COL32(255, 255, 255, 28);
    pal.axis = IM_COL32(255, 255, 255, 110);
    pal.box = IM_COL32(20, 20, 24, 240);
    pal.mark = IM_COL32(255, 255, 255, 255);
    pal.accent = IM_COL32(255, 255, 255, 235);
    pal.label = IM_COL32(215, 215, 215, 255);
    pal.labelStrong = IM_COL32(255, 255, 255, 255);
    pal.barAlpha = 205;
    pal.markAlpha = 200;
    return pal;
}

Palette picturePalette(bool light) {
    Palette pal;
    if (light) {
        // світла тема для друку
        pal.text = IM_COL32(20, 20, 20, 255);
        pal.dim = IM_COL32(95, 95, 95, 255);
        pal.grid = IM_COL32(0, 0, 0, 30);
        pal.axis = IM_COL32(0, 0, 0, 160);
        pal.box = IM_COL32(255, 255, 255, 235);
        pal.mark = IM_COL32(45, 45, 45, 230);
        pal.accent = IM_COL32(0, 0, 0, 235);
        pal.barAlpha = 255;
    } else {
        // темна, як у програмі
        pal.text = IM_COL32(232, 232, 232, 255);
        pal.dim = IM_COL32(150, 150, 150, 255);
        pal.grid = IM_COL32(255, 255, 255, 28);
        pal.axis = IM_COL32(255, 255, 255, 110);
        pal.box = IM_COL32(20, 20, 24, 235);
        pal.mark = IM_COL32(255, 255, 255, 200);
        pal.accent = IM_COL32(255, 255, 255, 235);
        pal.barAlpha = 215;
    }
    pal.label = pal.text;
    pal.labelStrong = pal.text;
    pal.markAlpha = 220;
    return pal;
}

ImU32 seriesColor(size_t index) {
    static const ImU32 colors[] = {
        IM_COL32(92, 170, 255, 255), IM_COL32(255, 170, 70, 255), IM_COL32(110, 210, 130, 255), IM_COL32(240, 110, 110, 255),
        IM_COL32(190, 140, 255, 255), IM_COL32(240, 220, 100, 255), IM_COL32(90, 215, 215, 255), IM_COL32(255, 140, 200, 255),
    };
    return colors[index % (sizeof(colors) / sizeof(colors[0]))];
}

std::vector<Mark> buildMarks(const ResultChart& chart, const Field& field, bool spreadOn, float* barWidth) {
    std::vector<Mark> marks;
    const size_t seriesCount = chart.series.size(), xCount = chart.xLabels.size();
    const float pxPerSlot = field.width() / static_cast<float>(field.x.span()); // ширина проміжку одного значення X
    const float groupW = pxPerSlot * 0.76f;
    const float barW = groupW / static_cast<float>(std::max<size_t>(1, seriesCount));
    if (barWidth) *barWidth = barW;
    const ImVec2 p0 = field.p0, p1 = field.p1;
    for (size_t sIdx = 0; sIdx < seriesCount; ++sIdx) {
        for (size_t x = 0; x < xCount; ++x) {
            if (chart.count[sIdx][x] == 0) continue;
            Mark m;
            m.series = sIdx;
            m.x = x;
            const float cx = field.xToScreen(field.xData(chart, x));
            if (field.bars) {
                m.left = cx - groupW * 0.5f + barW * static_cast<float>(sIdx);
                m.right = m.left + barW;
                m.px = (m.left + m.right) * 0.5f;
            } else {
                m.px = cx;
            }
            m.py = field.yToScreen(chart.values[sIdx][x]);
            m.hasSpread = spreadOn && chart.spread[sIdx][x] > 0.0;
            m.top = field.yToScreen(chart.values[sIdx][x] + chart.spread[sIdx][x]);
            m.bottom = field.yToScreen(chart.values[sIdx][x] - chart.spread[sIdx][x]);
            m.visible = m.px >= p0.x - 0.5f && m.px <= p1.x + 0.5f && m.py >= p0.y - 0.5f && m.py <= p1.y + 0.5f;
            marks.push_back(m);
        }
    }
    return marks;
}

void dashedLine(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 color, float thickness, float dash, float gap) {
    const float len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
    if (len < 1.0f) return;
    const ImVec2 dir((b.x - a.x) / len, (b.y - a.y) / len);
    for (float t = 0.0f; t < len; t += dash + gap) {
        const float e = std::min(t + dash, len);
        dl->AddLine(ImVec2(a.x + dir.x * t, a.y + dir.y * t), ImVec2(a.x + dir.x * e, a.y + dir.y * e), color, thickness);
    }
}

void spreadMark(ImDrawList* dl, const Mark& m, ImU32 color, float thickness) {
    if (!m.hasSpread) return;
    dl->AddLine(ImVec2(m.px, m.top), ImVec2(m.px, m.bottom), color, thickness);
    dl->AddLine(ImVec2(m.px - 4.0f, m.top), ImVec2(m.px + 4.0f, m.top), color, thickness);
    dl->AddLine(ImVec2(m.px - 4.0f, m.bottom), ImVec2(m.px + 4.0f, m.bottom), color, thickness);
}

void ruler(ImDrawList* dl, const Field& field, const Mark& m, float y, ImU32 color, float dash, float gap) {
    const ImVec2 p0 = field.p0, p1 = field.p1;
    if (y < p0.y || y > p1.y || m.px < p0.x || m.px > p1.x) return;
    dashedLine(dl, ImVec2(p0.x, y), ImVec2(m.px, y), color, 1.0f, dash, gap);
    if (!field.bars) dashedLine(dl, ImVec2(m.px, y), ImVec2(m.px, p1.y), color, 1.0f, dash, gap);
}

// малюємо горизонтально, потім повертаємо вершини навколо центру: (dx, dy) -> (dy, -dx)
void textVertical(ImDrawList* dl, ImVec2 center, ImU32 color, const char* text) {
    const ImVec2 sz = ImGui::CalcTextSize(text);
    const ImVec2 src(center.x - sz.x * 0.5f, center.y - sz.y * 0.5f);
    const int first = dl->VtxBuffer.Size;
    dl->AddText(src, color, text);
    for (int i = first; i < dl->VtxBuffer.Size; ++i) {
        ImDrawVert& v = dl->VtxBuffer[i];
        const float dx = v.pos.x - center.x, dy = v.pos.y - center.y;
        v.pos.x = std::floor(center.x + dy + 0.5f);
        v.pos.y = std::floor(center.y - dx + 0.5f);
    }
}

void drawAxes(ImDrawList* dl, const ResultChart& chart, const Field& field, const Palette& pal, const Focus& focus,
              const std::vector<double>& yTicks, int yTickDecimals, const std::string& xName, const AxesOptions& options) {
    const ImVec2 p0 = field.p0, p1 = field.p1;
    const float lineH = ImGui::GetTextLineHeight();
    for (double v : yTicks) {
        const float y = field.yToScreen(v);
        if (options.grid || v == 0.0) dl->AddLine(ImVec2(p0.x, y), ImVec2(p1.x, y), v == 0.0 ? pal.axis : pal.grid);
        const std::string label = formatResultNumber(v, yTickDecimals);
        dl->AddText(ImVec2(p0.x - 8.0f - ImGui::CalcTextSize(label.c_str()).x, y - lineH * 0.5f), pal.dim, label.c_str());
    }
    dl->AddLine(ImVec2(p0.x, p0.y), ImVec2(p0.x, p1.y), pal.axis);
    dl->AddLine(ImVec2(p0.x, p1.y), ImVec2(p1.x, p1.y), pal.axis);

    // підписи значень X, ті що налізли б на попередній пропускаємо
    float lastRight = -1e9f;
    for (size_t x = 0; x < chart.xLabels.size(); ++x) {
        const float cx = field.xToScreen(field.xData(chart, x));
        if (cx < p0.x - 0.5f || cx > p1.x + 0.5f) continue;
        dl->AddLine(ImVec2(cx, p1.y), ImVec2(cx, p1.y + 4.0f), pal.axis);
        const ImVec2 ts = ImGui::CalcTextSize(chart.xLabels[x].c_str());
        const float left = cx - ts.x * 0.5f;
        if (left < lastRight + 8.0f) continue;
        const bool picked = focus.on && focus.has(chart, x);
        const bool hot = (static_cast<int>(x) == options.hotX);
        ImU32 color = pal.dim;
        if (picked || hot) color = pal.text;
        else if (focus.on) color = withAlpha(pal.dim, options.underlinePicked ? 110 : 120);
        dl->AddText(ImVec2(left, p1.y + 6.0f), color, chart.xLabels[x].c_str());
        if ((picked && options.underlinePicked) || hot) {
            dl->AddLine(ImVec2(left, p1.y + 7.0f + lineH), ImVec2(left + ts.x, p1.y + 7.0f + lineH), color);
        }
        lastRight = left + ts.x;
    }
    const ImVec2 xTitleSize = ImGui::CalcTextSize(xName.c_str());
    dl->AddText(ImVec2((p0.x + p1.x - xTitleSize.x) * 0.5f, p1.y + 8.0f + lineH), pal.text, xName.c_str());
}

void drawMarks(ImDrawList* dl, const ResultChart& chart, const Field& field, const std::vector<Mark>& marks,
               const Palette& pal, const Focus& focus, const MarksOptions& options) {
    if (field.bars) {
        const float zeroY = field.yToScreen(0.0);
        for (size_t i = 0; i < marks.size(); ++i) {
            const Mark& m = marks[i];
            const bool hot = (static_cast<int>(i) == options.hover);
            const bool dim = !focus.has(chart, m.x) && !hot; // не виділене значення X
            const ImU32 color = hot ? seriesColor(m.series) : withAlpha(seriesColor(m.series), dim ? 38 : pal.barAlpha);
            dl->AddRectFilled(ImVec2(m.left + 1.0f, std::min(m.py, zeroY)), ImVec2(m.right - 1.0f, std::max(m.py, zeroY)), color);
            spreadMark(dl, m, withAlpha(pal.mark, hot ? 255 : (dim ? 40 : pal.markAlpha)), hot ? 2.0f : 1.0f);
        }
        return;
    }
    // лінії між сусідніми точками серії (без вдалих заїздів лінія рветься)
    for (size_t i = 0; i + 1 < marks.size(); ++i) {
        const Mark& a = marks[i];
        const Mark& b = marks[i + 1];
        if (a.series != b.series || b.x != a.x + 1) continue;
        // відрізок до не виділеного X теж блякне
        const bool dim = focus.on && !(focus.has(chart, a.x) && focus.has(chart, b.x));
        dl->AddLine(ImVec2(a.px, a.py), ImVec2(b.px, b.py), dim ? withAlpha(seriesColor(a.series), 45) : seriesColor(a.series), 2.0f);
    }
    for (size_t i = 0; i < marks.size(); ++i) {
        if (static_cast<int>(i) == options.hover) continue; // точку під курсором малює викликач, поверх усіх
        const Mark& m = marks[i];
        const ImU32 color = focus.has(chart, m.x) ? seriesColor(m.series) : withAlpha(seriesColor(m.series), 55);
        spreadMark(dl, m, color, 1.0f);
        if (options.dashesInstead) dl->AddLine(ImVec2(m.px - 7.0f, m.py), ImVec2(m.px + 7.0f, m.py), color, 3.0f);
        else dl->AddCircleFilled(ImVec2(m.px, m.py), 4.0f, color);
    }
}

void drawComparison(ImDrawList* dl, const ResultChart& chart, const Field& field, const std::vector<Mark>& marks,
                    const Palette& pal, const Focus& focus, int baseIdx, const ComparisonOptions& options) {
    if (baseIdx < 0 || baseIdx >= static_cast<int>(marks.size())) return;
    const ImVec2 p0 = field.p0, p1 = field.p1;
    const float lineH = ImGui::GetTextLineHeight();
    const Mark& base = marks[static_cast<size_t>(baseIdx)];
    const double baseValue = chart.values[base.series][base.x];
    // рівень еталона через усе поле і рамка / кільце на ньому
    if (base.py >= p0.y && base.py <= p1.y) {
        dashedLine(dl, ImVec2(p0.x, base.py), ImVec2(p1.x, base.py), withAlpha(pal.accent, 120), 1.0f, 9.0f, 5.0f);
    }
    if (field.bars) {
        const float zeroY = field.yToScreen(0.0);
        dl->AddRect(ImVec2(base.left + 1.0f, std::min(base.py, zeroY)), ImVec2(base.right - 1.0f, std::max(base.py, zeroY)), pal.accent, 0.0f, 0, 2.0f);
    } else {
        dl->AddCircle(ImVec2(base.px, base.py), 9.5f, pal.accent, 0, 2.0f);
    }

    // місце для підпису: ширина стовпчика або відстань між сусідніми X
    float room = options.barWidth - 2.0f;
    if (!field.bars) {
        room = 1e9f;
        for (size_t x = 0; x + 1 < chart.xLabels.size(); ++x) {
            room = std::min(room, std::abs(field.xToScreen(field.xData(chart, x + 1)) - field.xToScreen(field.xData(chart, x))) - 6.0f);
        }
    }
    std::vector<size_t> queue;
    if (options.hover >= 0) queue.push_back(static_cast<size_t>(options.hover));
    queue.push_back(static_cast<size_t>(baseIdx));
    if (options.allLabels) {
        for (int pass = 0; pass < 2; ++pass) {
            for (size_t i = 0; i < marks.size(); ++i) {
                const bool picked = focus.on && focus.has(chart, marks[i].x);
                if ((pass == 0) == picked) queue.push_back(i);
            }
        }
    }
    std::vector<ImVec4> placed; // зайняті прямокутники (x0, y0, x1, y1)
    std::vector<bool> done(marks.size(), false);
    for (size_t i : queue) {
        if (done[i]) continue;
        done[i] = true;
        const Mark& m = marks[i];
        if (!m.visible) continue;
        const bool isHover = static_cast<int>(i) == options.hover, isBase = static_cast<int>(i) == baseIdx;
        const bool picked = focus.on && focus.has(chart, m.x);
        if (focus.on && !picked && !isHover && !isBase) continue; // бляклі X без підписів
        const std::string text = isBase ? std::string("base") : resultRatioText(chart.values[m.series][m.x], baseValue, options.format);
        const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
        const bool important = isHover || isBase || picked;
        bool vertical = false;
        if (ts.x > room) {
            if (room >= lineH) vertical = true;
            else if (!important) continue;
        }
        const float bottom = std::min(m.py, m.hasSpread ? m.top : m.py) - (field.bars ? 4.0f : 9.0f); // над вершиною / позначкою розкиду
        const float w = vertical ? lineH : ts.x, h = vertical ? ts.x : lineH;
        ImVec4 box(m.px - w * 0.5f, bottom - h, m.px + w * 0.5f, bottom);
        if (box.y < p0.y + 2.0f) { // не вміщається над вершиною: опускаємо під верхній край поля
            box.w += p0.y + 2.0f - box.y;
            box.y = p0.y + 2.0f;
        }
        bool free = true;
        for (const ImVec4& other : placed) {
            if (box.x < other.z + 3.0f && box.z > other.x - 3.0f && box.y < other.w + 2.0f && box.w > other.y - 2.0f) free = false;
        }
        if (!free && !isHover) continue;
        placed.push_back(box);
        const ImU32 color = (isHover || isBase) ? pal.labelStrong : pal.label;
        if (isHover) dl->AddRectFilled(ImVec2(box.x - 3.0f, box.y - 1.0f), ImVec2(box.z + 3.0f, box.w + 1.0f), pal.box, 3.0f);
        if (vertical) textVertical(dl, ImVec2((box.x + box.z) * 0.5f, (box.y + box.w) * 0.5f), color, text.c_str());
        else dl->AddText(ImVec2(box.x, box.y), color, text.c_str());
    }
}

void yAxisLabel(ImDrawList* dl, const Field& field, const Palette& pal, float y, double value, int decimals, ImU32 border,
                bool faint, float minLeft) {
    const ImVec2 p0 = field.p0, p1 = field.p1;
    if (y < p0.y || y > p1.y) return;
    const float lineH = ImGui::GetTextLineHeight();
    const std::string text = formatResultNumber(value, decimals);
    const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
    const ImVec2 a(std::max(minLeft, p0.x - 12.0f - ts.x), y - lineH * 0.5f - 2.0f), b(p0.x - 4.0f, y + lineH * 0.5f + 2.0f);
    dl->AddRectFilled(a, b, faint ? withAlpha(pal.box, 150) : pal.box, 3.0f);
    dl->AddRect(a, b, border, 3.0f);
    dl->AddText(ImVec2(a.x + 4.0f, y - lineH * 0.5f), faint ? pal.dim : pal.text, text.c_str());
}

void drawRulerLabels(ImDrawList* dl, const ResultChart& chart, const Field& field, const std::vector<Mark>& marks,
                     const Palette& pal, const Focus& focus, const RulerLabelOptions& options) {
    const float halfH = ImGui::GetTextLineHeight() * 0.5f + 2.0f;
    std::vector<float> taken = options.taken;
    std::vector<size_t> order;
    for (size_t i = 0; i < marks.size(); ++i) {
        if (marks[i].visible && focus.has(chart, marks[i].x) && static_cast<int>(i) != options.skip) order.push_back(i);
    }
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return marks[a].py < marks[b].py; });
    for (size_t i : order) {
        const Mark& m = marks[i];
        bool free = true;
        for (float y : taken) if (std::abs(m.py - y) < 2.0f * halfH + 2.0f) free = false;
        if (!free) continue;
        yAxisLabel(dl, field, pal, m.py, chart.values[m.series][m.x], options.decimals,
                   withAlpha(seriesColor(m.series), options.borderAlpha), options.faint, options.minLeft);
        taken.push_back(m.py);
    }
}

void drawLegend(ImDrawList* dl, const ResultChart& chart, const Palette& pal, const std::string& title, ImVec2 pos, float bottomLimit) {
    const float lineH = ImGui::GetTextLineHeight();
    float ly = pos.y;
    dl->AddText(ImVec2(pos.x, ly), pal.text, title.c_str());
    ly += lineH + 6.0f;
    for (size_t sIdx = 0; sIdx < chart.series.size() && ly + lineH < bottomLimit; ++sIdx) {
        dl->AddRectFilled(ImVec2(pos.x, ly + 2.0f), ImVec2(pos.x + 12.0f, ly + lineH - 2.0f), seriesColor(sIdx));
        dl->AddText(ImVec2(pos.x + 18.0f, ly), pal.dim, chart.series[sIdx].c_str());
        ly += lineH + 3.0f;
    }
}

} // namespace ChartDraw
