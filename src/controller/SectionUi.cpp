#include "SectionUi.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <utility>

#include "imgui.h"
#include "imgui_internal.h"

namespace {

// Розділ, вміст якого зараз малюється (стек від зовнішнього до найглибшого)
// Потрібен рядкам параметрів для меню закріплення у зведенні
struct OpenSection {
    SectionGroupState* state = nullptr;
    std::string key, title;
    std::string path;                      // ключ групи + "/" + ключ розділу
    std::vector<std::string> allKeys;      // що розділ уміє показати у зведенні
    std::vector<std::string> defaultKeys;  // що показує за замовчуванням
};
std::vector<OpenSection> openSections;

// Тексти значень від самих рядків (SectionField::value): шлях розділу -> (ключ рядка, текст)
std::map<std::string, std::vector<std::pair<std::string, std::string>>> rememberedValues;
std::string lastFieldKey, lastFieldLabel; // рядок останнього виклику label()
int silentDepth = 0;                      // > 0: вміст розділу проходиться тихо, лише заради текстів значень

void rememberValue(const std::string& valueText) {
    if (lastFieldKey.empty()) return;
    std::string text = lastFieldLabel;
    for (char& ch : text) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a'); // зведення пишеться малими: "max speed 300 px/s"
    }
    text += " " + valueText;
    // рядок належить усім розділам, у яких стоїть
    for (const OpenSection& section : openSections) {
        auto& items = rememberedValues[section.path];
        bool found = false;
        for (auto& item : items) {
            if (item.first == lastFieldKey) {
                item.second = text;
                found = true;
            }
        }
        if (!found) items.emplace_back(lastFieldKey, text);
    }
}

// Обрізає текст до ширини width і ставить "...". Порожній, коли не влазить навіть "..."
std::string fitText(const std::string& text, float width) {
    if (ImGui::CalcTextSize(text.c_str()).x <= width) return text;
    const float dotsW = ImGui::CalcTextSize("...").x;
    if (dotsW > width) return std::string();
    size_t len = text.size();
    while (len > 0) {
        --len;
        while (len > 0 && (static_cast<unsigned char>(text[len]) & 0xC0) == 0x80) --len; // не різати символ UTF-8 навпіл
        if (ImGui::CalcTextSize(text.c_str(), text.c_str() + len).x + dotsW <= width) break;
    }
    while (len > 0 && text[len - 1] == ' ') --len;
    return text.substr(0, len) + "...";
}

ImU32 withAlpha(ImU32 color, float alpha) {
    const float a = static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(alpha, 0.0f, 1.0f);
    return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a) << IM_COL32_A_SHIFT);
}

// Останні fade пікселів перед rightEdge плавно стають прозорими
// true, якщо текст не вмістився
bool drawFadedText(ImDrawList* dl, ImVec2 pos, ImU32 color, const char* text, float rightEdge, float fade = 22.0f) {
    if (pos.x + ImGui::CalcTextSize(text).x <= rightEdge) {
        dl->AddText(pos, color, text);
        return false;
    }
    const int firstVertex = dl->VtxBuffer.Size;
    dl->PushClipRect(ImVec2(pos.x, pos.y - 2.0f), ImVec2(rightEdge, pos.y + ImGui::GetTextLineHeight() + 2.0f), true);
    dl->AddText(pos, color, text);
    dl->PopClipRect();
    // прозорість вершин літер: 0 на краю, 1 за fade px до нього
    for (int i = firstVertex; i < dl->VtxBuffer.Size; ++i) {
        ImDrawVert& v = dl->VtxBuffer[i];
        v.col = withAlpha(v.col, (rightEdge - v.pos.x) / fade);
    }
    return true;
}

// ---- Текст зведення з кольорами ----
// Колір записаний як "#RRGGBB", на екрані замість нього квадратик
bool isHexDigit(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
}

// Чи стоїть у text з позиції pos запис "#RRGGBB", rgb отримує три байти
bool colorCodeAt(const std::string& text, size_t pos, int rgb[3]) {
    if (pos + 7 > text.size() || text[pos] != '#') return false;
    for (size_t i = 1; i <= 6; ++i) {
        if (!isHexDigit(text[pos + i])) return false;
    }
    if (pos + 7 < text.size() && isHexDigit(text[pos + 7])) return false; // довше число - не колір
    for (int i = 0; i < 3; ++i) rgb[i] = std::stoi(text.substr(pos + 1 + static_cast<size_t>(i) * 2, 2), nullptr, 16);
    return true;
}

float swatchSide() {
    return std::floor(ImGui::GetTextLineHeight() * 0.72f);
}

// Малює текст зведення і повертає ширину, з dl == nullptr лише рахує
float summaryText(ImDrawList* dl, float x, float y, ImU32 color, const std::string& text) {
    const float startX = x;
    size_t from = 0;
    auto flush = [&](size_t to) { // звичайний текст від from до to
        if (to <= from) return;
        const char* begin = text.c_str() + from;
        const char* end = text.c_str() + to;
        if (dl) dl->AddText(ImVec2(x, y), color, begin, end);
        x += ImGui::CalcTextSize(begin, end).x;
    };
    for (size_t i = 0; i < text.size(); ++i) {
        int rgb[3];
        if (!colorCodeAt(text, i, rgb)) continue;
        flush(i);
        const float side = swatchSide();
        if (dl) {
            const float top = std::floor(y + (ImGui::GetTextLineHeight() - side) * 0.5f) + 1.0f;
            const ImVec2 a(std::floor(x), top), b(std::floor(x) + side, top + side);
            const ImU32 alpha = color & IM_COL32_A_MASK; // квадратик тьмяніє разом із текстом
            dl->AddRectFilled(a, b, (IM_COL32(rgb[0], rgb[1], rgb[2], 0) & ~IM_COL32_A_MASK) | alpha, 2.0f);
            dl->AddRect(a, b, color, 2.0f); // рамка, щоб темний колір не зливався з тлом
        }
        x += side;
        i += 6;
        from = i + 1;
    }
    flush(text.size());
    return x - startX;
}

float summaryTextWidth(const std::string& text) {
    return summaryText(nullptr, 0.0f, 0.0f, 0, text);
}

// Рядок, що біжить: текст, ширший за поле, їде справа наліво по колу
// біля країв поля літери стають прозорими
void drawMarquee(ImDrawList* dl, float left, float right, float y, ImU32 color, const std::string& text) {
    const float SPEED = 22.0f;   // px за секунду
    const float FADE = 16.0f;    // ширина прозорого краю, px
    const std::string piece = text + "     ";
    const float pieceW = summaryTextWidth(piece);
    const float shift = static_cast<float>(std::fmod(ImGui::GetTime() * SPEED, static_cast<double>(pieceW)));
    const int firstVertex = dl->VtxBuffer.Size;
    dl->PushClipRect(ImVec2(left, y - 2.0f), ImVec2(right, y + ImGui::GetTextLineHeight() + 2.0f), true);
    for (float x = left - shift; x < right; x += pieceW) {
        summaryText(dl, x, y, color, piece);
    }
    dl->PopClipRect();
    for (int i = firstVertex; i < dl->VtxBuffer.Size; ++i) {
        ImDrawVert& v = dl->VtxBuffer[i];
        v.col = withAlpha(v.col, std::min(v.pos.x - left, right - v.pos.x) / FADE);
    }
}

// Підказка із затримкою DELAY і плавною появою
void delayedTooltip(ImGuiID id, bool hovered, const std::string& text) {
    static ImGuiID hotId = 0;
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
    HelpUi::textTip("%s", text.c_str());
    ImGui::PopStyleVar();
}

bool contains(const std::vector<std::string>& list, const std::string& value) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

} // namespace

SectionGroup::SectionGroup(const std::string& groupId, SectionStore& sectionStore, const SectionUiOptions& uiOptions, int depth)
    : id(groupId), store(sectionStore), options(uiOptions), level(depth) {}

void SectionGroup::add(const std::string& key, const std::string& title, const std::vector<SectionSummaryItem>& summary,
                       const std::function<void()>& body, bool defaultOpen) {
    Item item;
    item.key = key;
    item.title = title;
    item.summary = summary;
    item.body = body;
    item.defaultOpen = defaultOpen;
    items.push_back(item);
}

void SectionGroup::addToggle(const std::string& key, const std::string& title, bool* toggle,
                             const std::vector<SectionSummaryItem>& summary, const std::function<void()>& body,
                             const SectionExtras& extras) {
    add(key, title, summary, body, false); // налаштування шару спочатку згорнуті
    items.back().toggle = toggle;
    items.back().extras = extras;
}

void SectionGroup::addEx(const std::string& key, const std::string& title, const std::vector<SectionSummaryItem>& summary,
                         const std::function<void()>& body, const SectionExtras& extras, bool defaultOpen) {
    add(key, title, summary, body, defaultOpen);
    items.back().extras = extras;
}

void SectionGroup::render() {
    SectionGroupState& state = store.group(id);

    // порядок користувача узгоджується з наявними розділами
    std::vector<std::string> keys;
    for (const Item& item : items) keys.push_back(item.key);
    for (const std::string& added : sanitizeSectionOrder(state.order, keys)) {
        for (const Item& item : items) {
            if (item.key == added && !item.defaultOpen) state.closed.insert(added);
        }
    }

    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // свій тип payload у кожної групи: кинути можна лише на розділ тієї самої групи
    char payloadType[32];
    std::snprintf(payloadType, sizeof(payloadType), "SEC_%08X", ImHashStr(id.c_str()));

    std::string moveWhat, moveTarget; // виконується після циклу, щоб не міняти список під час малювання
    std::string openedNow;            // розкритий цього кадру (для accordion)
    const std::vector<std::string> order = state.order; // копія: стан може змінитися всередині body
    auto placeOf = [&order](const std::string& key) {
        return std::find(order.begin(), order.end(), key) - order.begin();
    };
    const ImU32 dropCol = ImGui::GetColorU32(ImGuiCol_DragDropTarget);

    ImGui::PushID(id.c_str());
    for (const std::string& key : order) {
        const Item* item = nullptr;
        for (const Item& candidate : items) if (candidate.key == key) item = &candidate;
        if (!item) continue;
        bool open = item->extras.alwaysOpen || state.closed.count(key) == 0;
        const bool canToggle = item->body && !item->extras.alwaysOpen;

        ImGui::PushID(key.c_str());
        // ---- заголовок: одна кнопка на всю ширину ----
        const float width = std::max(40.0f, ImGui::GetContentRegionAvail().x);
        const float height = ImGui::GetFrameHeight();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const ImVec2 q(p.x + width, p.y + height);
        const float gripW = options.gripOnly ? 20.0f : 0.0f;
        const ImRect gripRect(ImVec2(q.x - gripW, p.y), q);

        const bool clicked = ImGui::InvisibleButton("##header", ImVec2(width, height));
        const ImGuiID headerId = ImGui::GetItemID();
        const bool headerHovered = ImGui::IsItemHovered();
        const bool headerActive = ImGui::IsItemActive();
        if (!item->extras.tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            HelpUi::textTip("%s", item->extras.tooltip.c_str());
        }
        // клацання = натиснули і відпустили, не потягнувши
        // галочка: квадрат ліворуч, окремого елемента ImGui немає
        const float boxSize = std::floor(height - 6.0f);
        const ImRect boxRect(ImVec2(p.x + 4.0f, p.y + 3.0f), ImVec2(p.x + 4.0f + boxSize, p.y + 3.0f + boxSize));
        const float lead = item->toggle ? boxSize + 4.0f : 0.0f; // зсув знака і назви
        const bool onBox = item->toggle && boxRect.Contains(io.MouseClickedPos[0]);
        const bool justClicked = clicked && io.MouseDragMaxDistanceSqr[0] < 16.0f;
        if (justClicked && onBox) {
            *item->toggle = !*item->toggle;
        } else if (justClicked && canToggle) {
            open = !open;
            if (open) {
                state.closed.erase(key);
                openedNow = key;
            } else {
                state.closed.insert(key);
            }
        }
        // Ціль перетягування. Смуга показує, куди стане розділ: над цим чи під його вмістом
        bool dropLineBelow = false;
        if (ImGui::BeginDragDropTarget()) {
            const ImGuiDragDropFlags flags = ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(payloadType, flags)) {
                const std::string what(static_cast<const char*>(payload->Data));
                if (what != key) {
                    const bool movingDown = placeOf(what) < placeOf(key);
                    if (payload->IsDelivery()) {
                        moveWhat = what;
                        moveTarget = key;
                    } else if (movingDown) {
                        dropLineBelow = true;
                    } else {
                        dl->AddLine(ImVec2(p.x, p.y - 2.0f), ImVec2(q.x, p.y - 2.0f), dropCol, 2.0f);
                    }
                }
            }
            ImGui::EndDragDropTarget();
        }
        // Джерело перетягування - сам заголовок, з gripOnly лише коли натиснули на "::"
        const bool pressedOnGrip = gripRect.Contains(io.MouseClickedPos[0]);
        if (!options.gripOnly || pressedOnGrip) {
            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoHoldToOpenOthers)) {
                ImGui::SetDragDropPayload(payloadType, key.c_str(), key.size() + 1);
                ImGui::TextUnformatted(item->title.c_str());
                ImGui::EndDragDropSource();
            }
        }
        const bool gripHovered = options.gripOnly && headerHovered && gripRect.Contains(io.MousePos);
        if (gripHovered) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);

        // ---- малювання заголовка ----
        // розділи панелі кольором заголовків ImGui, підрозділи спокійнішим тлом
        ImVec4 bg = ImGui::GetStyleColorVec4(level == 0 ? ImGuiCol_Header : ImGuiCol_FrameBg);
        if (level >= 2) bg.w *= 0.6f;
        if (headerActive) bg = ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive);
        else if (headerHovered) bg = ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered);
        dl->AddRectFilled(p, q, ImGui::GetColorU32(bg), 3.0f);

        const ImU32 textCol = ImGui::GetColorU32(ImGuiCol_Text);
        const ImU32 dimCol = ImGui::GetColorU32(ImGuiCol_TextDisabled);
        const float textY = p.y + (height - ImGui::GetTextLineHeight()) * 0.5f;
        const float signX = p.x + 8.0f + lead;
        if (canToggle) dl->AddText(ImVec2(signX, textY), dimCol, open ? "-" : "+");
        const float titleX = p.x + 24.0f + lead;
        if (item->toggle) {
            const bool boxHovered = headerHovered && boxRect.Contains(io.MousePos);
            // вимкнений: темний квадрат без рамки
            // увімкнений: без заливки, лише галочка
            if (!*item->toggle) {
                dl->AddRectFilled(boxRect.Min, boxRect.Max, ImGui::GetColorU32(ImGuiCol_WindowBg), 2.0f);
            }
            if (*item->toggle) {
                const float pad = std::max(1.0f, std::floor(boxSize / 6.0f));
                ImGui::RenderCheckMark(dl, ImVec2(boxRect.Min.x + pad, boxRect.Min.y + pad), ImGui::GetColorU32(ImGuiCol_CheckMark), boxSize - pad * 2.0f);
            }
            if (boxHovered && !ImGui::IsDragDropActive()) HelpUi::textTip(*item->toggle ? "Hide layer" : "Show layer");
        }
        float rightEdge = q.x - 8.0f - gripW;
        // значок (?) біля правого краю, зведення стає лівіше
        // лише в розкритого розділу
        if (open && !item->extras.help.empty()) {
            const char* mark = "(?)";
            const float markW = ImGui::CalcTextSize(mark).x;
            const ImRect markRect(ImVec2(rightEdge - markW - 3.0f, p.y), ImVec2(rightEdge + 3.0f, q.y));
            const bool markHovered = headerHovered && !ImGui::IsDragDropActive() && markRect.Contains(io.MousePos);
            dl->AddText(ImVec2(rightEdge - markW, textY), markHovered ? textCol : dimCol, mark);
            if (markHovered) HelpUi::tooltip(item->extras.help);
            rightEdge -= markW + 8.0f;
        }

        // зведення = закріплені значення розділу в порядку коду
        std::vector<std::string> defaultKeys, allKeys, summaryTexts;
        for (const SectionSummaryItem& s : item->summary) {
            allKeys.push_back(s.key);
            if (s.byDefault) defaultKeys.push_back(s.key);
        }
        const bool wantSummary = item->extras.alwaysSummary || options.summaryMode == 2 || (options.summaryMode == 1 && !open);
        if (wantSummary) {
            for (const SectionSummaryItem& s : item->summary) {
                if (!s.text.empty() && sectionFieldPinned(state, key, s.key, s.byDefault)) summaryTexts.push_back(s.text);
            }
        }
        // Рядки, яких код розділу не назвав, але які дали свій текст (SectionField::value)
        // за замовчуванням не показуються
        const std::string path = id + "/" + key;
        bool silentNeeded = false; // згорнутий розділ із таким рядком: текст треба оновлювати
        {
            const std::vector<std::string> declared = allKeys;
            const auto pinIt = state.pins.find(key);
            if (pinIt != state.pins.end()) {
                for (const std::string& pinned : pinIt->second) silentNeeded = silentNeeded || !contains(declared, pinned);
            }
            const auto remembered = rememberedValues.find(path);
            if (remembered != rememberedValues.end()) {
                for (const auto& field : remembered->second) {
                    if (contains(allKeys, field.first)) continue;
                    allKeys.push_back(field.first);
                    if (wantSummary && !field.second.empty() && sectionFieldPinned(state, key, field.first, false)) {
                        summaryTexts.push_back(field.second);
                    }
                }
            }
        }
        std::string joined;
        for (const std::string& text : summaryTexts) joined += (joined.empty() ? "" : ", ") + text;

        // Поділ ширини між назвою і зведенням:
        // обидва влазять -> назва повністю, зведення біля правого краю
        // назва довга -> назві щонайменше 70 % ширини, зведенню решта
        // зведення вужче за 30 px не малюється
        const float avail = std::max(0.0f, rightEdge - titleX);
        const float gap = 14.0f; // проміжок між назвою і зведенням
        const float titleW = ImGui::CalcTextSize(item->title.c_str()).x;
        float titleRoom = avail;
        float summaryRoom = 0.0f;
        if (!joined.empty()) {
            const float summaryW = summaryTextWidth(joined);
            const float titleShown = std::min(titleW, std::max(avail * 0.7f, avail - gap - summaryW));
            summaryRoom = avail - titleShown - gap;
            if (summaryRoom >= 30.0f) titleRoom = titleShown;
            else summaryRoom = 0.0f;
        }
        const std::string shownTitle = fitText(item->title, titleRoom);
        dl->AddText(ImVec2(titleX, textY), (item->toggle && !*item->toggle) ? dimCol : textCol, shownTitle.c_str());
        // назву обрізано: наведення на три крапки показує її повністю
        if (shownTitle != item->title) {
            const float shownW = ImGui::CalcTextSize(shownTitle.c_str()).x;
            const float dotsW = ImGui::CalcTextSize("...").x;
            const ImRect dots(ImVec2(titleX + shownW - dotsW - 3.0f, p.y), ImVec2(titleX + shownW + 5.0f, q.y));
            delayedTooltip(headerId, headerHovered && !ImGui::IsDragDropActive() && dots.Contains(io.MousePos), item->title);
        }
        if (summaryRoom > 0.0f) {
            // влазить - біля правого краю, ні - біжить рядком
            const float joinedW = summaryTextWidth(joined);
            if (joinedW <= summaryRoom) {
                summaryText(dl, rightEdge - joinedW, textY, dimCol, joined);
            } else {
                drawMarquee(dl, rightEdge - summaryRoom, rightEdge, textY, dimCol, joined);
            }
        }
        if (options.gripOnly) {
            dl->AddText(ImVec2(q.x - gripW + 4.0f, textY), gripHovered ? textCol : dimCol, "::");
        }

        // ---- тихий прохід вмісту згорнутого розділу ----
        // Потрібен, щоб рядки оновили тексти для зведення. Вікно 1 x 1 px без миші,
        // стан розкладки батька (DC) після нього повертається.
        // Вікно лишається у списку дочірніх вікон батька: ImGui наприкінці кадру
        // звіряє цей список з активними вікнами (без запису - assert)
        if (!open && item->body && (silentNeeded || silentDepth > 0)) {
            OpenSection frame;
            frame.state = &state;
            frame.key = key;
            frame.title = item->title;
            frame.path = path;
            frame.allKeys = allKeys;
            frame.defaultKeys = defaultKeys;
            openSections.push_back(frame);
            if (silentDepth > 0) {
                item->body(); // уже всередині тихого вікна зовнішнього розділу
            } else {
                ImGuiWindow* parent = ImGui::GetCurrentWindow();
                const ImGuiWindowTempData savedLayout = parent->DC;
                ++silentDepth;
                ImGui::PushID(key.c_str());
                // далеко за екраном: інакше на місці розділу видно один піксель вмісту
                // положення курсора повертається разом із DC
                ImGui::SetCursorScreenPos(ImVec2(-20000.0f, -20000.0f));
                ImGui::BeginChild("##silentBody", ImVec2(1.0f, 1.0f), ImGuiChildFlags_None,
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoInputs
                                      | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
                ImGuiWindow* silentWindow = ImGui::GetCurrentWindow();
                item->body();
                ImGui::EndChild();
                ImGui::PopID();
                --silentDepth;
                parent->DC = savedLayout;
                if (silentWindow != parent) parent->DC.ChildWindows.push_back(silentWindow);
            }
            openSections.pop_back();
        }

        // ---- вміст ----
        if (open && item->body) {
            const float bodyTop = ImGui::GetCursorScreenPos().y;
            OpenSection frame;
            frame.state = &state;
            frame.key = key;
            frame.title = item->title;
            frame.path = path;
            frame.allKeys = allKeys;
            frame.defaultKeys = defaultKeys;
            openSections.push_back(frame);
            // з галочкою знак "-" зсунутий, тож і вміст зсуваємо: напрямна лінія йде від знака
            const float bodyIndent = options.indent + lead;
            if (!item->extras.noIndent) ImGui::Indent(bodyIndent);
            item->body();
            if (!item->extras.noIndent) ImGui::Unindent(bodyIndent);
            openSections.pop_back();
            if (options.guideLines && !item->extras.noIndent) {
                // лінія вниз від знака "-" до кінця вмісту
                const float lineX = std::floor(signX + ImGui::CalcTextSize("-").x * 0.5f) + 0.5f;
                const float bodyBottom = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y;
                dl->AddLine(ImVec2(lineX, bodyTop - 1.0f), ImVec2(lineX, bodyBottom), ImGui::GetColorU32(ImGuiCol_Border));
            }
            ImGui::Dummy(ImVec2(0.0f, 2.0f));
        }
        if (dropLineBelow) {
            const float y = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y * 0.5f;
            dl->AddLine(ImVec2(p.x, y), ImVec2(q.x, y), dropCol, 2.0f);
        }
        ImGui::PopID();
    }
    ImGui::PopID();

    // accordion: розкритий лишається один
    if (options.accordion && !openedNow.empty()) {
        for (const std::string& key : state.order) {
            if (key != openedNow) state.closed.insert(key);
        }
    }
    if (!moveWhat.empty()) moveSection(state.order, moveWhat, moveTarget);
}

// ---- Рядки параметрів ----

namespace {
HelpText pendingHelp; // довідка для наступного рядка (від SectionField::help)
HelpText rowHelp;     // довідка рядка, який малюється зараз

// Та сама довідка на самому елементі рядка, викликати одразу після нього
// поки елемент тягнуть, підказки немає (закривала б значення)
void controlHelp() {
    if (rowHelp.empty()) return;
    HelpUi::delayedTooltip(ImGui::GetItemID(), ImGui::IsItemHovered() && !ImGui::IsItemActive(), rowHelp);
}
}

void SectionField::help(const HelpText& text) {
    pendingHelp = text;
}

void SectionField::value(const char* fmt, ...) {
    char buf[160];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    rememberValue(buf);
}

void SectionField::valueOf(int index, const char* zeroSeparated) {
    // "A\0B\0C\0": кінець списку - порожня назва
    const char* name = zeroSeparated;
    for (int i = 0; i < index && *name; ++i) name += std::strlen(name) + 1;
    if (index >= 0 && *name) rememberValue(name);
}

void SectionField::valueColor(const float* rgb) {
    char buf[16];
    auto byte = [](float v) { return static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", byte(rgb[0]), byte(rgb[1]), byte(rgb[2]));
    rememberValue(buf);
}

float SectionField::label(const char* key, const char* text, const SectionUiOptions& options) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    lastFieldKey = key;
    lastFieldLabel = text;
    const HelpText help = pendingHelp;
    pendingHelp = HelpText();
    rowHelp = help;
    if (!rowHelp.empty() && rowHelp.title.empty()) rowHelp.title = text;
    // WorkRect не залежить від відступу розділу
    const float left = window->WorkRect.Min.x;
    const float right = window->WorkRect.Max.x;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    // Спільна межа - частка ширини панелі, але підпису гарантовано minLabel px:
    // на глибоких рівнях межа зсувається праворуч, а елемент вужчає
    const float shared = left + (right - left) * options.labelShare;
    const float controlX = std::floor(std::min(std::max(shared, p.x + options.minLabel + 6.0f), right - 24.0f));
    const float labelW = std::max(12.0f, controlX - 6.0f - p.x);
    const float height = ImGui::GetFrameHeight();

    // Тло рядка під курсором на всю ширину панелі, малюється першим
    if (silentDepth == 0 && ImGui::IsWindowHovered()) {
        const float gap = std::floor(ImGui::GetStyle().ItemSpacing.y * 0.5f); // рядки стикаються без щілин
        const ImRect row(ImVec2(left, p.y - gap), ImVec2(right, p.y + height + gap));
        if (row.Contains(ImGui::GetIO().MousePos)) {
            window->DrawList->AddRectFilled(row.Min, row.Max, ImGui::GetColorU32(ImGuiCol_Header, 0.35f), 3.0f);
        }
    }

    ImGui::PushID(key);
    // підпис - невидима кнопка: потрібні наведення і ПКМ
    ImGui::InvisibleButton("##label", ImVec2(labelW, height));
    const bool hovered = ImGui::IsItemHovered();
    const bool cut = drawFadedText(window->DrawList, ImVec2(p.x, p.y + ImGui::GetStyle().FramePadding.y),
                                   ImGui::GetColorU32(ImGuiCol_Text), text, p.x + labelW);
    if (!help.empty()) {
        // підпис із довідкою нічим не позначається, підказка із затримкою
        HelpUi::delayedTooltip(ImGui::GetItemID(), hovered, rowHelp);
    } else if (cut) {
        delayedTooltip(ImGui::GetItemID(), hovered, text);
    }

    if (ImGui::BeginPopupContextItem("##summaryMenu")) {
        // розділи, у зведенні яких можна показати значення: від найближчого до зовнішнього
        const std::string fieldKey(key);
        bool any = false, custom = false;
        for (int i = static_cast<int>(openSections.size()) - 1; i >= 0; --i) {
            OpenSection& section = openSections[static_cast<size_t>(i)];
            if (!contains(section.allKeys, fieldKey)) continue;
            any = true;
            custom = custom || section.state->pins.count(section.key) > 0;
            const bool pinned = sectionFieldPinned(*section.state, section.key, fieldKey, contains(section.defaultKeys, fieldKey));
            const std::string itemText = "Show in summary of \"" + section.title + "\"";
            if (ImGui::MenuItem(itemText.c_str(), nullptr, pinned)) {
                toggleSectionPin(*section.state, section.key, fieldKey, section.defaultKeys);
            }
        }
        if (!any) {
            ImGui::TextDisabled("This parameter has no summary text");
        } else {
            ImGui::Separator();
            if (ImGui::MenuItem("Reset these summaries to default", nullptr, false, custom)) {
                for (OpenSection& section : openSections) {
                    if (contains(section.allKeys, fieldKey)) section.state->pins.erase(section.key);
                }
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();

    ImGui::SameLine(controlX - window->Pos.x + window->Scroll.x, 0.0f);
    const float controlW = std::max(24.0f, right - controlX);
    ImGui::SetNextItemWidth(controlW);
    return controlW;
}

namespace {
const float POPUP_WIDTH = 200.0f;  // ширина поля і повзунка у віконці
}

bool SectionField::sliderFloat(const char* key, const char* text, float* value, float lo, float hi, const char* format,
                               const SectionUiOptions& options) {
    const float width = label(key, text, options);
    SectionField::value(format, static_cast<double>(*value));
    ImGui::PushID(key);
    bool changed = false;
    if (width >= options.compactWidth) {
        changed = ImGui::SliderFloat("##value", value, lo, hi, format, ImGuiSliderFlags_AlwaysClamp);
        controlHelp();
    } else {
        char shown[48];
        std::snprintf(shown, sizeof(shown), format, *value);
        if (ImGui::Button(shown, ImVec2(width, 0.0f))) ImGui::OpenPopup("##edit");
        controlHelp();
        if (ImGui::BeginPopup("##edit")) {
            ImGui::TextDisabled("%s", text);
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(); // одразу можна друкувати число
            ImGui::SetNextItemWidth(POPUP_WIDTH);
            if (ImGui::InputFloat("##number", value, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_AutoSelectAll)) {
                *value = std::clamp(*value, lo, hi);
                changed = true;
            }
            ImGui::SetNextItemWidth(POPUP_WIDTH);
            changed = ImGui::SliderFloat("##slider", value, lo, hi, format, ImGuiSliderFlags_AlwaysClamp) || changed;
            ImGui::EndPopup();
        }
    }
    ImGui::PopID();
    return changed;
}

bool SectionField::sliderInt(const char* key, const char* text, int* value, int lo, int hi, const SectionUiOptions& options) {
    const float width = label(key, text, options);
    SectionField::value("%d", *value);
    ImGui::PushID(key);
    bool changed = false;
    if (width >= options.compactWidth) {
        changed = ImGui::SliderInt("##value", value, lo, hi, "%d", ImGuiSliderFlags_AlwaysClamp);
        controlHelp();
    } else {
        char shown[32];
        std::snprintf(shown, sizeof(shown), "%d", *value);
        if (ImGui::Button(shown, ImVec2(width, 0.0f))) ImGui::OpenPopup("##edit");
        controlHelp();
        if (ImGui::BeginPopup("##edit")) {
            ImGui::TextDisabled("%s", text);
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(POPUP_WIDTH);
            if (ImGui::InputInt("##number", value, 0, 0, ImGuiInputTextFlags_AutoSelectAll)) {
                *value = std::clamp(*value, lo, hi);
                changed = true;
            }
            ImGui::SetNextItemWidth(POPUP_WIDTH);
            changed = ImGui::SliderInt("##slider", value, lo, hi, "%d", ImGuiSliderFlags_AlwaysClamp) || changed;
            ImGui::EndPopup();
        }
    }
    ImGui::PopID();
    return changed;
}

bool SectionField::combo(const char* key, const char* text, int* value, const char* const names[], int count,
                         const SectionUiOptions& options) {
    label(key, text, options);
    if (*value >= 0 && *value < count) SectionField::value("%s", names[*value]);
    ImGui::PushID(key);
    const bool changed = ImGui::Combo("##value", value, names, count);
    controlHelp();
    ImGui::PopID();
    return changed;
}

bool SectionField::checkbox(const char* key, const char* text, bool* value, const SectionUiOptions& options) {
    label(key, text, options);
    SectionField::value("%s", *value ? "on" : "off");
    ImGui::PushID(key);
    const bool changed = ImGui::Checkbox("##value", value);
    controlHelp();
    ImGui::PopID();
    return changed;
}
