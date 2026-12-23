#pragma once

#include <algorithm>
#include <numeric>
#include <vector>

// порядок відвідування точок з найменшою довжиною маршруту
// cost[i][j] - довжина шляху від i до j: 0 - старт (робот), 1..n - точки
// до EXACT_LIMIT точок - повний перебір (8! = 40320), далі найближчий сусід
namespace RouteOrder {

constexpr int EXACT_LIMIT = 8;

using CostTable = std::vector<std::vector<float>>;

// довжина маршруту: старт -> точки по порядку (-> перша, якщо returnToFirst)
inline float routeCost(const CostTable& cost, const std::vector<int>& order, bool returnToFirst) {
    float total = 0.0f;
    size_t prev = 0; // рядок таблиці: 0 - старт, далі номер точки + 1
    for (int point : order) {
        const size_t next = static_cast<size_t>(point) + 1;
        total += cost[prev][next];
        prev = next;
    }
    if (returnToFirst && order.size() >= 2) {
        total += cost[prev][static_cast<size_t>(order.front()) + 1];
    }
    return total;
}

// найближчий сусід: щоразу до найближчої не відвіданої точки
inline std::vector<int> nearestNeighbourOrder(const CostTable& cost) {
    const int n = static_cast<int>(cost.size()) - 1;
    std::vector<int> order;
    std::vector<bool> used(static_cast<size_t>(std::max(n, 0)), false);
    size_t prev = 0;
    for (int step = 0; step < n; ++step) {
        int best = -1;
        for (int i = 0; i < n; ++i) {
            if (used[static_cast<size_t>(i)]) continue;
            if (best < 0 || cost[prev][static_cast<size_t>(i) + 1] < cost[prev][static_cast<size_t>(best) + 1]) best = i;
        }
        used[static_cast<size_t>(best)] = true;
        order.push_back(best);
        prev = static_cast<size_t>(best) + 1;
    }
    return order;
}

inline std::vector<int> shortestOrder(const CostTable& cost, bool returnToFirst) {
    const int n = static_cast<int>(cost.size()) - 1;
    if (n <= 0) return {};
    if (n > EXACT_LIMIT) return nearestNeighbourOrder(cost);

    // повний перебір від порядку 0,1,2,...
    // новий порядок лише якщо помітно коротший
    std::vector<int> order(static_cast<size_t>(n));
    std::iota(order.begin(), order.end(), 0);
    std::vector<int> best = order;
    float bestCost = routeCost(cost, order, returnToFirst);
    while (std::next_permutation(order.begin(), order.end())) {
        const float c = routeCost(cost, order, returnToFirst);
        if (c < bestCost - 1e-3f) {
            bestCost = c;
            best = order;
        }
    }
    return best;
}

} // namespace RouteOrder
