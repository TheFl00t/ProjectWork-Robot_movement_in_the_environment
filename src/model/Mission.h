#pragma once

#include "WaypointSettings.h"

#include <glm/glm.hpp>
#include <algorithm>
#include <numeric>
#include <vector>

struct Waypoint {
    glm::vec2 pos = glm::vec2(0.0f);
    bool visited = false;   // вже відвідана на цьому колі
    WaypointSettings settings; // параметри руху до точки, пауза в ній
};

// Послідовність цільових точок. points - список користувача,
// visitOrder - порядок об'їзду (номери точок зі списку).
// Після поточної робот їде до наступної не відвіданої за visitOrder, по колу
class Mission {
public:
    std::vector<Waypoint> points;
    std::vector<int> visitOrder;
    int currentIndex = 0;    // точка, до якої робот їде зараз або поїде після старту
    bool loop = false;       // після останньої точки нове коло
    bool autoOrder = false;  // Shortest route: порядок об'їзду обирає програма
    bool pinned = false;     // поточну точку обрав користувач, програма її не замінює
    bool finished = false;   // усі точки пройдено (до нового старту або зміни списку)
    int completedLoops = 0;  // повних кіл зроблено
    int reachedCount = 0;    // точок досягнуто з моменту старту
    int draggingIndex = -1;  // точка, яку тягнуть мишею (-1 - жодної)
    int hoveredIndex = -1;   // точка під курсором
    int selectedIndex = -1;  // вибрана точка

    bool empty() const { return points.empty(); }
    int size() const { return static_cast<int>(points.size()); }
    bool validIndex(int index) const { return index >= 0 && index < size(); }

    glm::vec2 pointPos(int index) const {
        return validIndex(index) ? points[static_cast<size_t>(index)].pos : glm::vec2(0.0f);
    }

    // Куди зараз їхати (порожній список - нуль)
    glm::vec2 currentGoal() const { return pointPos(currentIndex); }

    bool isVisited(int index) const { return validIndex(index) && points[static_cast<size_t>(index)].visited; }

    int visitedCount() const {
        return static_cast<int>(std::count_if(points.begin(), points.end(), [](const Waypoint& w) { return w.visited; }));
    }
    int unvisitedCount() const { return size() - visitedCount(); }

    bool hasOwnSettings(int index) const { return validIndex(index) && points[static_cast<size_t>(index)].settings.hasOwn(); }

    // Точка знову з параметрами профілю і без паузи
    void resetSettings(int index) {
        if (validIndex(index)) points[static_cast<size_t>(index)].settings = WaypointSettings{};
    }

    // Усі точки отримують налаштування точки from
    void copySettingsToAll(int from) {
        if (!validIndex(from)) return;
        const WaypointSettings source = points[static_cast<size_t>(from)].settings;
        for (Waypoint& w : points) w.settings = source;
    }

    // Місце точки в порядку об'їзду (з нуля) або -1
    int orderPosition(int index) const {
        for (size_t k = 0; k < visitOrder.size(); ++k) {
            if (visitOrder[k] == index) return static_cast<int>(k);
        }
        return -1;
    }

    bool orderMatchesList() const {
        for (size_t k = 0; k < visitOrder.size(); ++k) {
            if (visitOrder[k] != static_cast<int>(k)) return false;
        }
        return true;
    }

    // Порядок об'їзду = порядок списку
    void useListOrder() {
        visitOrder.resize(points.size());
        std::iota(visitOrder.begin(), visitOrder.end(), 0);
    }

    // Нова точка в кінець списку і порядку об'їзду
    void append(const glm::vec2& p) {
        reopen();
        Waypoint w;
        w.pos = p;
        points.push_back(w);
        visitOrder.push_back(size() - 1);
    }

    void clear() {
        points.clear();
        visitOrder.clear();
        currentIndex = 0;
        pinned = false;
        finished = false;
        completedLoops = 0;
        reachedCount = 0;
        draggingIndex = -1;
        hoveredIndex = -1;
        selectedIndex = -1;
    }

    // Спочатку: всі точки не відвідані, поточна - перша за порядком
    void restart() {
        clearVisited();
        currentIndex = visitOrder.empty() ? 0 : visitOrder.front();
        pinned = false;
        finished = false;
        completedLoops = 0;
        reachedCount = 0;
    }

    // Список змінили після завершення місії: позначки відвідано знімаються
    void reopen() {
        if (finished) clearVisited();
        finished = false;
    }

    // Користувач обрав поточну точку, інші лишаються як були
    void setCurrent(int index) {
        if (!validIndex(index)) return;
        reopen();
        points[static_cast<size_t>(index)].visited = false;
        currentIndex = index;
        pinned = true;
    }

    // Прибирає точку. Якщо це поточна - поточною стає наступна не відвідана
    void removeAt(int index) {
        if (!validIndex(index)) return;
        reopen();
        const bool wasCurrent = (index == currentIndex);
        const int pos = orderPosition(index);
        int next = wasCurrent ? nextUnvisitedAfter(pos, index) : currentIndex;
        // не відвіданих немає: просто наступна точка порядку
        if (next < 0 && size() >= 2) next = visitOrder[static_cast<size_t>((pos + 1) % size())];

        points.erase(points.begin() + index);
        visitOrder.erase(visitOrder.begin() + pos);
        for (int& v : visitOrder) {
            if (v > index) --v;   // номери після прибраної зсунулись на один
        }
        if (next > index) --next;
        currentIndex = std::max(next, 0);
        if (wasCurrent) pinned = false;
        draggingIndex = -1;
        hoveredIndex = -1;
        // вибір прибраної точки знімається
        if (selectedIndex == index) selectedIndex = -1;
        else if (selectedIndex > index) --selectedIndex;
        if (unvisitedCount() == 0) clearVisited(); // лишились тільки відвідані -> маршрут заново
    }

    // Переставляє точку у списку з from на to, поточною лишається та сама точка.
    // Без Shortest route порядок об'їзду змінюється разом зі списком
    void movePoint(int from, int to) {
        if (!validIndex(from) || !validIndex(to) || from == to) return;
        reopen();
        // newIndex[i] - новий номер точки, яка стояла на місці i
        std::vector<int> listed(points.size());
        std::iota(listed.begin(), listed.end(), 0);
        listed.erase(listed.begin() + from);
        listed.insert(listed.begin() + to, from);
        std::vector<int> newIndex(points.size());
        for (size_t place = 0; place < listed.size(); ++place) newIndex[static_cast<size_t>(listed[place])] = static_cast<int>(place);

        const Waypoint moved = points[static_cast<size_t>(from)];
        points.erase(points.begin() + from);
        points.insert(points.begin() + to, moved);
        for (int& v : visitOrder) v = newIndex[static_cast<size_t>(v)];
        currentIndex = newIndex[static_cast<size_t>(currentIndex)];
        if (validIndex(selectedIndex)) selectedIndex = newIndex[static_cast<size_t>(selectedIndex)];
        hoveredIndex = -1;
        if (!autoOrder) useListOrder();
    }

    // Список переставляється за порядком об'їзду
    void applyOrderToList() {
        if (orderMatchesList()) return;
        std::vector<Waypoint> sorted;
        for (int v : visitOrder) sorted.push_back(points[static_cast<size_t>(v)]);
        currentIndex = std::max(orderPosition(currentIndex), 0);
        if (validIndex(selectedIndex)) selectedIndex = orderPosition(selectedIndex);
        hoveredIndex = -1;
        points = sorted;
        useListOrder();
        draggingIndex = -1;
    }

    // Поточну точку досягнуто, true - є наступна (перша не відвідана по колу).
    // Всі відвідані: з loop нове коло, без loop місія завершена
    bool advance() {
        if (points.empty()) return false;
        ++reachedCount;
        pinned = false;
        if (validIndex(currentIndex)) points[static_cast<size_t>(currentIndex)].visited = true;
        const int pos = std::max(orderPosition(currentIndex), 0);
        const int next = nextUnvisitedAfter(pos, -1);
        if (next >= 0) {
            currentIndex = next;
            return true;
        }

        if (loop && size() >= 2) { // коло з однієї точки не має сенсу
            ++completedLoops;
            clearVisited();
            currentIndex = visitOrder[static_cast<size_t>((pos + 1) % size())];
            return true;
        }
        finished = true;
        currentIndex = visitOrder.front();
        return false;
    }

    // Номер точки під курсором (у межах clickRadius) або -1, з накладених - пізніша
    int hitTest(const glm::vec2& worldPos, float clickRadius = 15.0f) const {
        for (int i = size() - 1; i >= 0; --i) {
            if (glm::distance(worldPos, points[static_cast<size_t>(i)].pos) <= clickRadius) return i;
        }
        return -1;
    }

private:
    void clearVisited() {
        for (Waypoint& w : points) w.visited = false;
    }

    // Перша не відвідана точка після orderPos (по колу), skip пропускаємо, нема: -1
    int nextUnvisitedAfter(int orderPos, int skip) const {
        const int n = size();
        for (int k = 1; k <= n; ++k) {
            const int index = visitOrder[static_cast<size_t>((orderPos + k) % n)];
            if (index != skip && !points[static_cast<size_t>(index)].visited) return index;
        }
        return -1;
    }
};
