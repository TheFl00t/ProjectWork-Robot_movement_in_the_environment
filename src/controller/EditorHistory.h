#pragma once

#include <string>
#include "Scene.h"
#include "../model/RouteFile.h"
#include "../model/UndoHistory.h"

// Знімок карти (арена, перешкоди, спавн) і маршруту
// Поточне місце робота сюди не входить
struct EditorSnapshot {
    std::string map; // карта як текст JSON, те саме що у файлі
    RouteData route;

    bool operator==(const EditorSnapshot& other) const {
        return map == other.map && sameRouteContent(route, other.route);
    }
};

// Знімки для Undo / Redo редактора карти
class EditorHistory {
public:
    // Поточний стан сцени
    static EditorSnapshot capture(Scene& scene);

    // Повертаємо сцену до знімка. Якщо карта та сама, перешкоди не перебудовуємо
    // false - знімок не прочитався, сцена лишилась як була
    static bool restore(Scene& scene, const EditorSnapshot& snapshot, std::string* error = nullptr);

    // Що змінилося між знімками, текст для Log
    static std::string describe(const EditorSnapshot& older, const EditorSnapshot& newer);
};
