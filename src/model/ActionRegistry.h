#pragma once

// Реєстр дій програми та їхніх клавіш: підказки й меню беруть клавішу звідси
// Нова дія = значення в Action (перед Count) + рядок у actionTable() на тому ж місці

#include <string>
#include <vector>

// Клавіша або кнопка миші (свій перелік, бо модель не знає про GLFW та ImGui)
enum class InputKey {
    None, // лише модифікатор
    A, B, D, F, O, P, Q, R, S, T, V, W, Y, Z,
    Space, Enter, Tab, Escape, Delete, Backspace, Home, Up, Down, F11, Period, LeftBracket, RightBracket,
    Backquote, // клавіша ` ліворуч від 1
    MouseLeft, MouseRight, MouseMiddle, Wheel
};

// Біти, щоб можна було поєднувати
enum InputMod : unsigned {
    ModNone = 0,
    ModCtrl = 1,
    ModShift = 2,
    ModAlt = 4
};

enum class InputGesture {
    Press,
    Hold,        // поки клавішу тримають
    Click,
    DoubleClick,
    Drag,        // натиснути й тягнути
    Scroll       // колесо миші
};

struct ActionBinding {
    unsigned mods = ModNone;
    InputKey key = InputKey::None;
    InputGesture gesture = InputGesture::Press;

    bool empty() const { return key == InputKey::None && mods == ModNone; }
    bool operator==(const ActionBinding& other) const {
        return mods == other.mods && key == other.key && gesture == other.gesture;
    }
};

// Область, де дія працює. Якщо клавіша має кілька дій, спрацьовує найвужча активна область
enum class ActionScope {
    Global,
    MapView,        // камера над картою
    SimMap,         // карта в Simulation
    SimManual,      // ручне керування
    SimWaypoint,    // курсор над точкою маршруту
    SimHud,
    TimeScaleField, // поле швидкості часу в плеєрі
    WaypointList,   // список точок у панелі Route
    Replay,         // повтор прогону експерименту
    Editor,         // Map Editor: клавіші
    EditorSelect,   // Map Editor: миша з інструментом Select
    EditorPlace,    // Map Editor: інструмент, що ставить об'єкт
    EditorMoveTo,   // вибір цілі для Move to...
    ObjectList,     // список Objects у панелі Map
    TelemetryPlot,  // графік Telemetry
    Chart,          // діаграма в Results -> Charts
    ChartBoxZoom,   // збільшення рамкою
    ChartExport,    // вікно Save chart image
    ResultsTable,   // таблиці Summary / Runs
    Experiments,
    Panels,         // заголовки панелей, бічні вкладки
    Menus,          // відкрите меню або список
    Palette,
    Pie,            // відкрите pie-меню
    Count
};

// Дії, які в статус-барі йдуть одним записом
enum class ActionGroup {
    None,
    Drive,     // W A S D
    TimeScale  // [ ]
};

// Чи показувати дію в рядку підказок статус-бару
enum class HintLevel {
    Essential, // завжди: жест без кнопки чи пункту меню, вихід з тимчасового стану
    Extended,  // лише в режимі All або поки тримають модифікатор
    Never      // ніколи (загальні правила типу Esc)
};

enum class Action {
    // Global
    ModePie, ToggleInterface, ToggleFullscreen, OpenMap, SaveMap, CommandPalette,
    // MapView
    CameraZoom, CameraPan, CameraFit, ViewPie, PanelsPie,
    // SimMap
    SetTarget, AddWaypoint, MoveTarget, ToggleTask, PauseTime, StepTime, TimeSlower, TimeFaster, TimeNormal, ResetRun,
    DeselectPoint,
    // SimManual
    DriveForward, TurnLeft, DriveBackward, TurnRight,
    // SimWaypoint
    MovePoint, PointWindow, PointAsTarget,
    // SimHud
    MoveHud,
    // TimeScaleField
    ScaleDrag, ScalePrecise, ScaleSnap, ScaleType, ScalePresets,
    // WaypointList
    ListSelectPoint, ListDriveToPoint, ListReorderPoint,
    // Replay
    ReplayRestart,
    // Editor
    ToolSelect, ToolRectangle, ToolCircle, ToolSpawn, ToolWaypoint, ToolsPie, EditorDeselect, EditorDelete, EditorDuplicate, EditorFrame,
    EditorAddMenu, EditorContextMenu, EditorUndo, EditorRedo,
    // EditorSelect
    EditorPick, EditorMove, EditorDragCopy,
    // EditorPlace
    EditorPlaceObject,
    // EditorMoveTo
    MoveToConfirm, MoveToCancel,
    // ObjectList
    ObjListSelect, ObjListReorder,
    // TelemetryPlot
    PlotZoom, PlotZoomTime, PlotZoomValue, PlotPan, PlotFollow, PlotReset,
    // Chart
    ChartZoom, ChartZoomX, ChartZoomY, ChartPan, ChartReset, ChartFit, ChartBoxZoomStart, ChartRulersAll,
    ChartHighlightX, ChartBaseline,
    // ChartBoxZoom
    BoxZoomDraw, BoxZoomFreeRatio, BoxZoomCancel,
    // ChartExport
    ExportZoom, ExportZoomX, ExportZoomY, ExportPan, ExportCrop, ExportBaseline,
    // ResultsTable
    TableTickRows, TableTickRange, TableBaselineGroup,
    // Experiments
    SaveExperiment,
    // Panels
    PanelToggleDock, FlyoutClose,
    // Menus
    MenuClose,
    // Palette
    PaletteNext, PalettePrev, PaletteRun, PaletteClose,
    // Pie
    PieChoose, PieCancel,
    Count
};

struct ActionInfo {
    Action id;
    ActionScope scope;
    const char* name;    // 1-3 слова, з великої літери
    const char* detail;  // одне речення для Help -> Controls
    int priority;        // 0 - найважливіше
    HintLevel hint;
    ActionBinding key;
    ActionBinding altKey = ActionBinding(); // друга клавіша дії, якщо є
    ActionGroup group = ActionGroup::None;
};

// Короткі конструктори прив'язок
inline ActionBinding keyPress(InputKey key, unsigned mods = ModNone) { return ActionBinding{ mods, key, InputGesture::Press }; }
inline ActionBinding keyHold(InputKey key, unsigned mods = ModNone) { return ActionBinding{ mods, key, InputGesture::Hold }; }
inline ActionBinding mouseClick(InputKey key, unsigned mods = ModNone) { return ActionBinding{ mods, key, InputGesture::Click }; }
inline ActionBinding mouseDouble(InputKey key, unsigned mods = ModNone) { return ActionBinding{ mods, key, InputGesture::DoubleClick }; }
inline ActionBinding mouseDrag(InputKey key, unsigned mods = ModNone) { return ActionBinding{ mods, key, InputGesture::Drag }; }
inline ActionBinding wheelScroll(unsigned mods = ModNone) { return ActionBinding{ mods, InputKey::Wheel, InputGesture::Scroll }; }

// Порядок рядків = порядок значень Action
inline const std::vector<ActionInfo>& actionTable() {
    using K = InputKey;
    using S = ActionScope;
    using H = HintLevel;
    static const std::vector<ActionInfo> table = {
        // --- Global ---
        { Action::ModePie, S::Global, "Mode Pie", "The three modes around the cursor: hold the key, move the mouse towards a mode, release.", 6,
          H::Extended, keyPress(K::Tab) },
        { Action::ToggleInterface, S::Global, "Hide Interface", "Hide or show the panels and bars.", 7, H::Extended, keyPress(K::Tab, ModCtrl) },
        { Action::ToggleFullscreen, S::Global, "Fullscreen", "The program window over the whole screen, and back.", 9, H::Extended, keyPress(K::F11) },
        { Action::OpenMap, S::Global, "Open Map", "Open a map file.", 8, H::Extended, keyPress(K::O, ModCtrl) },
        { Action::SaveMap, S::Global, "Save Map", "Save the map.", 8, H::Extended, keyPress(K::S, ModCtrl) },
        { Action::CommandPalette, S::Global, "Command Palette", "Find a command, a map, a route or a profile by name and run it.", 3, H::Extended,
          keyPress(K::P, ModCtrl | ModShift) },

        // --- MapView ---
        { Action::CameraZoom, S::MapView, "Zoom", "Zoom the map at the cursor.", 4, H::Extended, wheelScroll() },
        { Action::CameraPan, S::MapView, "Pan", "Move the camera.", 4, H::Extended, mouseDrag(K::MouseMiddle) },
        { Action::CameraFit, S::MapView, "Fit Arena", "Fit the whole arena in the view.", 5, H::Extended, keyPress(K::F), keyPress(K::Home) },
        { Action::ViewPie, S::MapView, "View Pie", "Camera commands around the cursor: hold the key, move the mouse towards a command, release.", 6,
          H::Extended, keyPress(K::Backquote) },
        { Action::PanelsPie, S::MapView, "Panels Pie", "The panels of this mode around the cursor: hold the key, move the mouse towards a panel, release.", 6,
          H::Extended, keyPress(K::Q) },

        // --- SimMap ---
        { Action::SetTarget, S::SimMap, "Target", "Set the target of the autopilot.", 0, H::Essential, mouseClick(K::MouseRight) },
        { Action::AddWaypoint, S::SimMap, "Add Waypoint", "Add a waypoint to the end of the route.", 1, H::Essential, mouseClick(K::MouseRight, ModShift) },
        { Action::MoveTarget, S::SimMap, "Move Target", "Drag the target to another place.", 3, H::Essential, mouseDrag(K::MouseLeft) },
        { Action::ToggleTask, S::SimMap, "Go / Stop", "Start or stop the autopilot task.", 1, H::Extended, keyPress(K::Enter) },
        { Action::PauseTime, S::SimMap, "Pause", "Pause or resume the simulation time.", 2, H::Extended, keyPress(K::Space), keyPress(K::P) },
        { Action::StepTime, S::SimMap, "Step", "One fixed step (1/120 s) while paused.", 5, H::Extended, keyPress(K::Period) },
        { Action::TimeSlower, S::SimMap, "Slower", "Slower simulation time (down to x0.1).", 5, H::Extended, keyPress(K::LeftBracket), {}, ActionGroup::TimeScale },
        { Action::TimeFaster, S::SimMap, "Faster", "Faster simulation time (up to x10).", 5, H::Extended, keyPress(K::RightBracket), {}, ActionGroup::TimeScale },
        { Action::TimeNormal, S::SimMap, "Normal Speed", "Time scale back to x1.", 6, H::Extended, keyPress(K::Backspace) },
        { Action::ResetRun, S::SimMap, "Reset Run", "Robot back to the spawn point, clock to zero.", 2, H::Extended, keyPress(K::R, ModCtrl) },
        { Action::DeselectPoint, S::SimMap, "Deselect", "Close the waypoint window and remove the selection.", 7, H::Essential, keyPress(K::Escape) },

        // --- SimManual ---
        { Action::DriveForward, S::SimManual, "Forward", "Drive forwards.", 0, H::Essential, keyHold(K::W), {}, ActionGroup::Drive },
        { Action::TurnLeft, S::SimManual, "Turn Left", "Turn left.", 0, H::Essential, keyHold(K::A), {}, ActionGroup::Drive },
        { Action::DriveBackward, S::SimManual, "Backward", "Drive backwards.", 0, H::Essential, keyHold(K::S), {}, ActionGroup::Drive },
        { Action::TurnRight, S::SimManual, "Turn Right", "Turn right.", 0, H::Essential, keyHold(K::D), {}, ActionGroup::Drive },

        // --- SimWaypoint ---
        { Action::MovePoint, S::SimWaypoint, "Move Point", "Drag the waypoint to another place.", 0, H::Essential, mouseDrag(K::MouseLeft) },
        { Action::PointWindow, S::SimWaypoint, "Point Window", "Open the window of the waypoint: actions and own settings.", 1, H::Essential, mouseClick(K::MouseLeft, ModAlt) },
        { Action::PointAsTarget, S::SimWaypoint, "Set As Target", "Single target mode: drive to this waypoint only.", 2, H::Essential, mouseClick(K::MouseLeft) },

        // --- SimHud ---
        { Action::MoveHud, S::SimHud, "Move HUD", "Drag the HUD over the map.", 0, H::Essential, mouseDrag(K::MouseMiddle, ModAlt) },

        // --- TimeScaleField ---
        { Action::ScaleDrag, S::TimeScaleField, "Change", "Drag left or right to change the time scale.", 0, H::Essential, mouseDrag(K::MouseLeft) },
        { Action::ScalePrecise, S::TimeScaleField, "Precise", "Drag with small steps.", 2, H::Extended, mouseDrag(K::MouseLeft, ModAlt) },
        { Action::ScaleSnap, S::TimeScaleField, "Snap", "Drag over the fixed values x0.1 ... x10.", 2, H::Extended, mouseDrag(K::MouseLeft, ModShift) },
        { Action::ScaleType, S::TimeScaleField, "Type Value", "Type the time scale with the keyboard.", 1, H::Essential, mouseClick(K::MouseLeft, ModCtrl), mouseDouble(K::MouseLeft) },
        { Action::ScalePresets, S::TimeScaleField, "Presets", "Menu with the fixed values and Reset to x1.", 1, H::Essential, mouseClick(K::MouseRight) },

        // --- WaypointList ---
        { Action::ListSelectPoint, S::WaypointList, "Select", "Select the waypoint.", 1, H::Extended, mouseClick(K::MouseLeft) },
        { Action::ListDriveToPoint, S::WaypointList, "Drive Here", "Drive to this waypoint now; the others are visited after it.", 0, H::Essential, mouseDouble(K::MouseLeft) },
        { Action::ListReorderPoint, S::WaypointList, "Reorder", "Drag the row onto another row to change the order.", 2, H::Essential, mouseDrag(K::MouseLeft) },

        // --- Replay ---
        { Action::ReplayRestart, S::Replay, "Restart Replay", "Start the replayed run again from its start pose.", 0, H::Essential, keyPress(K::R, ModCtrl) },

        // --- Editor ---
        { Action::ToolSelect, S::Editor, "Select Tool", "Switch to the tool Select.", 3, H::Extended, keyPress(K::V) },
        { Action::ToolRectangle, S::Editor, "Rectangle Tool", "Switch to the tool that places a rectangle obstacle.", 3, H::Extended, keyPress(K::R) },
        { Action::ToolCircle, S::Editor, "Circle Tool", "Switch to the tool that places a circle obstacle.", 3, H::Extended, keyPress(K::O) },
        { Action::ToolSpawn, S::Editor, "Spawn Tool", "Switch to the tool that places the spawn point.", 3, H::Extended, keyPress(K::S) },
        { Action::ToolWaypoint, S::Editor, "Waypoint Tool", "Switch to the tool that adds waypoints.", 3, H::Extended, keyPress(K::W) },
        { Action::ToolsPie, S::Editor, "Tools Pie", "The editor tools around the cursor.", 4, H::Extended, keyPress(K::T) },
        { Action::EditorDeselect, S::Editor, "Deselect", "Remove the selection.", 4, H::Extended, keyPress(K::Escape) },
        { Action::EditorDelete, S::Editor, "Delete", "Delete the selected obstacle or waypoint.", 2, H::Extended, keyPress(K::Delete) },
        { Action::EditorDuplicate, S::Editor, "Duplicate", "Make a copy of the selected obstacle next to it.", 2, H::Extended, keyPress(K::D, ModCtrl) },
        { Action::EditorFrame, S::Editor, "Frame Selection", "Bring the selected object to the middle of the view.", 5, H::Extended, keyPress(K::F) },
        { Action::EditorAddMenu, S::Editor, "Add Menu", "A list of what can be added to the map, at the cursor; typing narrows it.", 2, H::Extended, keyPress(K::A, ModShift) },
        { Action::EditorContextMenu, S::Editor, "Context Menu", "Actions for the object under the cursor, or for the empty place.", 3, H::Extended, mouseClick(K::MouseRight) },
        { Action::EditorUndo, S::Editor, "Undo", "Take back the last change of the map or of the route.", 1, H::Extended, keyPress(K::Z, ModCtrl) },
        { Action::EditorRedo, S::Editor, "Redo", "Do again the change that Undo took back.", 1, H::Extended, keyPress(K::Y, ModCtrl), keyPress(K::Z, ModCtrl | ModShift) },

        // --- EditorSelect ---
        { Action::EditorPick, S::EditorSelect, "Select", "Select the object under the cursor.", 0, H::Essential, mouseClick(K::MouseLeft) },
        { Action::EditorMove, S::EditorSelect, "Move", "Drag the selected object.", 0, H::Essential, mouseDrag(K::MouseLeft) },
        { Action::EditorDragCopy, S::EditorSelect, "Drag A Copy", "Copy an obstacle and drag the copy.", 1, H::Essential, mouseDrag(K::MouseLeft, ModCtrl) },

        // --- EditorPlace ---
        { Action::EditorPlaceObject, S::EditorPlace, "Place", "Put the object of the tool on the map.", 0, H::Essential, mouseClick(K::MouseLeft) },

        // --- EditorMoveTo ---
        { Action::MoveToConfirm, S::EditorMoveTo, "Confirm", "Choose the object under the cursor as the target of the move.", 0, H::Essential, mouseClick(K::MouseLeft) },
        { Action::MoveToCancel, S::EditorMoveTo, "Cancel", "Leave the pick mode without moving.", 0, H::Essential, keyPress(K::Escape), mouseClick(K::MouseRight) },

        // --- ObjectList ---
        { Action::ObjListSelect, S::ObjectList, "Select", "Select the object of the row.", 0, H::Extended, mouseClick(K::MouseLeft) },
        { Action::ObjListReorder, S::ObjectList, "Reorder Waypoint", "Drag a waypoint row onto another waypoint row to change the route order.", 1, H::Essential, mouseDrag(K::MouseLeft) },

        // --- TelemetryPlot ---
        { Action::PlotZoom, S::TelemetryPlot, "Zoom", "Zoom both axes of the plot.", 0, H::Extended, wheelScroll() },
        { Action::PlotZoomTime, S::TelemetryPlot, "Zoom Time", "Zoom the time axis only.", 1, H::Extended, wheelScroll(ModShift) },
        { Action::PlotZoomValue, S::TelemetryPlot, "Zoom Value", "Zoom the value axis only.", 1, H::Extended, wheelScroll(ModCtrl) },
        { Action::PlotPan, S::TelemetryPlot, "Pan", "Move the view of the plot.", 0, H::Extended, mouseDrag(K::MouseMiddle) },
        { Action::PlotFollow, S::TelemetryPlot, "Follow Latest", "Follow the newest values again.", 2, H::Essential, keyPress(K::F) },
        { Action::PlotReset, S::TelemetryPlot, "Reset View", "Back to the default view of the plots.", 2, H::Essential, keyPress(K::R), mouseDouble(K::MouseLeft) },

        // --- Chart ---
        { Action::ChartZoom, S::Chart, "Zoom", "Zoom the chart around the cursor.", 0, H::Extended, wheelScroll() },
        { Action::ChartZoomX, S::Chart, "Zoom X", "Zoom the X axis only.", 2, H::Extended, wheelScroll(ModShift) },
        { Action::ChartZoomY, S::Chart, "Zoom Y", "Zoom the Y axis only.", 2, H::Extended, wheelScroll(ModCtrl) },
        { Action::ChartPan, S::Chart, "Pan", "Move the view of the chart.", 0, H::Extended, mouseDrag(K::MouseMiddle) },
        { Action::ChartReset, S::Chart, "Reset View", "Back to the whole chart.", 3, H::Extended, keyPress(K::R) },
        { Action::ChartFit, S::Chart, "Fit Data", "Fit the values and their spread marks in the view.", 3, H::Extended, keyPress(K::F) },
        { Action::ChartBoxZoomStart, S::Chart, "Box Zoom", "Then drag a rectangle: it becomes the view.", 3, H::Extended, keyPress(K::B, ModCtrl) },
        { Action::ChartRulersAll, S::Chart, "Show All Numbers", "While held: rulers from every point to the axes with the exact numbers.", 4, H::Extended, keyHold(K::None, ModAlt) },
        { Action::ChartHighlightX, S::Chart, "Highlight Value", "On a value under the X axis: it stays bright, the other values fade.", 2, H::Essential, mouseClick(K::MouseLeft, ModAlt) },
        { Action::ChartBaseline, S::Chart, "Baseline", "On a bar or a point: compare the others with it.", 1, H::Essential, mouseClick(K::MouseLeft) },

        // --- ChartBoxZoom ---
        { Action::BoxZoomDraw, S::ChartBoxZoom, "Draw Box", "Drag the rectangle that becomes the view.", 0, H::Essential, mouseDrag(K::MouseLeft) },
        { Action::BoxZoomFreeRatio, S::ChartBoxZoom, "Free Ratio", "Exactly the drawn box, without keeping the ratio of the axes.", 1, H::Essential, keyHold(K::None, ModAlt) },
        { Action::BoxZoomCancel, S::ChartBoxZoom, "Cancel", "Leave the box zoom.", 0, H::Essential, keyPress(K::Escape), mouseClick(K::MouseRight) },

        // --- ChartExport ---
        { Action::ExportZoom, S::ChartExport, "Zoom", "Zoom the chart inside the picture.", 0, H::Extended, wheelScroll() },
        { Action::ExportZoomX, S::ChartExport, "Zoom X", "Zoom the X axis only.", 2, H::Extended, wheelScroll(ModShift) },
        { Action::ExportZoomY, S::ChartExport, "Zoom Y", "Zoom the Y axis only.", 2, H::Extended, wheelScroll(ModCtrl) },
        { Action::ExportPan, S::ChartExport, "Pan", "Move the chart inside the picture.", 0, H::Extended, mouseDrag(K::MouseMiddle) },
        { Action::ExportCrop, S::ChartExport, "Crop / Resize", "Drag an edge of the chart to crop it, the border of the picture to resize it.", 1, H::Essential, mouseDrag(K::MouseLeft) },
        { Action::ExportBaseline, S::ChartExport, "Baseline", "On a bar or a point: the baseline of the picture.", 1, H::Essential, mouseClick(K::MouseLeft) },

        // --- ResultsTable ---
        { Action::TableTickRows, S::ResultsTable, "Tick Rows", "Hold the button and move over the tick boxes.", 1, H::Essential, mouseDrag(K::MouseLeft) },
        { Action::TableTickRange, S::ResultsTable, "Tick Range", "Tick all rows from the last ticked one to this one.", 1, H::Essential, mouseClick(K::MouseLeft, ModShift) },
        { Action::TableBaselineGroup, S::ResultsTable, "Baseline", "Make the group of this row the baseline.", 2, H::Essential, mouseClick(K::MouseLeft, ModCtrl) },

        // --- Experiments ---
        { Action::SaveExperiment, S::Experiments, "Save Experiment", "Save the experiment file.", 3, H::Extended, keyPress(K::S, ModCtrl) },

        // --- Panels ---
        { Action::PanelToggleDock, S::Panels, "Collapse / Dock", "On a panel tab or header: collapse it, or dock it back.", 5, H::Never, mouseDouble(K::MouseLeft) },
        { Action::FlyoutClose, S::Panels, "Close", "Hide the slid-out panel.", 5, H::Never, keyPress(K::Escape) },

        // --- Menus ---
        { Action::MenuClose, S::Menus, "Close Menu", "Close the open menu or drop-down list without choosing.", 5, H::Never, keyPress(K::Escape) },

        // --- Palette ---
        { Action::PaletteNext, S::Palette, "Next", "The next command of the list.", 1, H::Never, keyPress(K::Down) },
        { Action::PalettePrev, S::Palette, "Previous", "The previous command of the list.", 1, H::Never, keyPress(K::Up) },
        { Action::PaletteRun, S::Palette, "Run", "Run the chosen command.", 0, H::Never, keyPress(K::Enter) },
        { Action::PaletteClose, S::Palette, "Close", "Close the palette without running anything.", 2, H::Never, keyPress(K::Escape) },

        // --- Pie ---
        { Action::PieChoose, S::Pie, "Choose", "Run the command the cursor points at.", 0, H::Essential, mouseClick(K::MouseLeft) },
        { Action::PieCancel, S::Pie, "Cancel", "Close the pie menu without running anything.", 0, H::Essential, keyPress(K::Escape), mouseClick(K::MouseRight) },
    };
    return table;
}

inline const ActionInfo& actionInfo(Action action) {
    return actionTable()[static_cast<size_t>(action)];
}

// Назва клавіші для користувача
inline const char* inputKeyName(InputKey key) {
    switch (key) {
        case InputKey::None: return "";
        case InputKey::A: return "A";
        case InputKey::B: return "B";
        case InputKey::D: return "D";
        case InputKey::F: return "F";
        case InputKey::O: return "O";
        case InputKey::P: return "P";
        case InputKey::Q: return "Q";
        case InputKey::R: return "R";
        case InputKey::S: return "S";
        case InputKey::T: return "T";
        case InputKey::V: return "V";
        case InputKey::W: return "W";
        case InputKey::Y: return "Y";
        case InputKey::Z: return "Z";
        case InputKey::Space: return "Space";
        case InputKey::Enter: return "Enter";
        case InputKey::Tab: return "Tab";
        case InputKey::Escape: return "Esc";
        case InputKey::Delete: return "Delete";
        case InputKey::Backspace: return "Backspace";
        case InputKey::Home: return "Home";
        case InputKey::Up: return "Up";
        case InputKey::Down: return "Down";
        case InputKey::F11: return "F11";
        case InputKey::Period: return ".";
        case InputKey::LeftBracket: return "[";
        case InputKey::RightBracket: return "]";
        case InputKey::Backquote: return "`";
        case InputKey::MouseLeft: return "LMB";
        case InputKey::MouseRight: return "RMB";
        case InputKey::MouseMiddle: return "MMB";
        case InputKey::Wheel: return "Wheel";
    }
    return "";
}

inline const char* actionScopeName(ActionScope scope) {
    switch (scope) {
        case ActionScope::Global: return "Global";
        case ActionScope::MapView: return "Camera";
        case ActionScope::SimMap: return "Simulation";
        case ActionScope::SimManual: return "Manual control";
        case ActionScope::SimWaypoint: return "Waypoint on the map";
        case ActionScope::SimHud: return "HUD";
        case ActionScope::TimeScaleField: return "Time scale field";
        case ActionScope::ObjectList: return "Map Editor: Objects list";
        case ActionScope::WaypointList: return "Waypoint list";
        case ActionScope::Replay: return "Replay";
        case ActionScope::Editor: return "Map Editor";
        case ActionScope::EditorSelect: return "Map Editor: tool Select";
        case ActionScope::EditorPlace: return "Map Editor: placing tools";
        case ActionScope::EditorMoveTo: return "Move to";
        case ActionScope::TelemetryPlot: return "Telemetry plot";
        case ActionScope::Chart: return "Chart";
        case ActionScope::ChartBoxZoom: return "Box zoom";
        case ActionScope::ChartExport: return "Chart picture";
        case ActionScope::ResultsTable: return "Results table";
        case ActionScope::Experiments: return "Experiments";
        case ActionScope::Panels: return "Panels";
        case ActionScope::Menus: return "Menus and lists";
        case ActionScope::Palette: return "Command palette";
        case ActionScope::Pie: return "Pie menu";
        case ActionScope::Count: break;
    }
    return "";
}

// Назва групи: [W][A][S][D] Drive
inline const char* actionGroupName(ActionGroup group) {
    switch (group) {
        case ActionGroup::None: return "";
        case ActionGroup::Drive: return "Drive";
        case ActionGroup::TimeScale: return "Time Scale";
    }
    return "";
}

// Прив'язка як список клавіш: модифікатори, клавіша, для перетягування слово Drag
inline std::vector<std::string> bindingKeyCaps(const ActionBinding& binding) {
    std::vector<std::string> caps;
    if (binding.mods & ModCtrl) caps.push_back("Ctrl");
    if (binding.mods & ModShift) caps.push_back("Shift");
    if (binding.mods & ModAlt) caps.push_back("Alt");
    if (binding.gesture == InputGesture::DoubleClick && binding.key == InputKey::MouseLeft) {
        caps.push_back("Double-click");
    } else if (binding.key != InputKey::None) {
        caps.push_back(inputKeyName(binding.key));
    }
    if (binding.gesture == InputGesture::Drag) caps.push_back("Drag");
    return caps;
}

inline std::vector<std::string> actionKeyCaps(Action action) {
    return bindingKeyCaps(actionInfo(action).key);
}

// Прив'язка одним рядком для меню: "Ctrl+S"
inline std::string bindingKeyText(const ActionBinding& binding) {
    std::string text;
    for (const std::string& cap : bindingKeyCaps(binding)) {
        if (!text.empty()) text += "+";
        text += cap;
    }
    return text;
}

inline std::string actionKeyText(Action action) {
    return bindingKeyText(actionInfo(action).key);
}

// Усі дії області в порядку таблиці
inline std::vector<Action> actionsInScope(ActionScope scope) {
    std::vector<Action> result;
    for (const ActionInfo& info : actionTable()) {
        if (info.scope == scope) result.push_back(info.id);
    }
    return result;
}

inline std::vector<Action> actionsInGroup(ActionGroup group) {
    std::vector<Action> result;
    if (group == ActionGroup::None) return result;
    for (const ActionInfo& info : actionTable()) {
        if (info.group == group) result.push_back(info.id);
    }
    return result;
}

// Перевірка таблиці: місце рядка, назва, клавіша, без однакових клавіш в одній області
inline bool checkActionTable(std::string* error = nullptr) {
    auto fail = [error](const std::string& text) {
        if (error) *error = text;
        return false;
    };
    const std::vector<ActionInfo>& table = actionTable();
    if (table.size() != static_cast<size_t>(Action::Count)) {
        return fail("table has " + std::to_string(table.size()) + " rows, Action has " +
                    std::to_string(static_cast<int>(Action::Count)) + " values");
    }
    for (size_t i = 0; i < table.size(); ++i) {
        const ActionInfo& info = table[i];
        const std::string name = info.name ? info.name : "";
        const std::string row = "row " + std::to_string(i) + " (" + name + ")";
        if (static_cast<size_t>(info.id) != i) return fail(row + ": is not at the place of its Action value");
        if (name.empty()) return fail(row + ": no name");
        if (name.size() > 18) return fail(row + ": name is longer than 18 characters");
        if (name[0] < 'A' || name[0] > 'Z') return fail(row + ": name must start with a capital letter");
        if (!info.detail || std::string(info.detail).empty()) return fail(row + ": no detail text");
        if (info.key.empty()) return fail(row + ": no key");
        if (info.priority < 0 || info.priority > 9) return fail(row + ": priority must be 0..9");

        for (size_t j = 0; j < i; ++j) {
            const ActionInfo& other = table[j];
            if (other.scope == info.scope) {
                // У дії до двох клавіш, жодна не має збігатися з клавішами іншої дії області
                bool same = false;
                for (const ActionBinding* mine : { &info.key, &info.altKey }) {
                    for (const ActionBinding* theirs : { &other.key, &other.altKey }) {
                        if (!mine->empty() && *mine == *theirs) same = true;
                    }
                }
                if (same) return fail(row + ": the same key as '" + other.name + "' in the scope " + actionScopeName(info.scope));
            }
            if (info.group != ActionGroup::None && other.group == info.group && other.scope != info.scope) {
                return fail(row + ": its group '" + actionGroupName(info.group) + "' lies in two scopes");
            }
            if (info.group != ActionGroup::None && other.group == info.group && other.hint != info.hint) {
                return fail(row + ": its group '" + actionGroupName(info.group) + "' has two hint levels");
            }
        }
    }
    return true;
}
