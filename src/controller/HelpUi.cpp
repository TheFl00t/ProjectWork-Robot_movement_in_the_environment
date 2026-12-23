#include "HelpUi.h"
#include "ActionInput.h"

#include "imgui_internal.h" // ImHashStr

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>

#include "imgui.h"

namespace {

const float TOOLTIP_MAX_WIDTH = 560.0f; // не ширша за це і за вікно програми

// Розмір однієї клавіші-кнопки: текст + поля
ImVec2 keyCapSize(const std::string& key) {
    return ImVec2(ImGui::CalcTextSize(key.c_str()).x + 10.0f, ImGui::GetFrameHeight() - 2.0f);
}

float keyCapsWidth(const std::vector<std::string>& keys) {
    float w = 0.0f;
    const float plusW = ImGui::CalcTextSize("+").x + 6.0f;
    for (size_t i = 0; i < keys.size(); ++i) {
        w += keyCapSize(keys[i]).x;
        if (i + 1 < keys.size()) w += plusW;
    }
    return w;
}

// Щоб жоден рядок не переносився, але не більше TOOLTIP_MAX_WIDTH і вікна
float tooltipWidth(const HelpText& help) {
    float w = 0.0f;
    auto take = [&w](const std::string& text, const char* prefix = "") {
        if (text.empty()) return;
        float line = ImGui::CalcTextSize(text.c_str()).x;
        if (prefix[0] != 0) line += ImGui::CalcTextSize(prefix).x + ImGui::GetStyle().ItemSpacing.x;
        w = std::max(w, line);
    };
    take(help.title);
    take(help.what);
    take(help.more, "Higher:");
    take(help.less, "Lower:");
    take(help.note);
    if (!help.rows.empty()) {
        float nameW = 0.0f, valueW = 0.0f;
        for (const auto& row : help.rows) {
            nameW = std::max(nameW, ImGui::CalcTextSize(row.first.c_str()).x);
            valueW = std::max(valueW, ImGui::CalcTextSize(row.second.c_str()).x);
        }
        w = std::max(w, nameW + valueW + ImGui::GetStyle().CellPadding.x * 4.0f + 14.0f);
    }
    if (!help.keys.empty()) {
        float keysW = 0.0f, actionW = 0.0f;
        for (const KeyHint& hint : help.keys) {
            keysW = std::max(keysW, keyCapsWidth(hint.keys));
            actionW = std::max(actionW, ImGui::CalcTextSize(hint.action.c_str()).x);
        }
        // дві колонки таблиці, у кожної поля з обох боків
        w = std::max(w, keysW + actionW + ImGui::GetStyle().CellPadding.x * 4.0f + 2.0f);
    }
    const float limit = std::min(TOOLTIP_MAX_WIDTH, ImGui::GetMainViewport()->Size.x - 60.0f);
    return std::ceil(std::max(80.0f, std::min(w, limit)));
}

// Рядок "Higher: ..." / "Lower: ...": сірий підпис і текст
void effectRow(const char* label, const std::string& text) {
    if (text.empty()) return;
    ImGui::TextDisabled("%s", label);
    ImGui::SameLine();
    ImGui::TextWrapped("%s", text.c_str());
}

void tooltipBody(const HelpText& help) {
    const float width = tooltipWidth(help);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    if (!help.title.empty()) {
        ImGui::TextUnformatted(help.title.c_str());
        ImGui::Separator();
    }
    if (!help.what.empty()) ImGui::TextWrapped("%s", help.what.c_str());
    if (!help.more.empty() || !help.less.empty()) ImGui::Spacing();
    effectRow("Higher:", help.more);
    effectRow("Lower:", help.less);
    if (!help.rows.empty()) {
        // таблиця "назва - значення", назви сірі
        ImGui::Spacing();
        if (ImGui::BeginTable("##helpRows", 2, ImGuiTableFlags_SizingFixedFit)) {
            for (const auto& row : help.rows) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                if (row.first.empty() && row.second.empty()) {
                    ImGui::Dummy(ImVec2(1.0f, 4.0f)); // проміжок між групами
                    continue;
                }
                ImGui::TextDisabled("%s", row.first.c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::Dummy(ImVec2(6.0f, 0.0f));
                ImGui::SameLine(0.0f, 0.0f);
                ImGui::TextUnformatted(row.second.c_str());
            }
            ImGui::EndTable();
        }
    }
    if (!help.note.empty()) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", help.note.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::PopTextWrapPos();
    if (!help.keys.empty()) {
        if (!help.what.empty() || !help.note.empty()) ImGui::Spacing();
        HelpUi::keyTable("##helpKeys", help.keys, width, 0.03f); // ледь помітні смуги
    }
}

} // namespace

namespace {
float safeTop = 0.0f;    // висота смуги меню
float safeBottom = 0.0f; // висота статус-бару
}

void HelpUi::setSafeArea(float top, float bottom) {
    safeTop = top;
    safeBottom = bottom;
}

void HelpUi::tooltip(const HelpText& help) {
    if (help.empty()) return;
    // Місце рахуємо самі: ImGui не знає про меню і статус-бар
    // Розмір беремо з минулого кадру (у першому кадрі підказка ще невидима)
    static ImGuiID lastId = 0;
    static ImVec2 lastSize(0.0f, 0.0f);
    const ImGuiID id = ImHashStr(help.title.c_str(), 0, ImHashStr(help.what.c_str()));
    if (id == lastId && lastSize.x > 0.0f) {
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        const ImVec2 mouse = ImGui::GetMousePos();
        const float pad = 4.0f;
        const float minX = vp->Pos.x + pad, maxX = vp->Pos.x + vp->Size.x - pad;
        const float minY = vp->Pos.y + safeTop + pad, maxY = vp->Pos.y + vp->Size.y - safeBottom - pad;
        ImVec2 pos(mouse.x + 16.0f, mouse.y + 10.0f); // праворуч-нижче курсора
        if (pos.x + lastSize.x > maxX) pos.x = mouse.x - 12.0f - lastSize.x; // не влазить праворуч - ліворуч від курсора
        if (pos.x < minX) pos.x = std::max(minX, maxX - lastSize.x);
        if (pos.y + lastSize.y > maxY) pos.y = maxY - lastSize.y;            // не на статус-бар
        if (pos.y < minY) pos.y = minY;                                      // не на меню
        // якщо після зсувів накрила курсор - ставимо над ним або під ним
        const bool coversMouse = mouse.x >= pos.x && mouse.x <= pos.x + lastSize.x && mouse.y >= pos.y && mouse.y <= pos.y + lastSize.y;
        if (coversMouse) {
            if (mouse.y - 10.0f - lastSize.y >= minY) pos.y = mouse.y - 10.0f - lastSize.y;
            else if (mouse.y + 18.0f + lastSize.y <= maxY) pos.y = mouse.y + 18.0f;
        }
        ImGui::SetNextWindowPos(pos);
    }
    // Звичайні відступи ImGui: підказка бере їх із місця виклику (у плеєрі свій FramePadding)
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 8.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 3.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(4.0f, 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(4.0f, 2.0f));
    if (ImGui::BeginTooltip()) {
        tooltipBody(help);
        lastId = id;
        lastSize = ImGui::GetWindowSize();
        ImGui::EndTooltip();
    }
    ImGui::PopStyleVar(5);
}

void HelpUi::delayedTooltip(unsigned int id, bool hovered, const HelpText& help) {
    static unsigned int hotId = 0;
    static double hotSince = 0.0;
    const double DELAY = 0.45, FADE = 0.18;
    if (!hovered) {
        if (hotId == id) hotId = 0;
        return;
    }
    const double now = ImGui::GetTime();
    if (hotId != id) {
        hotId = id;
        hotSince = now;
    }
    const double shown = now - hotSince - DELAY;
    if (shown <= 0.0) return;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * static_cast<float>(std::min(1.0, shown / FADE)));
    tooltip(help);
    ImGui::PopStyleVar();
}

void HelpUi::textTip(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    // Затримка рахується від кадру, де цей текст попросили вперше
    static unsigned int hotId = 0;
    static double hotSince = 0.0;
    static int lastFrame = -10;
    const double DELAY = 0.45, FADE = 0.18;
    const unsigned int id = ImHashStr(buf);
    const int frame = ImGui::GetFrameCount();
    const double now = ImGui::GetTime();
    if (id != hotId || frame > lastFrame + 1) {
        hotId = id;
        hotSince = now;
    }
    lastFrame = frame;
    const double shown = now - hotSince - DELAY;
    if (shown <= 0.0) return;
    HelpText help;
    help.what = buf;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * static_cast<float>(std::min(1.0, shown / FADE)));
    tooltip(help);
    ImGui::PopStyleVar();
}

void HelpUi::marker(const HelpText& help) {
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered()) tooltip(help);
}

void HelpUi::keyCaps(const std::vector<std::string>& keys) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 fill = ImGui::GetColorU32(ImGuiCol_FrameBg);
    const ImU32 border = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    const ImU32 textCol = ImGui::GetColorU32(ImGuiCol_Text);
    for (size_t i = 0; i < keys.size(); ++i) {
        const ImVec2 size = keyCapSize(keys[i]);
        ImGui::Dummy(size);
        const ImVec2 a = ImGui::GetItemRectMin();
        const ImVec2 b = ImGui::GetItemRectMax();
        dl->AddRectFilled(a, b, fill, 3.0f);
        dl->AddRect(a, b, border, 3.0f);
        const ImVec2 textSize = ImGui::CalcTextSize(keys[i].c_str());
        dl->AddText(ImVec2(a.x + (size.x - textSize.x) * 0.5f, a.y + (size.y - textSize.y) * 0.5f), textCol, keys[i].c_str());
        if (i + 1 < keys.size()) {
            ImGui::SameLine(0.0f, 3.0f);
            // "+" на висоті тексту в клавіші
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(ImGui::CalcTextSize("+").x, size.y));
            dl->AddText(ImVec2(p.x, p.y + (size.y - textSize.y) * 0.5f), border, "+");
            ImGui::SameLine(0.0f, 3.0f);
        }
    }
}

void HelpUi::keyTable(const char* id, const std::vector<KeyHint>& hints, float width, float stripeAlpha) {
    // stripeAlpha > 0: рядки через один зі світлішим фоном
    ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoSavedSettings;
    const bool striped = stripeAlpha > 0.0f;
    if (striped) {
        flags |= ImGuiTableFlags_RowBg | ImGuiTableFlags_PadOuterX;
        // темна заливка сильніша: на темному тлі чорне помітне слабше, ніж біле
        ImGui::PushStyleColor(ImGuiCol_TableRowBg, ImVec4(0.0f, 0.0f, 0.0f, std::min(1.0f, stripeAlpha * 6.0f)));
        ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, ImVec4(1.0f, 1.0f, 1.0f, stripeAlpha));
    }
    if (!ImGui::BeginTable(id, 2, flags, ImVec2(width, 0.0f))) {
        if (striped) ImGui::PopStyleColor(2);
        return;
    }
    ImGui::TableSetupColumn("keys", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("action", ImGuiTableColumnFlags_WidthStretch);
    for (const KeyHint& hint : hints) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        keyCaps(hint.keys);
        ImGui::TableNextColumn();
        // текст на висоті тексту в клавішах
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - 2.0f - ImGui::GetTextLineHeight()) * 0.5f);
        ImGui::TextWrapped("%s", hint.action.c_str());
    }
    ImGui::EndTable();
    if (striped) ImGui::PopStyleColor(2);
}

int HelpUi::keyLine(const std::vector<KeyHint>& hints, float maxWidth) {
    // Рядок малюється цілком через ImDrawList і займає місце одного рядка тексту
    // клавіші трохи вищі за текст і виступають порівну вгору і вниз
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float lineH = ImGui::GetTextLineHeight();
    const float capY = start.y - (ImGui::GetFrameHeight() - 2.0f - lineH) * 0.5f;
    const ImU32 fill = ImGui::GetColorU32(ImGuiCol_FrameBg);
    const ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    const ImU32 textCol = ImGui::GetColorU32(ImGuiCol_Text);
    const float gap = 14.0f; // проміжок між підказками
    const float plusW = ImGui::CalcTextSize("+").x;
    const float moreW = ImGui::CalcTextSize("+99").x;
    float used = 0.0f;
    int shown = 0;
    for (size_t i = 0; i < hints.size(); ++i) {
        const float width = keyCapsWidth(hints[i].keys) + 6.0f + ImGui::CalcTextSize(hints[i].action.c_str()).x;
        const float lead = (i > 0 ? gap : 0.0f);
        // останній підказці місце під "+N" не потрібне
        if (used + lead + width + (i + 1 < hints.size() ? gap + moreW : 0.0f) > maxWidth) {
            char more[16];
            std::snprintf(more, sizeof(more), "+%d", static_cast<int>(hints.size() - i));
            dl->AddText(ImVec2(start.x + used + lead, start.y), dim, more);
            used += lead + ImGui::CalcTextSize(more).x;
            break;
        }
        float x = start.x + used + lead;
        for (size_t k = 0; k < hints[i].keys.size(); ++k) {
            const std::string& key = hints[i].keys[k];
            const ImVec2 size = keyCapSize(key);
            const ImVec2 a(x, capY);
            const ImVec2 b(x + size.x, capY + size.y);
            dl->AddRectFilled(a, b, fill, 3.0f);
            dl->AddRect(a, b, dim, 3.0f);
            dl->AddText(ImVec2(x + 5.0f, start.y), textCol, key.c_str());
            x += size.x;
            if (k + 1 < hints[i].keys.size()) {
                dl->AddText(ImVec2(x + 3.0f, start.y), dim, "+");
                x += plusW + 6.0f;
            }
        }
        dl->AddText(ImVec2(x + 6.0f, start.y), dim, hints[i].action.c_str());
        used += lead + width;
        ++shown;
    }
    ImGui::Dummy(ImVec2(used, lineH));
    return shown;
}

namespace {

const float HINT_FADE_SECONDS = 0.45f; // скільки гасне підсвітка клавіші після відпускання

// Коли клавішу дії востаннє бачили натиснутою (ImGui::GetTime, с)
double& lastDownTime(Action action) {
    static std::array<double, static_cast<size_t>(Action::Count)> times = [] {
        std::array<double, static_cast<size_t>(Action::Count)> t;
        t.fill(-1000.0);
        return t;
    }();
    return times[static_cast<size_t>(action)];
}

// Яскравість підсвітки клавіші: 1 - натиснута зараз, далі до 0
float actionGlow(Action action) {
    const double now = ImGui::GetTime();
    if (ActionInput::uiDown(action)) lastDownTime(action) = now;
    const float age = static_cast<float>(now - lastDownTime(action));
    if (age >= HINT_FADE_SECONDS) return 0.0f;
    const float k = 1.0f - age / HINT_FADE_SECONDS;
    return k * k; // спершу гасне швидше, наприкінці повільніше
}

ImU32 mixColor(const ImVec4& a, const ImVec4& b, float t, float alpha) {
    return ImGui::GetColorU32(ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t,
                                     (a.w + (b.w - a.w) * t) * alpha));
}

float hintKeysWidth(const ActionHint& hint) {
    float w = 0.0f;
    for (size_t i = 0; i < hint.keys.size(); ++i) {
        w += keyCapsWidth(hint.keys[i]);
        if (i + 1 < hint.keys.size()) w += 2.0f; // клавіші групи впритул: [W][A][S][D]
    }
    // друга клавіша дії: "/" і ще один набір
    if (!hint.altKeys.empty()) w += ImGui::CalcTextSize("/").x + 10.0f + keyCapsWidth(hint.altKeys);
    return w;
}

} // namespace

int HelpUi::hintLine(const ActionHintLine& line, float maxWidth) {
    // Як і keyLine, малюється через ImDrawList
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float lineH = ImGui::GetTextLineHeight();
    const float capY = start.y - (ImGui::GetFrameHeight() - 2.0f - lineH) * 0.5f;
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImVec4 fillCol = style.Colors[ImGuiCol_FrameBg];
    const ImVec4 dimCol = style.Colors[ImGuiCol_TextDisabled];
    const ImVec4 textCol = style.Colors[ImGuiCol_Text];
    const ImVec4 accentCol = ImVec4(0.502f, 0.753f, 1.0f, 1.0f); // акцентний колір інтерфейсу (#80c0ff)
    const float gap = 14.0f;
    const float plusW = ImGui::CalcTextSize("+").x;
    const float moreW = ImGui::CalcTextSize("+99").x;

    // одна клавіша-кнопка, повертає ширину
    auto drawCap = [&](float x, const std::string& key, ImU32 fill, ImU32 border, ImU32 text) {
        const ImVec2 size = keyCapSize(key);
        dl->AddRectFilled(ImVec2(x, capY), ImVec2(x + size.x, capY + size.y), fill, 3.0f);
        dl->AddRect(ImVec2(x, capY), ImVec2(x + size.x, capY + size.y), border, 3.0f);
        dl->AddText(ImVec2(x + 5.0f, start.y), text, key.c_str());
        return size.x;
    };

    float used = 0.0f;

    // 1. До чого належать підказки: "Waypoint #3:"
    if (!line.title.empty()) {
        const std::string title = line.title + ":";
        dl->AddText(ImVec2(start.x, start.y), ImGui::GetColorU32(textCol), title.c_str());
        used += ImGui::CalcTextSize(title.c_str()).x + 10.0f;
    }

    // 2. Затиснуті модифікатори: яскраві, з двокрапкою
    if (!line.heldCaps.empty()) {
        for (const std::string& cap : line.heldCaps) {
            used += drawCap(start.x + used, cap, ImGui::GetColorU32(accentCol), ImGui::GetColorU32(accentCol),
                            ImGui::GetColorU32(ImVec4(0.05f, 0.07f, 0.10f, 1.0f))) + 3.0f;
        }
        dl->AddText(ImVec2(start.x + used, start.y), ImGui::GetColorU32(accentCol), ":");
        used += ImGui::CalcTextSize(":").x + 8.0f;
    }

    // одна підказка: клавіші і назва дії
    auto hintWidth = [&](const ActionHint& hint) {
        const float keysW = hintKeysWidth(hint);
        return keysW + (keysW > 0.0f ? 6.0f : 0.0f) + ImGui::CalcTextSize(hint.name.c_str()).x;
    };
    auto drawHint = [&](const ActionHint& hint, float x) {
        const float keysW = hintKeysWidth(hint);
        const float alpha = hint.enabled ? 1.0f : 0.4f;           // недоступна дія сіра
        const float tint = hint.accent ? 0.55f : 0.0f;            // легкий акцент для дії з модифікатором
        for (size_t k = 0; k < hint.keys.size(); ++k) {
            // у групи кожна клавіша світиться окремо
            float glow = 0.0f;
            if (hint.enabled) {
                if (hint.keys.size() == hint.actions.size()) glow = actionGlow(hint.actions[k]);
                else for (Action a : hint.actions) glow = std::max(glow, actionGlow(a));
            }
            const ImU32 fill = mixColor(fillCol, accentCol, glow * 0.85f, alpha);
            const ImU32 border = mixColor(dimCol, accentCol, std::max(glow, tint), alpha);
            const ImU32 capText = mixColor(textCol, ImVec4(0.05f, 0.07f, 0.10f, 1.0f), glow * 0.85f, alpha);
            const std::vector<std::string>& caps = hint.keys[k];
            for (size_t c = 0; c < caps.size(); ++c) {
                x += drawCap(x, caps[c], fill, border, capText);
                if (c + 1 < caps.size()) {
                    dl->AddText(ImVec2(x + 3.0f, start.y), mixColor(dimCol, dimCol, 0.0f, alpha), "+");
                    x += plusW + 6.0f;
                }
            }
            if (k + 1 < hint.keys.size()) x += 2.0f;
        }
        if (!hint.altKeys.empty()) {
            // друга клавіша тієї самої дії: [Space] / [P]
            float glow = 0.0f;
            if (hint.enabled) for (Action a : hint.actions) glow = std::max(glow, actionGlow(a));
            const ImU32 fill = mixColor(fillCol, accentCol, glow * 0.85f, alpha);
            const ImU32 border = mixColor(dimCol, accentCol, std::max(glow, tint), alpha);
            const ImU32 capText = mixColor(textCol, ImVec4(0.05f, 0.07f, 0.10f, 1.0f), glow * 0.85f, alpha);
            dl->AddText(ImVec2(x + 5.0f, start.y), mixColor(dimCol, dimCol, 0.0f, alpha), "/");
            x += ImGui::CalcTextSize("/").x + 10.0f;
            for (size_t c = 0; c < hint.altKeys.size(); ++c) {
                x += drawCap(x, hint.altKeys[c], fill, border, capText);
                if (c + 1 < hint.altKeys.size()) {
                    dl->AddText(ImVec2(x + 3.0f, start.y), mixColor(dimCol, dimCol, 0.0f, alpha), "+");
                    x += plusW + 6.0f;
                }
            }
        }
        if (hint.keys.empty() && hint.enabled) {
            // лишився сам модифікатор: клавіш немає, але згасання рахуємо
            for (Action a : hint.actions) actionGlow(a);
        }
        dl->AddText(ImVec2(x + (keysW > 0.0f ? 6.0f : 0.0f), start.y), mixColor(dimCol, accentCol, tint, alpha), hint.name.c_str());
    };

    // 3. Дії за важливістю. Cancel стоять останніми й не зникають:
    // місце під них відкладаємо наперед, решта йде за "+N"
    std::vector<const ActionHint*> normal, pinned;
    for (const ActionHint& hint : line.hints) (hint.pinned ? pinned : normal).push_back(&hint);
    float reserve = 0.0f;
    for (const ActionHint* hint : pinned) reserve += gap + hintWidth(*hint);

    int shown = 0;
    int dropped = 0;
    bool first = true;
    for (size_t i = 0; i < normal.size(); ++i) {
        const float width = hintWidth(*normal[i]);
        const float lead = first ? 0.0f : gap;
        const bool moreAfter = i + 1 < normal.size() || line.moreCount > 0;
        if (used + lead + width + (moreAfter ? gap + moreW : 0.0f) + reserve > maxWidth) {
            dropped = static_cast<int>(normal.size() - i);
            break;
        }
        drawHint(*normal[i], start.x + used + lead);
        used += lead + width;
        first = false;
        ++shown;
    }
    for (const ActionHint* hint : pinned) {
        const float lead = first ? 0.0f : gap;
        drawHint(*hint, start.x + used + lead);
        used += lead + hintWidth(*hint);
        first = false;
        ++shown;
    }
    // "+N" без жодної підказки перед ним не малюємо
    const int more = dropped + line.moreCount;
    if (more > 0 && (shown > 0 || dropped > 0)) {
        char text[16];
        std::snprintf(text, sizeof(text), "+%d", more);
        const float lead = first ? 0.0f : gap;
        dl->AddText(ImVec2(start.x + used + lead, start.y), ImGui::GetColorU32(dimCol), text);
        used += lead + ImGui::CalcTextSize(text).x;
    }
    ImGui::Dummy(ImVec2(used, lineH));
    return shown;
}

std::vector<KeyHint> HelpUi::hintRows(const ActionHintLine& line) {
    // Кожна дія окремим рядком, із повними клавішами з реєстру
    std::vector<KeyHint> rows;
    for (const ActionHint& hint : line.hints) {
        for (Action action : hint.actions) {
            KeyHint row;
            row.keys = actionKeyCaps(action);
            row.action = actionInfo(action).name;
            if (!hint.enabled) row.action += "  (not available now)";
            rows.push_back(row);
        }
    }
    return rows;
}

HelpText HelpUi::actionHelp(const char* title, const char* what, std::initializer_list<Action> actions) {
    HelpText help;
    const bool hasAction = actions.size() > 0;
    help.title = title ? title : (hasAction ? actionInfo(*actions.begin()).name : "");
    help.what = what ? what : (hasAction ? actionInfo(*actions.begin()).detail : "");
    for (Action action : actions) {
        const ActionInfo& info = actionInfo(action);
        help.keys.push_back(KeyHint{ bindingKeyCaps(info.key), info.name });
        if (!info.altKey.empty()) help.keys.push_back(KeyHint{ bindingKeyCaps(info.altKey), info.name });
    }
    return help;
}

void HelpUi::itemTip(const char* title, const char* what, std::initializer_list<Action> actions) {
    const HelpText help = actionHelp(title, what, actions);
    unsigned int id = ImGui::GetItemID();
    if (id == 0) id = ImGui::GetID(help.title.c_str()); // елемент без власного id (текст)
    delayedTooltip(id, ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled), help);
}
