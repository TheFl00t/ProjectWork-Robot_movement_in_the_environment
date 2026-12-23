#pragma once

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "imgui.h"
#include "AppState.h"
#include "Scene.h"
#include "MapEditor.h"
#include "EditorHistory.h"
#include "FixedStepper.h"
#include "DockLayoutMath.h"
#include "SideTabManager.h"
#include "StatusLog.h"
#include "HudConfig.h"
#include "TelemetryLayout.h"
#include "SectionUi.h"
#include "ExperimentReplay.h"
#include "ExperimentsPage.h"
#include "../view/Camera2D.h"
#include "../model/ActionHints.h"
#include "../model/CommandSearch.h"
#include "../model/PieMenu.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace UiTheme {
    // ===== COLORS =====
    inline const ImVec4 ColorLight     = ImVec4(0.6f, 0.6f, 0.6f, 1.0f);     // #999999
    inline const ImVec4 ColorNormal    = ImVec4(0.5f, 0.5f, 1.0f, 1.0f);     // #8080ff
    inline const ImVec4 ColorAccent    = ImVec4(0.502f, 0.753f, 1.0f, 1.0f); // #80c0ff
    inline const ImVec4 ColorImportant = ImVec4(1.0f, 1.0f, 0.502f, 1.0f);   // #ffff80
    inline const ImVec4 ColorCorrect   = ImVec4(0.322f, 1.0f, 0.373f, 1.0f); // #52ff5f
    inline const ImVec4 ColorCritical  = ImVec4(1.0f, 0.4f, 0.4f, 1.0f);     // #ff6666

    // ===== SPACING =====
    inline const ImVec2 VSpacingSmall  = ImVec2(0.0f, 2.0f);
    inline const ImVec2 VSpacingMedium = ImVec2(0.0f, 5.0f);
    inline const ImVec2 VSpacingLarge  = ImVec2(0.0f, 20.0f);

    // ===== SEPARATOR SETTING =====
    inline const float SeparatorSpacing = 3.0f;
};

namespace ImGui {
    inline void Separator(float spacing_y) {
        ImGui::Dummy(ImVec2(0.0f, spacing_y));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, spacing_y));
    }
};

// Контекст сесії: карта, профіль, прапорець змін, журнал
struct SessionContext {
    std::string currentMapPath = "config.json";
    std::string currentProfileName = "default";
    std::vector<std::string> recentMaps;
    std::string dockLayoutIni;
    SideTabManager sideTabs;
    bool mapDirty = false;
    // Маршрут: назва файлу (порожня = новий) і вміст на момент збереження
    std::string currentRouteName;
    RouteData savedRoute;
    bool showFpsOverlay = true;
    // На весь екран (F11): перехід робить App, у файл не пишеться
    bool fullscreen = false;
    bool fullscreenRequest = false;
    bool showHud = true;
    bool hideHudWithUi = false;
    // підказки клавіш у статус-барі (ui.key_hints)
    KeyHintMode keyHints = KeyHintMode::Essential;
    // місце палітри команд (ui.palette_place)
    PalettePlace palettePlace = PalettePlace::Top;
    // Що показує HUD і в якому порядку
    std::vector<HudItem> hudItems = defaultHudItems();
    // положення, масштаб, прозорість HUD
    HudStyle hudStyle;
    // розкладка вкладки Telemetry
    TelemetryLayout telemetryLayout;
    // ширина правої колонки Setup, px (0 = авто)
    float experimentsSideWidth = 0.0f;
    // стан розділів панелей
    SectionStore sectionGroups;

    int savedWinWidth = 1280;
    int savedWinHeight = 800;
    bool winMaximized = false;

    StatusLog statusLog;
};

class GuiManager {
    friend class ExperimentsPage; // зберігає карту / маршрут тими ж функціями
private:
    ExperimentsPage experimentsPage;
    bool requestExperimentsMode = false; // запит перейти в Experiments
    bool quitWithoutQuestions = false;   // нічого незбереженого не лишилось

    // Replay: сцена користувача відкладається в userScene, на її місці сцена заїзду
    struct ReplaySession {
        bool active = false;
        ReplayRun run;
        std::unique_ptr<Scene> userScene;
        Camera2D userCamera;
        double userSimTime = 0.0;
        bool userPaused = false;
        bool finishedNoted = false;   // кінець заїзду вже в Log
        std::string recorded;         // числа заїзду з runs.csv
    };
    ReplaySession replay;
    enum class ReplayRequest { None, Start, Restart, Exit, ExitToExperiments, ExitKeepParams, ExitAndQuit };
    ReplayRequest replayRequest = ReplayRequest::None;
    std::string replayRequestFolder;
    int replayRequestRun = 0;
    void processReplayRequest(std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session, AppState& currentState);
    bool startReplay(const std::string& folder, int runNumber, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session, AppState& currentState);
    void exitReplay(bool keepParams, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session);
    void watchReplayEnd(Scene* scene, FixedStepper& stepper, SessionContext& session);
    enum class PendingDirtyAction {
        None,
        OpenMap,
        ReloadMap,
        QuitApp
    };

    PendingDirtyAction pendingDirtyAction = PendingDirtyAction::None;
    std::string pendingMapPath;
    bool openUnsavedPopupNextFrame = false;

    bool openSaveMapAsNextFrame = false;
    char saveMapNameBuf[128] = "custom_map";
    bool confirmOverwriteMap = false;

    bool openSaveProfileAsNextFrame = false;

    // дія, що чекає відповіді у вікні Unsaved Route Changes
    enum class PendingRouteAction { None, NewRoute, OpenRoute, OpenMap, ReloadMap, QuitApp };
    PendingRouteAction pendingRouteAction = PendingRouteAction::None;
    std::string pendingRouteStem;
    bool openUnsavedRoutePopupNextFrame = false;
    bool openSaveRouteAsNextFrame = false;
    char saveRouteNameBuf[128] = "route";
    bool confirmOverwriteRoute = false;
    char saveProfileNameBuf[128] = "custom";
    bool confirmOverwriteProfile = false;

    // Прапорці "панель відкрита" живуть у session.sideTabs
    bool focusSimLogNextFrame = false;
    bool focusEditorLogNextFrame = false;

    bool showControlsWindow = false;
    bool showHudConfigWindow = false;
    // Вигляд розділів панелей
    SectionUiOptions sectionUi;
    bool showDebugConfigWindow = false;
    bool focusDebugConfigNextFrame = false; // щойно відкрите вікно - поверх інших
    int debugConfigSelected = 0;           // вибраний рядок шару
    bool focusHudConfigNextFrame = false;
    int hudConfigDragRow = -1;             // рядок, який тягнули минулого кадру

    // Перетягування HUD (Alt + середня кнопка миші)
    bool hudDragging = false;
    bool hudMoveHighlight = false;         // світліша рамка
    ImVec2 hudGrabOffset{ 0.0f, 0.0f };    // за яке місце HUD взяли
    // розмір з минулого кадру, щоб вікно не виходило за карту
    ImVec2 waypointWindowSize{ 320.0f, 300.0f };
    // Вікно точки показано (точка може бути вибрана і без вікна)
    bool waypointWindowOpen = false;

    // --- Палітра команд (GuiPalette.cpp) ---
    // дія реєстру або пункт меню / файл (run)
    struct PaletteCommand {
        CommandEntry entry;
        Action action = Action::Count;
        std::function<void()> run;
    };
    bool paletteOpenRequest = false;            // відкрити наступного кадру
    char paletteQuery[96] = "";
    int paletteSelected = 0;
    bool paletteScrollToSelected = false;
    std::vector<std::string> paletteRecent;
    // списки файлів читаємо раз, при відкритті палітри
    std::vector<std::string> paletteMaps, paletteProfiles, paletteExperiments;
    std::vector<std::pair<std::string, std::string>> paletteRoutes; // назва маршруту і його карта
    // дії минулого кадру: з них палітра бере дії реєстру
    ActionHintContext paletteContext;
    void renderCommandPalette(GLFWwindow* window, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper,
                              Camera2D& camera, SessionContext& session, AppState& currentState, float screenW, float topY);
    std::vector<PaletteCommand> buildPaletteCommands(GLFWwindow* window, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor,
                                                     FixedStepper& stepper, Camera2D& camera, SessionContext& session, AppState& currentState);
    // --- Pie-меню (GuiPie.cpp) ---
    struct PieSession {
        const PieDef* def = nullptr;
        PieGesture gesture;
        float centerX = 0.0f;
        float centerY = 0.0f;
        bool needPlace = false;        // перший кадр: центр ще треба вмістити у вікно
        float openX = 0.0f;            // курсор у момент відкриття
        float openY = 0.0f;
        bool cursorMoved = false;
        bool prevKeyDown = false;      // клавішу тримали минулого кадру
    };
    PieSession pie;
    const PieDef* pieOpenRequest = nullptr; // запит із меню View
    // клавіші pie-меню передає App: там вони фізичні
    struct PieKey {
        Action trigger = Action::Count;
        bool pressed = false;
        bool down = false;
    };
    std::vector<PieKey> pieKeys;
    void renderPieMenu(GLFWwindow* window, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper,
                       Camera2D& camera, SessionContext& session, AppState& currentState, float topY, float bottomY);
    // Команди камери: спільні для меню View, палітри і pie-меню
    void cameraCenterOnTarget(Scene* scene, Camera2D& camera, SessionContext& session);
    void cameraFitRoute(Scene* scene, Camera2D& camera, SessionContext& session);
    void cameraZoomActual(Camera2D& camera, SessionContext& session);
    void togglePanelShown(CollapsiblePanelId id, SessionContext& session);
    enum class PanelPlace {
        Unknown,      // вікна панелі немає (інтерфейс сховано)
        Hidden,       // закрита
        SideTab,      // вкладка крайової смуги
        Flyout,       // виїхала поверх карти
        BehindTab,    // пристикована, вкладка не вибрана
        MinimizedRow, // рядок згорнуто до заголовка
        SideDocked,   // збоку від карти
        RowDocked,    // над / під картою
        OtherDocked,  // деінде в розкладці
        Floating
    };
    PanelPlace panelPlace(CollapsiblePanelId id, SessionContext& session);
    static const char* panelPlaceText(PanelPlace place);
    void panelCommand(CollapsiblePanelId id, SessionContext& session);
    void saveCurrentProfile(Scene* scene, const MapEditor* editor, const Camera2D& camera, SessionContext& session);
    // ImGui: на початку кадру був відкритий popup, Esc цього кадру закриває лише його
    bool popupAtFrameStart = false;
    bool showImGuiDebugger = false;


    // Блимання рядка Robot / Arena після спроби видалити
    float flashTimer = 0.0f;
    Entity* flashTarget = nullptr;
    // Вибір цілі для Move to...
    struct MovePick {
        bool active = false;
        PlaceRef source;                  // що переносять
        std::vector<PlaceRef> candidates; // що було під курсором (рядки меню)
        bool openMenu = false;            // відкрити меню біля курсора
        bool swallowClick = false;        // ЛКМ не має дійти до редактора
    };
    MovePick movePick;
    // Об'єкти під курсором: рядки меню вибору
    struct PileItem {
        int kind = 0;            // 0 точка маршруту, 1 робот, 2 спавн, 3 перешкода або арена
        int index = -1;          // номер точки маршруту
        Entity* entity = nullptr;
        std::string label;
    };
    std::vector<PileItem> pileItems;
    // Контекстне меню редактора і меню Add (GuiEditorMenus.cpp)
    struct EditorContext {
        glm::vec2 world = glm::vec2(0.0f); // точка клацання у світі
        PileItem target;                   // kind -1 = порожнє місце
        std::vector<PileItem> under;
    };
    EditorContext editorContext;
    struct EditorAdd {
        bool openRequest = false;
        bool atCursor = true;               // false = посередині карти
        glm::vec2 screen = glm::vec2(0.0f); // місце меню на екрані
        glm::vec2 world = glm::vec2(0.0f);  // куди додається об'єкт
        char query[48] = "";                // фільтр списку
        int selected = 0;
    };
    EditorAdd editorAdd;
    std::vector<PileItem> editorObjectsAt(Scene* scene, const glm::vec2& pos) const;
    PileItem editorSelectionItem(Scene* scene, MapEditor* editor) const;
    static bool samePileItem(const PileItem& a, const PileItem& b);
    static bool pileItemAlive(Scene* scene, const PileItem& item);
    void selectPileItem(Scene* scene, MapEditor* editor, const PileItem& item);
    void updateEditorContextMenu(Scene* scene, MapEditor* editor, const Camera2D& camera, SessionContext& session, bool allowOpen);
    void updateEditorAddMenu(Scene* scene, MapEditor* editor, const Camera2D& camera, SessionContext& session);
    bool saveMapNextFrame = false; // кнопка Save панелі Map
    int lastEditorToolKey = -1; // інструмент минулого кадру, -1 = ще не дивилися
    bool flashSpawn = false; // спавн не Entity, тому окремий прапорець

    std::array<bool, SideTabManager::PANEL_COUNT> pendingCollapseRequest{};
    std::array<bool, SideTabManager::PANEL_COUNT> pendingRestoreRequest{};
    std::array<bool, SideTabManager::PANEL_COUNT> pendingFocusPanel{};
    // Панелі над / під картою: згорнути до заголовка / розгорнути
    std::array<bool, SideTabManager::PANEL_COUNT> pendingRowToggle{};
    std::array<bool, SideTabManager::PANEL_COUNT> pendingRowRestore{};
    bool wasDraggingDockSplitter = false;
    int autoCollapseGraceFrames = 6;
    float idleWidthFixTriedFor = -1.0f; // ширина, для якої вже пробували повернути мінімуми
    int activeResizingFlyoutIdx = -1;

    // Перевірка ширини після Dock back (рядок у Log)
    int dockBackCheckPanel = -1;      // індекс панелі або -1
    float dockBackTargetWidth = 0.0f;
    int dockBackCheckFrames = 0;      // через скільки кадрів міряти
    bool dockBackRetried = false;

    // Знімок прапорців open: щоб одразу зберегти settings.json
    std::array<bool, SideTabManager::PANEL_COUNT> lastSavedOpenFlags{};
    bool openFlagsSnapshotValid = false;

    // Expand all / Collapse all: кнопка шапки записує, вміст панелі виконує в тому ж кадрі
    enum class SectionsCommand {
        None,
        ExpandAll,
        CollapseAll
    };
    SectionsCommand sectionsCommand = SectionsCommand::None;
    // ключ панелі, що зараз малюється ("sim.robot", ...)
    std::string currentSectionPanel;
    // яка кнопка шапки розширена (минулий кадр)
    std::array<HeaderButtonsHover, SideTabManager::PANEL_COUNT> headerButtonsHover{};

    AppState lastModeTabState = AppState::Simulation;
    bool saveIniAfterReset = false;
    Rect2D centralViewportRect{ 0.0f, 0.0f, 1280.0f, 800.0f };

    void saveSessionSettings(Scene* scene, const MapEditor* editor, const Camera2D& camera, const SessionContext& session);
    bool saveCurrentMap(Scene* scene, SessionContext& session);
    bool openMapNow(const std::string& mapPath, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session);
    void requestOpenMap(const std::string& mapPath, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session);
    void requestReloadMap(std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session);
    bool switchRobotProfile(const std::string& profileName, Scene* scene, const MapEditor* editor, const Camera2D& camera, SessionContext& session);

    void buildDefaultSimulationLayout(ImGuiID dockId, ImVec2 pos, ImVec2 size);
    void buildDefaultEditorLayout(ImGuiID dockId, ImVec2 pos, ImVec2 size);
    void renderModeTabsBar(Scene* scene, FixedStepper& stepper, SessionContext& session, AppState& currentState, float menuBarHeight, float screenW);
    void renderEditorToolStrip(Scene* scene, MapEditor* editor, SessionContext& session, const Rect2D& stripRect, float& flashTimer, Entity*& flashTarget);
    void renderPlayerBar(Scene* scene, FixedStepper& stepper, SessionContext& session, float screenW, float barY);
    void renderEditorBar(Scene* scene, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session, AppState& currentState, float screenW, float barY);
    void renderControlsHelpWindow();

    void openAndFocusLog(AppState currentState, SessionContext& session);
    // клацання по Log у статус-барі
    void toggleLogFromStatusBar(AppState currentState, SessionContext& session);
    void renderSimulationHud(Scene* scene, const MapEditor* editor, const FixedStepper& stepper, const Camera2D& camera, SessionContext& session, AppState currentState);
    void renderMapLabels(Scene* scene, const Camera2D& camera, AppState currentState);
    void renderWaypointWindow(Scene* scene, const Camera2D& camera, SessionContext& session, AppState currentState);
    // спільний вміст вікна Waypoint #k і розділу Selected point
    void renderWaypointSettings(Scene* scene, int index, SessionContext& session, float sliderWidth);
    void renderDebugConfigWindow(Scene* scene);
    void renderHudConfigWindow(Scene* scene, const MapEditor* editor, const FixedStepper& stepper, const Camera2D& camera, SessionContext& session);
    void renderPopups(GLFWwindow* window, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session);
    int waypointListHoverFrame = -10;      // кадр, коли курсор був над списком точок
    int objectListHoverFrame = -10;        // те саме для списку Objects
    int hudHoverFrame = -10;               // і для HUD із затиснутим Alt
    bool timeScaleFieldHovered = false;    // для підказок статус-бару
    // Undo / Redo редактора (GuiEditorHistory.cpp)
    UndoHistory<EditorSnapshot> editorHistory;
    Scene* editorHistoryScene = nullptr;   // сцена цієї історії
    bool editorHistoryResetRequest = false; // відкрили іншу карту чи маршрут
    std::string editorSavedMap;            // знімок карти, що збігається з файлом
    int editorUndoRequest = 0;             // -1 Undo, +1 Redo
    bool statusEditorCanUndo = false;      // для статус-бару й палітри
    bool statusEditorCanRedo = false;
    void updateEditorHistory(Scene* scene, MapEditor* editor, SessionContext& session);
    bool statusEditorHasSelection = false; // щось вибрано (минулий кадр)
    void renderStatusBar(Scene* scene, const FixedStepper& stepper, Camera2D& camera, SessionContext& session, AppState currentState, float screenW, float screenH);
    void renderLogPanelBody(bool scrollToTop, SessionContext& session);
    void renderEditorMapPanelBody(Scene* scene, MapEditor* editor, SessionContext& session);
    void renderEditorInspectorBody(Scene* scene, MapEditor* editor, SessionContext& session);
    // Move to...: кнопка в Inspector, вибір цілі, меню біля курсора
    void renderMoveToButton(Scene* scene, SessionContext& session, const PlaceRef& source);
    void updateMovePick(Scene* scene, const Camera2D& camera, SessionContext& session);
    void movePickFromList(const PlaceRef& target);
    void cancelMovePick(SessionContext& session, bool writeLog);
    void updateSelectionPile(Scene* scene, MapEditor* editor); // меню "що під курсором"
    // Файли маршрутів: рядок Route + Save / Save as / New
    void renderRouteFileControls(Scene* scene, SessionContext& session);
    void renderRouteOpenItems(Scene* scene, SessionContext& session, bool asMenuItems);
    void newRouteNow(Scene* scene, SessionContext& session);
    bool openRouteNow(const std::string& stem, Scene* scene, SessionContext& session);
    bool saveRouteNow(const std::string& stem, Scene* scene, SessionContext& session);
    void requestNewRoute(Scene* scene, SessionContext& session);
    void requestOpenRoute(const std::string& stem, Scene* scene, SessionContext& session);
    void requestSaveRoute(Scene* scene, SessionContext& session); // без назви відкриває Save as
    void renderSimRobotTabBody(Scene* scene, MapEditor* editor, FixedStepper& stepper, const Camera2D& camera, SessionContext& session);
    void renderSimNavTabBody(Scene* scene, SessionContext& session);
    void renderSimLayersTabBody(Scene* scene, const MapEditor* editor, const Camera2D& camera, SessionContext& session);
    void showSimComparePanel(SessionContext& session);
    void renderSimTelemetryPanelBody(Scene* scene, SessionContext& session);
    TelemetryPlotView telemetryView;          // масштаб і зсув графіків (не зберігається)
    float telemetryMetricsHeight = 150.0f;    // висота таблиці метрик минулого кадру
    int telemetryHoverFrame = -10;            // останній кадр з курсором над графіком
    void renderSimComparePanelBody(Scene* scene, SessionContext& session);
    void renderPanelBodyById(CollapsiblePanelId id, bool scrollToTop, Scene* scene, MapEditor* editor, FixedStepper& stepper, const Camera2D& camera, SessionContext& session);

    bool& panelVisibleFlag(CollapsiblePanelId id, SessionContext& session);
    std::string formatSideTabLabel(CollapsiblePanelId id, const SessionContext& session) const;
    void executeCollapsePanel(CollapsiblePanelId id, ImGuiID modeDockId, ImVec2 dockHostSize, Scene* scene, const MapEditor* editor, const Camera2D& camera, SessionContext& session);
    void executeRestorePanelDocked(CollapsiblePanelId id, ImGuiID modeDockId, ImVec2 dockHostSize, Scene* scene, const MapEditor* editor, const Camera2D& camera, SessionContext& session);
    void verifyDockBackWidth(ImGuiID modeDockId, bool draggingUiNow, SessionContext& session);
    void renderDockedPanelHeader(CollapsiblePanelId id, const char* subtitle, ImGuiID modeDockId);
    bool renderHeaderSectionButtons(CollapsiblePanelId id, float rightEdgeX, float btnW, float btnH);
    float renderEdgeBarTabs(AppState mode, PanelEdgeSide barSide, float tabX, float tabW, float startY, SessionContext& session);
    void renderEdgeBar(AppState mode, const Rect2D& barRect, PanelEdgeSide barSide, SessionContext& session);
    void renderFlyoutOverlay(AppState mode, const WorkspaceEdgeLayout& wsLayout, bool anyPopupOpenBefore, Scene* scene, MapEditor* editor, FixedStepper& stepper, const Camera2D& camera, SessionContext& session);

public:
    static constexpr float STATUS_BAR_HEIGHT = 26.0f;
    static constexpr float BOTTOM_BAR_HEIGHT = 40.0f;
    static constexpr float MODE_BAR_HEIGHT = 32.0f;
    static constexpr float TOOL_STRIP_WIDTH = 44.0f;

    bool resetGuiPos = false;
    bool showUi = true;
    bool allowWindowClose = false;

    GuiManager() = default;
    ~GuiManager() = default;

    const Rect2D& getCentralViewportRect() const { return centralViewportRect; }
    // Pie-меню: стан клавіші від App
    void setPieKey(Action trigger, bool pressed, bool down);
    bool pieMenuOpen() const { return pie.gesture.open; }
    // порожньо = меню немає
    std::string pieTitle() const { return (pie.gesture.open && pie.def) ? pie.def->title + " Pie" : std::string(); }
    // App знімає графік з екрана після малювання кадру
    bool takeChartImageRequest(ExperimentResultsView::ChartImageRequest& out) { return experimentsPage.takeChartImageRequest(out); }
    // курсор над графіком: R і F тоді керують графіком
    bool telemetryPlotHovered() const { return ImGui::GetFrameCount() - telemetryHoverFrame <= 1; }
    // іде вибір цілі Move to... або кнопку ще не відпущено
    bool movePickBlocksEditor() const { return movePick.active || movePick.swallowClick; }
    bool isHudDragging() const { return hudDragging; }
    // Вікно точки маршруту (кліки по карті бачить App)
    void openWaypointWindow() { waypointWindowOpen = true; }
    void closeWaypointWindow() { waypointWindowOpen = false; }

    void requestQuitWithUnsavedCheck(Scene* scene, SessionContext& session);
    // Experiments: іде запуск / перед закриттям треба запитати
    bool experimentRunning() const { return experimentsPage.running(); }
    bool experimentsNeedQuitQuestion() const { return experimentsPage.needsQuitQuestion(); }
    bool replayActive() const { return replay.active; }
    void requestReplay(const std::string& folder, int runNumber) {
        replayRequest = ReplayRequest::Start;
        replayRequestFolder = folder;
        replayRequestRun = runNumber;
    }
    void requestReplayRestart() { if (replay.active) replayRequest = ReplayRequest::Restart; } // Ctrl+R під час повтору
    // маршрут змінено після збереження (зірочка)
    bool routeDirty(const Scene* scene, const SessionContext& session) const;
    void render(GLFWwindow* window, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session, AppState& currentState, int& winWidth, int& winHeight);
};
