#pragma once

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

// Стан розділів панелі, чиста логіка без ImGui
// Група - один список розділів. Ключ розділу "motion", ключ групи - шлях "robot/planner"

struct SectionGroupState {
    std::vector<std::string> order;  // ключі розділів у порядку користувача
    std::set<std::string> closed;    // згорнуті розділи
    // Зведення заголовка: розділ -> ключі закріплених параметрів
    // Розділу немає = показується набір за замовчуванням із коду
    std::map<std::string, std::set<std::string>> pins;

    bool operator==(const SectionGroupState& other) const {
        return order == other.order && closed == other.closed && pins == other.pins;
    }
};

// Чи показується параметр у зведенні розділу (byDefault - чи є він у наборі з коду)
inline bool sectionFieldPinned(const SectionGroupState& state, const std::string& section, const std::string& field, bool byDefault) {
    const auto it = state.pins.find(section);
    if (it == state.pins.end()) return byDefault;
    return it->second.count(field) > 0;
}

// Перша зміна починається з набору за замовчуванням
inline void toggleSectionPin(SectionGroupState& state, const std::string& section, const std::string& field,
                             const std::vector<std::string>& defaults) {
    auto it = state.pins.find(section);
    if (it == state.pins.end()) {
        it = state.pins.emplace(section, std::set<std::string>(defaults.begin(), defaults.end())).first;
    }
    if (it->second.count(field) > 0) it->second.erase(field);
    else it->second.insert(field);
}

// Прибирає невідомі ключі й повтори, нові розділи дописує в кінець
// Повертає нові ключі
inline std::vector<std::string> sanitizeSectionOrder(std::vector<std::string>& order, const std::vector<std::string>& keys) {
    std::vector<std::string> kept;
    for (const std::string& key : order) {
        const bool known = std::find(keys.begin(), keys.end(), key) != keys.end();
        const bool repeated = std::find(kept.begin(), kept.end(), key) != kept.end();
        if (known && !repeated) kept.push_back(key);
    }
    std::vector<std::string> added;
    for (const std::string& key : keys) {
        if (std::find(kept.begin(), kept.end(), key) == kept.end()) {
            kept.push_back(key);
            added.push_back(key);
        }
    }
    order = kept;
    return added;
}

// what стає на місце target, решта зсувається. false, якщо нічого не змінилось
inline bool moveSection(std::vector<std::string>& order, const std::string& what, const std::string& target) {
    const auto from = std::find(order.begin(), order.end(), what);
    const auto to = std::find(order.begin(), order.end(), target);
    if (from == order.end() || to == order.end() || from == to) return false;
    const size_t toIndex = static_cast<size_t>(to - order.begin());
    order.erase(from);
    order.insert(order.begin() + static_cast<std::ptrdiff_t>(toIndex), what);
    return true;
}

// Усі групи одного вікна / панелі
struct SectionStore {
    std::map<std::string, SectionGroupState> groups;

    SectionGroupState& group(const std::string& id) { return groups[id]; }

    // Expand all / Collapse all для всіх груп, які вже малювались
    void setAllOpen(bool open) {
        for (auto& entry : groups) {
            entry.second.closed.clear();
            if (!open) entry.second.closed.insert(entry.second.order.begin(), entry.second.order.end());
        }
    }
    // Те саме для панелі з вкладеними групами ("sim.robot", "sim.robot/planner")
    void setAllOpen(const std::string& panel, bool open) {
        for (auto& entry : groups) {
            const std::string& id = entry.first;
            const bool inPanel = id == panel || (id.size() > panel.size() && id.compare(0, panel.size(), panel) == 0 && id[panel.size()] == '/');
            if (!inPanel) continue;
            entry.second.closed.clear();
            if (!open) entry.second.closed.insert(entry.second.order.begin(), entry.second.order.end());
        }
    }
    bool operator==(const SectionStore& other) const { return groups == other.groups; }
    // Порядок розділів як у коді, стан згорнуто лишається
    void resetOrder() {
        for (auto& entry : groups) entry.second.order.clear();
    }
};
