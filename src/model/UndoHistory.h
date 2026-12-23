#pragma once

#include <cstddef>
#include <vector>

// Історія станів для Undo / Redo: зберігаємо цілі знімки, а не окремі дії
// observe(стан) записує новий крок, якщо стан змінився. State потребує operator==
template <typename State>
class UndoHistory {
private:
    std::vector<State> states; // від найстарішого
    size_t current = 0;        // де ми зараз
    size_t limit;              // максимум станів, найстаріші забуваємо

public:
    explicit UndoHistory(size_t maxStates = 100) : limit(maxStates < 2 ? 2 : maxStates) {}

    bool empty() const { return states.empty(); }

    // Починаємо історію заново з цього стану
    void reset(const State& state) {
        states.assign(1, state);
        current = 0;
    }

    // true - записали новий крок. Крок після Undo відкидає все, що було для Redo
    bool observe(const State& state) {
        if (states.empty()) {
            reset(state);
            return false;
        }
        if (states[current] == state) return false;
        states.erase(states.begin() + static_cast<std::ptrdiff_t>(current) + 1, states.end());
        states.push_back(state);
        ++current;
        if (states.size() > limit) {
            states.erase(states.begin());
            --current;
        }
        return true;
    }

    bool canUndo() const { return !states.empty() && current > 0; }
    bool canRedo() const { return !states.empty() && current + 1 < states.size(); }
    size_t undoCount() const { return states.empty() ? 0 : current; }
    size_t redoCount() const { return states.empty() ? 0 : states.size() - 1 - current; }

    // nullptr - історія порожня
    const State* now() const { return states.empty() ? nullptr : &states[current]; }

    // Крок назад / уперед: повертає стан для відновлення або nullptr
    const State* undo() {
        if (!canUndo()) return nullptr;
        --current;
        return &states[current];
    }
    const State* redo() {
        if (!canRedo()) return nullptr;
        ++current;
        return &states[current];
    }
};
