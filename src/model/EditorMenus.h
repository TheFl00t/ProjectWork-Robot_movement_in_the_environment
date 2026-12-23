#pragma once

#include <string>
#include <vector>
#include "ActionRegistry.h"
#include "CommandSearch.h"

// Два меню редактора карти біля курсора: контекстне (ПКМ) і Add (Shift+A)
// Додавання об'єктів є лише в меню Add, у контекстному таких рядків немає

// === Меню Add ===

enum class AddKind { Rectangle, Circle, Waypoint };

struct AddItem {
    AddKind kind;
    const char* name;
    const char* detail; // одне речення, що з'явиться на карті
};

// Усе, що вміє додавати меню Add
inline const std::vector<AddItem>& addMenuItems() {
    static const std::vector<AddItem> items = {
        { AddKind::Rectangle, "Rectangle", "A rectangle obstacle with the size and look set for the Rectangle tool." },
        { AddKind::Circle, "Circle", "A circle obstacle with the size and look set for the Circle tool." },
        { AddKind::Waypoint, "Waypoint", "A new point at the end of the route. Only inside the arena." },
    };
    return items;
}

// Номери рядків меню Add після фільтра, пошук той самий, що в палітрі команд
inline std::vector<size_t> filterAddItems(const std::string& query) {
    std::vector<CommandEntry> entries;
    for (const AddItem& item : addMenuItems()) {
        CommandEntry e;
        e.id = std::string("add.") + item.name;
        e.category = "Add";
        e.name = item.name;
        e.detail = item.detail;
        entries.push_back(e);
    }
    return rankCommands(entries, query, {});
}

// === Контекстне меню ===

// Що лежить під курсором або що вибрано в редакторі
enum class EditorObjectKind { None, Waypoint, Robot, Spawn, Obstacle, Arena };

inline bool editorObjectHasHeading(EditorObjectKind kind) {
    return kind == EditorObjectKind::Robot || kind == EditorObjectKind::Spawn;
}

// Місце - об'єкт-точка, на який можна точно перенести інший (як у Move to...)
inline bool editorObjectIsPlace(EditorObjectKind kind) {
    return kind == EditorObjectKind::Waypoint || kind == EditorObjectKind::Robot || kind == EditorObjectKind::Spawn;
}

enum class ContextCommand {
    Separator,
    MoveSelectedHere,        // вибраний об'єкт на це місце
    MoveSelectedHereHeading, // те саме разом із курсом (пара робот - спавн)
    MoveRobotHere,
    MoveSpawnHere,
    Select,                  // вибрати об'єкт під курсором
    MoveTo,                  // режим Move to... для об'єкта під курсором
    Duplicate,
    Frame,                   // камера на об'єкт
    Delete,
    Deselect,
    FitArena
};

struct ContextRow {
    ContextCommand command = ContextCommand::Separator;
    std::string label;
    Action action = Action::Count; // дія реєстру з тією самою клавішею, Count - клавіші немає
    bool enabled = true;
};

struct ContextMenuInput {
    EditorObjectKind target = EditorObjectKind::None;   // об'єкт під курсором, None - порожнє місце
    EditorObjectKind selected = EditorObjectKind::None; // що вибрано зараз
    std::string selectedName;                           // його назва, як у списку Objects
    bool sameObject = false;                            // під курсором саме вибраний об'єкт
    bool pointInArena = true;                           // місце призначення лежить в арені (для точки маршруту)
};

// Вибраний об'єкт (не арену) можна перенести сюди, для пари робот - спавн ще й з курсом
// Над об'єктом дії над ним, Delete сірий для робота, спавна й арени
// Над порожнім місцем: поставити робота / спавн, зняти вибір, показати арену
inline std::vector<ContextRow> buildContextMenu(const ContextMenuInput& in) {
    std::vector<ContextRow> rows;
    auto add = [&rows](ContextCommand command, const std::string& label, Action action = Action::Count, bool enabled = true) {
        rows.push_back(ContextRow{ command, label, action, enabled });
    };
    const bool hasSelection = in.selected != EditorObjectKind::None;
    const bool movable = hasSelection && in.selected != EditorObjectKind::Arena && !in.sameObject;
    // точку маршруту за межі арени не виносять
    const bool moveAllowed = in.selected != EditorObjectKind::Waypoint || in.pointInArena;

    if (in.target != EditorObjectKind::None) {
        if (movable) {
            add(ContextCommand::MoveSelectedHere, "Move " + in.selectedName + " Here", Action::Count, moveAllowed);
            if (editorObjectHasHeading(in.selected) && editorObjectHasHeading(in.target)) {
                add(ContextCommand::MoveSelectedHereHeading, "Move " + in.selectedName + " Here With Heading");
            }
            add(ContextCommand::Separator, "");
        }
        if (!in.sameObject) add(ContextCommand::Select, "Select");
        if (editorObjectIsPlace(in.target)) add(ContextCommand::MoveTo, "Move To...");
        if (in.target == EditorObjectKind::Obstacle) add(ContextCommand::Duplicate, "Duplicate", Action::EditorDuplicate);
        if (in.target == EditorObjectKind::Arena) add(ContextCommand::FitArena, "Fit Arena", Action::CameraFit);
        else add(ContextCommand::Frame, "Frame", Action::EditorFrame);
        add(ContextCommand::Delete, "Delete", Action::EditorDelete,
            in.target == EditorObjectKind::Obstacle || in.target == EditorObjectKind::Waypoint);
        return rows;
    }

    // порожнє місце
    if (hasSelection && in.selected != EditorObjectKind::Arena) {
        add(ContextCommand::MoveSelectedHere, "Move " + in.selectedName + " Here", Action::Count, moveAllowed);
    }
    if (in.selected != EditorObjectKind::Robot) add(ContextCommand::MoveRobotHere, "Move [Robot] Here");
    if (in.selected != EditorObjectKind::Spawn) add(ContextCommand::MoveSpawnHere, "Move [Spawn] Point Here");
    add(ContextCommand::Separator, "");
    add(ContextCommand::Deselect, "Deselect", Action::EditorDeselect, hasSelection);
    add(ContextCommand::FitArena, "Fit Arena", Action::CameraFit);
    return rows;
}
