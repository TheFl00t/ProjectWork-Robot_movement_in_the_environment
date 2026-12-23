#pragma once

#include "../model/ExperimentResults.h"
#include "ExperimentResultsFile.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

struct SessionContext;

// Вкладка Results: список запусків, таблиці Summary / Runs / Matrix, Charts, експорт
// Числа рахує ExperimentResults.h, файли читає ExperimentResultsFile
struct SectionUiOptions;

class ExperimentResultsView {
public:
    // Над чим курсор (для підказок клавіш у рядку стану)
    enum class Hover { None, Table, Chart, ChartBoxZoom, ChartExport };
    Hover hover() const;
    // Вигляд розділів, задає сторінка перед render
    const SectionUiOptions* sectionUi = nullptr;
    explicit ExperimentResultsView(std::string resultsRoot) : root(std::move(resultsRoot)) {}

    // openFolder відкриває папку в Провіднику, порожня - кнопки немає
    void render(SessionContext& session, const std::function<void(const std::string&)>& openFolder);

    void refresh() { listStale = true; }          // перечитати список папок
    void select(const std::string& folderPath);

    // Натиснуто Replay: папка і номер заїзду. true один раз
    bool takeReplayRequest(std::string& folder, int& runNumber);

    const std::string& currentFolder() const { return folderPath; }

    // Видалення папки запуску з вкладки Run, те саме вікно підтвердження
    void requestDelete(const std::string& folderPath);
    void renderDeletePopup(SessionContext& session);        // викликати щокадру
    bool takeDeletedFolder(std::string& folderName);        // true один раз після видалення
    // Знімок графіка: прямокутник на екрані (коорд. ImGui) і куди писати
    // знімає App наприкінці кадру, тут OpenGL немає
    struct ChartImageRequest {
        float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
        std::string folder, fileName;
    };
    bool takeChartImageRequest(ChartImageRequest& out);     // true один раз, у кадрі для знімка
    // файл, який треба показати в Провіднику (порожньо - нічого)
    std::string takeRevealRequest() { std::string path; path.swap(revealRequest); return path; }
    const std::string& lastSavedFile() const { return lastSaved; }

private:
    enum class SubTab { Summary, Runs, Matrix, Charts };
    enum class RunFilter { All, Failed, Contacts };

    // Галочки рядків: проведення мишею з ЛКМ і діапазон через Shift
    // позиція = номер рядка в поточному порядку таблиці
    struct TickDrag {
        bool active = false;      // ЛКМ натиснули на галочці і тримають
        bool value = false;       // ставимо чи знімаємо
        int lastPos = -1;         // останній рядок під курсором
        int anchorPos = -1;       // початок діапазону для Shift
        bool anchorValue = true;
    };
    // Діапазон рядків, якому в цьому кадрі міняємо галочки
    struct TickRange {
        bool pending = false;
        int from = 0, to = 0;
        bool value = false;
    };

    std::string root;
    std::vector<ExperimentResultsFile::FolderInfo> folders;
    bool listStale = true;
    int lastFrame = -10;
    bool listCollapsed = false;
    // кадри, коли курсор був над діаграмою / картинкою / таблицею
    int chartHoverFrame = -10, exportHoverFrame = -10, tableHoverFrame = -10;
    int boxZoomFrame = -10; // кадр, коли інструмент рамки був увімкнений

    // відкритий запуск
    std::string folderName;
    std::string folderPath;
    std::string wantedPath;       // відкрити після перечитування списку
    ResultSet set;
    std::vector<ResultGroup> groups;
    std::string loadError;
    bool loaded = false;
    std::string lastSaved;
    std::string revealRequest;
    // базові параметри експерименту (назва, значення), порожня пара - проміжок
    std::vector<std::pair<std::string, std::string>> baseRows;
    // значення стовпців для списків фільтрів
    std::vector<std::vector<std::string>> paramValues;
    std::vector<std::string> routeValues;
    std::vector<std::string> outcomeValues;
    std::vector<std::string> repeatValues;

    // спільне для таблиць
    ResultStat stat = ResultStat::Mean;
    std::set<std::string> hiddenMetrics;   // стовпці, зняті у вікні Columns
    SubTab requestedTab = SubTab::Summary;
    bool switchTab = false;

    // Summary
    bool percentMode = false;
    int baselineGroup = 0;        // ResultGroup::index, від неї рахуються відсотки
    int summarySortColumn = 0;    // 0 = порядок груп із файлу
    bool summarySortDescending = false;
    std::set<int> tickedGroups;   // групи, позначені для експорту
    bool tickedGroupsOnly = false;
    TickDrag groupTickDrag;

    // Runs
    int groupFilter = -1;         // -1 = усі групи
    RunFilter runFilter = RunFilter::All;
    int runsSortColumn = 0;
    bool runsSortDescending = false;
    std::set<int> tickedRuns;     // заїзди, позначені для експорту
    bool tickedRunsOnly = false;
    TickDrag runTickDrag;
    // фільтри за значенням стовпця, "" = усі
    std::vector<std::string> paramFilter;
    std::string routeFilter;
    std::string outcomeFilter;
    std::string repeatFilter;
    int pickMetric = 0;
    int highlightedRun = -1;      // заїзд, знайдений кнопками Best / Worst / Typical
    bool scrollToHighlighted = false;

    // Matrix
    int matrixRowParam = 0;
    int matrixColParam = 1;
    int matrixMetric = 0;

    // Charts
    enum class ChartKind { Auto, Line, Bars };
    int chartX = 0;                 // ключ осі X: параметр перебору або маршрут
    int chartSeries = -1;           // ключ ліній, -1 = одна лінія
    int chartMetric = 0;
    ChartKind chartKind = ChartKind::Auto;
    bool chartSpreadBars = true;    // значення -/+ стандартне відхилення
    bool chartFromZero = false;
    // вікно перегляду: custom == false - весь графік
    struct ChartView {
        bool custom = false;
        AxisRange x, y;
    };
    ChartView chartView;
    std::string chartViewKey;       // для якого вибору зроблено вікно, інший вибір його скидає
    bool chartPanning = false;      // тягнуть СКМ
    bool chartBoxArmed = false;     // масштаб рамкою (Ctrl+B), одноразовий
    bool chartBoxDragging = false;
    float chartBoxStartX = 0.0f, chartBoxStartY = 0.0f; // кут рамки, екранні коорд.
    // Виділені значення осі X, за підписами (переживає зміну виду графіка)
    std::set<std::string> chartFocus;
    std::string chartFocusKey;
    // Еталон порівняння: за підписами серії та значення X
    bool chartBaseSet = false;
    std::string chartBaseSeries, chartBaseX;
    std::string chartBaseKey;       // для яких осей і запуску вибрано еталон
    bool chartShowRatios = false;   // підписи порівняння над усіма точками
    int chartRatioFormat = 2;       // RatioFormat: x1.84 / +84 % / обидва
    bool chartHoverRulers = true;
    bool chartRulersAll = false;    // лінійки від усіх точок, як із затиснутим Alt
    bool chartWantReset = false;    // виконати в наступному кадрі (як R / F)
    bool chartWantFit = false;
    bool chartShotReady = false;    // кадр для знімка намальовано
    ChartImageRequest chartShot;
    // що зараз показує графік у вкладці
    AxisRange chartTabViewX, chartTabViewY;
    float chartTabFieldW = 0.0f, chartTabFieldH = 0.0f;
    // Вікно Save chart image: стан картинки, вкладку Charts не міняє
    struct ChartExport {
        bool open = false;
        bool initSize = true;            // взяти розмір поля з вкладки наступного кадру
        AxisRange x, y;                  // видима область картинки в од. осей
        AxisRange screenX, screenY;      // область вкладки на момент відкриття (пресет As on screen)
        float screenW = 0.0f, screenH = 0.0f; // розмір поля графіка у вкладці, px
        float imgW = 0.0f, imgH = 0.0f;  // розмір усієї картинки, px
        float maxW = 0.0f, maxH = 0.0f;  // найбільший розмір, що вміщається у вікно
        bool wantCropToData = false;     // Crop to data: виконати наступного кадру
        bool shotNext = false;           // Save: наступний кадр без ручок, його знімаємо
        bool lightTheme = false;
        bool legendInside = false;
        bool showTitle = true, showLegend = true, showGrid = true, showSpread = true;
        bool showRulers = false, showRatios = false, showHighlight = true;
        float fontScale = 1.0f;
        char fileName[128] = "";
        // еталон картинки: спочатку як у вкладці, далі свій
        bool baseSet = false;
        std::string baseSeries, baseX;
    };
    ChartExport chartExport;

    // вікна
    bool openDeletePopup = false;
    std::string deleteName;
    std::string deletedName;

    // запит Replay
    bool replayRequested = false;
    std::string replayFolder;
    int replayRun = 0;

    void reloadList();
    void openFolderByPath(const std::string& path);
    void resetViewState();

    bool metricVisible(int metric) const;
    void tickCell(bool ticked, int pos, TickDrag& drag, TickRange& range);
    void readBaseParameters();
    int metricDecimals(int metric) const;

    void renderFolderList(SessionContext& session, const std::function<void(const std::string&)>& openFolder);
    void renderTopLine();
    void renderStatCombo();
    void renderColumnsButton();
    void renderExportButtons(const char* id, const std::function<TextTable()>& build, const std::string& fileBase, SessionContext& session);
    void renderSummary(SessionContext& session);
    void renderRuns(SessionContext& session);
    void renderMatrix(SessionContext& session);
    void renderCharts(SessionContext& session);
    void renderChartExportWindow(const ResultChart& chart, bool bars, bool numericAxis, const std::string& metricKey,
                                 const std::string& xName, int decimals, SessionContext& session);
};
