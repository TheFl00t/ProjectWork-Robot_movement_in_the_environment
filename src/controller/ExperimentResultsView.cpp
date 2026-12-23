#include "ExperimentResultsView.h"
#include "HelpUi.h"
#include "SectionUi.h"
#include "UiFlow.h"
#include "ChartDraw.h"
#include "ActionInput.h"
#include <filesystem>
#include "ExperimentFile.h"
#include "GuiManager.h"
#include "../model/Experiment.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

// Номери стовпців для сортування (TableGetSortSpecs)
const int COL_RUNS = 1;       // Summary: кількість заїздів, Runs: номер заїзду
const int COL_OK = 2;         // Summary: відсоток вдалих, Runs: група
const int COL_CONTACTS = 3;   // Summary: заїзди з дотиком, Runs: маршрут
const int COL_REPEAT = 4;
const int COL_OUTCOME = 5;
const int COL_PARAM = 100;    // + номер параметра
const int COL_METRIC = 1000;  // + номер числа

std::string durationText(double seconds) {
    char buf[48];
    if (seconds < 0.0) return "unknown";
    if (seconds < 1.0) return "less than 1 s";
    if (seconds < 100.0) {
        std::snprintf(buf, sizeof(buf), "%.0f s", seconds);
    } else {
        const int total = static_cast<int>(seconds + 0.5);
        std::snprintf(buf, sizeof(buf), "%d min %02d s", total / 60, total % 60);
    }
    return buf;
}

std::string shortStatName(ResultStat stat) {
    switch (stat) {
        case ResultStat::Mean:   return "mean";
        case ResultStat::Median: return "median";
        case ResultStat::Min:    return "min";
        case ResultStat::Max:    return "max";
        case ResultStat::Spread: return "std dev";
    }
    return "";
}

// За яким стовпцем відсортовано таблицю
void readSortSpecs(int& column, bool& descending) {
    ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs();
    if (!specs || !specs->SpecsDirty) return;
    if (specs->SpecsCount > 0) {
        column = static_cast<int>(specs->Specs[0].ColumnUserID);
        descending = (specs->Specs[0].SortDirection == ImGuiSortDirection_Descending);
    } else {
        column = 0; // третій клік по заголовку: порядок із файлу
        descending = false;
    }
    specs->SpecsDirty = false;
}

// Список "усі / одне значення" для фільтра, порожній рядок = усі
void valueFilterCombo(const char* id, const char* allLabel, const std::vector<std::string>& values, std::string& current, float width) {
    ImGui::SetNextItemWidth(width);
    if (ImGui::BeginCombo(id, current.empty() ? allLabel : current.c_str())) {
        if (ImGui::Selectable(allLabel, current.empty())) current.clear();
        for (const std::string& value : values) {
            if (ImGui::Selectable(value.c_str(), value == current)) current = value;
        }
        ImGui::EndCombo();
    }
}

void addDistinct(std::vector<std::string>& list, const std::string& value) {
    if (std::find(list.begin(), list.end(), value) == list.end()) list.push_back(value);
}

void outcomeText(const ResultRun& r) {
    const ImVec4 color = r.ok ? UiTheme::ColorCorrect : (r.outcome == "timeout" ? UiTheme::ColorImportant : UiTheme::ColorCritical);
    ImGui::TextColored(color, "%s", r.outcome.c_str());
}

} // namespace

// ========== Список запусків і відкриття папки ==========

void ExperimentResultsView::reloadList() {
    listStale = false;
    folders = ExperimentResultsFile::list(root);
    std::string target = wantedPath.empty() ? folderPath : wantedPath;
    wantedPath.clear();
    // шлях може бути повний замість відносного: порівнюємо самі папки
    std::string found;
    for (const ExperimentResultsFile::FolderInfo& f : folders) {
        if (found.empty() && ExperimentResultsFile::samePath(f.path, target)) found = f.path;
    }
    target = !found.empty() ? found : (folders.empty() ? std::string() : folders[0].path); // немає такого -> найновіший запуск
    if (target != folderPath || !loaded) openFolderByPath(target);
}

void ExperimentResultsView::select(const std::string& path) {
    wantedPath = path;
    listStale = true;
}

void ExperimentResultsView::resetViewState() {
    summarySortColumn = 0;
    summarySortDescending = false;
    runsSortColumn = 0;
    runsSortDescending = false;
    tickedGroups.clear();
    tickedRuns.clear();
    tickedGroupsOnly = false;
    tickedRunsOnly = false;
    groupTickDrag = TickDrag{};
    runTickDrag = TickDrag{};
    paramFilter.assign(set.paramKeys.size(), std::string());
    routeFilter.clear();
    outcomeFilter.clear();
    repeatFilter.clear();
    groupFilter = -1;
    runFilter = RunFilter::All;
    highlightedRun = -1;
    percentMode = false;
    baselineGroup = groups.empty() ? 0 : groups[0].index;
    matrixRowParam = 0;
    matrixColParam = (set.paramKeys.size() >= 2) ? 1 : -1;
    // перше число таблиці: час заїзду або розкриті клітинки
    const int first = set.drive ? set.metricIndex("time_s") : set.metricIndex("expanded");
    pickMetric = std::max(0, first);
    matrixMetric = std::max(0, first);
    chartX = 0;
    chartSeries = (set.paramKeys.size() >= 2) ? 1 : -1;
    chartMetric = std::max(0, first);
    chartKind = ChartKind::Auto;
    chartSpreadBars = true;
    chartFromZero = false;
    chartView = ChartView{};
    chartViewKey.clear();
    chartPanning = chartBoxArmed = chartBoxDragging = false;
}

void ExperimentResultsView::openFolderByPath(const std::string& path) {
    const bool kindBefore = set.drive;
    const bool hadData = loaded;
    folderPath = path;
    folderName.clear();
    for (const ExperimentResultsFile::FolderInfo& f : folders) if (f.path == path) folderName = f.name;
    set = ResultSet{};
    groups.clear();
    loadError.clear();
    loaded = false;
    lastSaved.clear();
    baseRows.clear();
    paramValues.clear();
    routeValues.clear();
    outcomeValues.clear();
    repeatValues.clear();
    if (path.empty()) return;
    loaded = ExperimentResultsFile::load(path, set, loadError);
    if (!loaded) return;
    groups = buildResultGroups(set);
    // значення стовпців для списків фільтрів
    paramValues.assign(set.paramKeys.size(), {});
    for (const ResultRun& r : set.runs) {
        for (size_t p = 0; p < r.params.size() && p < paramValues.size(); ++p) addDistinct(paramValues[p], r.params[p]);
        addDistinct(routeValues, r.route);
        addDistinct(outcomeValues, r.outcome);
        addDistinct(repeatValues, std::to_string(r.repeat));
    }
    for (std::vector<std::string>& values : paramValues) std::sort(values.begin(), values.end(), resultTextLess);
    std::sort(routeValues.begin(), routeValues.end(), resultTextLess);
    std::sort(repeatValues.begin(), repeatValues.end(), resultTextLess);
    readBaseParameters();
    // Перший запуск цього типу: зайві стовпці ховаємо, щоб таблиця вміщалась
    if (!hadData || kindBefore != set.drive) {
        hiddenMetrics = { "planned_px", "backoffs", "cte_max_px", "replans", "goals_reached", "goals_total", "wait_s" };
    }
    resetViewState();
}

bool ExperimentResultsView::takeReplayRequest(std::string& folder, int& runNumber) {
    if (!replayRequested) return false;
    replayRequested = false;
    folder = replayFolder;
    runNumber = replayRun;
    return true;
}

bool ExperimentResultsView::metricVisible(int metric) const {
    return hiddenMetrics.count(set.metricKeys[static_cast<size_t>(metric)]) == 0;
}

// Знаки після коми: середнє цілих чисел уже не ціле
int ExperimentResultsView::metricDecimals(int metric) const {
    const int decimals = resultMetricInfo(set.metricKeys[static_cast<size_t>(metric)]).decimals;
    const bool whole = (stat == ResultStat::Min || stat == ResultStat::Max);
    return (decimals == 0 && !whole) ? 1 : decimals;
}

// Параметри, які не перебиралися, маршрути, старт, зсув, ліміт часу
// з копії experiment.json у папці запуску
void ExperimentResultsView::readBaseParameters() {
    Experiment exp;
    std::string err;
    if (!ExperimentFile::load(folderPath + "/experiment.json", exp, err)) return;

    // рядок на параметр: назва - значення, перебирані позначено swept
    for (int i = 0; i < SWEEP_PARAM_COUNT; ++i) {
        const SweepParam param = static_cast<SweepParam>(i);
        const SweepParamInfo& info = sweepParamInfo(param);
        bool swept = false;
        for (const SweepAxis& axis : exp.axes) swept = swept || (axis.param == param);
        std::string text = swept ? std::string("swept") : sweepValueText(param, profileSweepValue(exp.robot, param));
        if (!swept && info.unit[0]) text += std::string(" ") + info.unit;
        baseRows.emplace_back(info.label, text);
    }
    baseRows.emplace_back("", ""); // проміжок між параметрами робота й умовами запуску

    char buf[160];
    if (exp.routes.random) {
        std::snprintf(buf, sizeof(buf), "%d random pairs (seed %u, min distance %.0f px)", exp.routes.count,
                      static_cast<unsigned>(exp.routes.seed), exp.routes.minDistance);
        baseRows.emplace_back("Routes", buf);
    } else {
        baseRows.emplace_back("Routes", std::to_string(exp.routes.files.size()) + " file(s)");
        if (exp.start.useSpawn) {
            baseRows.emplace_back("Start", "spawn point");
        } else {
            std::snprintf(buf, sizeof(buf), "(%.0f, %.0f), %.0f deg", exp.start.position.x, exp.start.position.y, exp.start.headingDeg);
            baseRows.emplace_back("Start", buf);
        }
    }
    if (exp.kind == ExperimentKind::Drive) {
        if (exp.jitter.positionPx > 0.0f || exp.jitter.headingDeg > 0.0f) {
            std::snprintf(buf, sizeof(buf), "+-%.0f px, +-%.0f deg, %d repeats (seed %u)", exp.jitter.positionPx,
                          exp.jitter.headingDeg, experimentRepeats(exp), static_cast<unsigned>(exp.jitter.seed));
            baseRows.emplace_back("Start shift", buf);
        }
        std::snprintf(buf, sizeof(buf), "%.0f s", exp.timeLimit);
        baseRows.emplace_back("Time limit", buf);
    } else {
        baseRows.emplace_back("Search repeats", std::to_string(exp.searchRepeats));
    }
    if (exp.axes.size() >= 2) {
        baseRows.emplace_back("Sweep", exp.sweepMode == SweepMode::OneAtATime ? "one at a time" : "all combinations");
    }
}

// Галочка рядка, працює від натискання ЛКМ: клік, проведення по рядках, Shift + клік = діапазон
// Самі галочки міняє викликач за range
void ExperimentResultsView::tickCell(bool ticked, int pos, TickDrag& drag, TickRange& range) {
    bool shown = ticked;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1.0f, 0.0f));
    ImGui::Checkbox("##rowtick", &shown); // лише малює, стан міняється нижче
    ImGui::PopStyleVar();
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    // Ctrl + клік у Summary вибирає базову групу, галочку не чіпає
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().KeyCtrl) {
        if (ImGui::GetIO().KeyShift && drag.anchorPos >= 0) {
            range = TickRange{ true, std::min(drag.anchorPos, pos), std::max(drag.anchorPos, pos), drag.anchorValue };
            drag.value = drag.anchorValue;
        } else {
            drag.value = !ticked;
            drag.anchorPos = pos;
            drag.anchorValue = drag.value;
            range = TickRange{ true, pos, pos, drag.value };
        }
        drag.active = true;
        drag.lastPos = pos;
    } else if (drag.active && hovered && ImGui::IsMouseDown(ImGuiMouseButton_Left) && pos != drag.lastPos) {
        range = TickRange{ true, std::min(drag.lastPos, pos), std::max(drag.lastPos, pos), drag.value };
        drag.lastPos = pos;
    }
    // підказка галочки
    if (!drag.active) {
        HelpUi::itemTip("Tick Rows", "Tick the rows to export or to show alone.", { Action::TableTickRows, Action::TableTickRange });
    }
}

// ========== Вкладка ==========

void ExperimentResultsView::render(SessionContext& session, const std::function<void(const std::string&)>& openFolder) {
    // вкладку щойно відкрили: папки могли з'явитися або зникнути
    const int frame = ImGui::GetFrameCount();
    if (frame != lastFrame + 1) listStale = true;
    lastFrame = frame;
    if (listStale) reloadList();
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        groupTickDrag.active = false; // кнопку відпустили
        runTickDrag.active = false;
    }

    // Список запусків: колонка ліворуч, згортається у смужку
    // стан у ui.section_groups -> "exp.results", у вузькому вікні згортається сама
    SectionGroupState& listState = session.sectionGroups.group("exp.results");
    const bool tooNarrow = ImGui::GetContentRegionAvail().x < 760.0f;
    listCollapsed = tooNarrow || listState.closed.count("list") > 0;
    if (listCollapsed) {
        const float stripW = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.x * 2.0f;
        ImGui::BeginChild("##ResultsFolders", ImVec2(stripW, 0.0f), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
        ImGui::BeginDisabled(tooNarrow);
        if (ImGui::Button(">##ShowRunList", ImVec2(ImGui::GetFrameHeight(), 0.0f))) listState.closed.erase("list");
        ImGui::EndDisabled();
        HelpUi::itemTip("Earlier Runs", tooNarrow ? "The window is too narrow for the list of runs: choose the run in the list at the top."
                                                  : "Show the list of earlier runs.");
        ImGui::EndChild();
    } else {
        const float listWidth = 270.0f;
        ImGui::BeginChild("##ResultsFolders", ImVec2(listWidth, 0.0f), ImGuiChildFlags_Borders);
        renderFolderList(session, openFolder);
        ImGui::EndChild();
    }
    ImGui::SameLine();

    ImGui::BeginChild("##ResultsBody", ImVec2(0.0f, 0.0f));
    if (listCollapsed && !folders.empty()) {
        // список згорнуто: запуск обираємо тут
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Run");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(std::clamp(ImGui::GetContentRegionAvail().x - 250.0f, 140.0f, 380.0f));
        std::string clicked;
        if (ImGui::BeginCombo("##ResultsFolderCombo", folderName.empty() ? "choose a run..." : folderName.c_str())) {
            for (const ExperimentResultsFile::FolderInfo& f : folders) {
                if (ImGui::Selectable(f.name.c_str(), f.path == folderPath)) clicked = f.path;
            }
            ImGui::EndCombo();
        }
        if (!clicked.empty() && clicked != folderPath) openFolderByPath(clicked);
        UiFlow::sameLine(UiFlow::buttonWidth("Refresh"));
        if (ImGui::Button("Refresh##Combo")) listStale = true;
        HelpUi::itemTip("Refresh", "Read the folder of the results again.");
        ImGui::BeginDisabled(folderPath.empty());
        if (openFolder) {
            UiFlow::sameLine(UiFlow::buttonWidth("Open folder"));
            if (ImGui::Button("Open folder##Combo")) openFolder(folderPath);
            HelpUi::itemTip("Open Folder", "Open the folder of this run in Explorer: runs.csv, summary, copies of the map, routes and experiment.");
        }
        UiFlow::sameLine(UiFlow::buttonWidth("Delete..."));
        if (ImGui::Button("Delete...##Combo")) {
            deleteName = folderName;
            openDeletePopup = true;
        }
        ImGui::EndDisabled();
        ImGui::Separator();
    }
    if (folders.empty()) {
        ImGui::TextWrapped("There are no results yet. Run an experiment (tab Setup, button \"Run experiment\") "
                           "or start one from the console with --experiment.");
    } else if (!loaded) {
        ImGui::TextColored(UiTheme::ColorCritical, "%s", loadError.empty() ? "Choose a run in the list on the left." : loadError.c_str());
    } else {
        renderTopLine();
        if (ImGui::BeginTabBar("##ResultsSubTabs")) {
            auto flags = [this](SubTab tab) {
                return (switchTab && requestedTab == tab) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
            };
            const ImGuiTabItemFlags summaryFlags = flags(SubTab::Summary);
            const ImGuiTabItemFlags runsFlags = flags(SubTab::Runs);
            switchTab = false;
            if (ImGui::BeginTabItem("Summary", nullptr, summaryFlags)) {
                renderSummary(session);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Runs", nullptr, runsFlags)) {
                renderRuns(session);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Matrix")) {
                renderMatrix(session);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Charts")) {
                renderCharts(session);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::EndChild();

    renderDeletePopup(session);
}

ExperimentResultsView::Hover ExperimentResultsView::hover() const {
    const int frame = ImGui::GetFrameCount();
    if (exportHoverFrame >= frame - 1) return Hover::ChartExport;
    // інструмент рамки ввімкнено: його клавіші показуємо завжди
    if (boxZoomFrame >= frame - 1) return Hover::ChartBoxZoom;
    if (chartHoverFrame >= frame - 1) return Hover::Chart;
    if (tableHoverFrame >= frame - 1) return Hover::Table;
    return Hover::None;
}

void ExperimentResultsView::renderFolderList(SessionContext& session, const std::function<void(const std::string&)>& openFolder) {
    ImGui::TextUnformatted("Earlier runs");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 58.0f - ImGui::GetFrameHeight());
    if (ImGui::SmallButton("Refresh")) listStale = true;
    if (ImGui::IsItemHovered()) HelpUi::textTip("Read the folder %s again", root.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("<##HideRunList")) session.sectionGroups.group("exp.results").closed.insert("list");
    HelpUi::itemTip("Hide List", "Fold the list of earlier runs to a narrow strip: more room for the tables and the chart.");
    ImGui::Separator();

    const float buttonsHeight = ImGui::GetFrameHeightWithSpacing() * 2.0f + 6.0f;
    ImGui::BeginChild("##ResultsFolderRows", ImVec2(0.0f, -buttonsHeight));
    std::string clicked;
    for (const ExperimentResultsFile::FolderInfo& f : folders) {
        if (ImGui::Selectable(f.name.c_str(), f.path == folderPath)) clicked = f.path;
        if (ImGui::IsItemHovered()) HelpUi::textTip("%s", f.path.c_str());
    }
    if (folders.empty()) ImGui::TextDisabled("(none)");
    ImGui::EndChild();
    if (!clicked.empty() && clicked != folderPath) openFolderByPath(clicked);

    ImGui::Separator();
    ImGui::BeginDisabled(folderPath.empty());
    if (openFolder) {
        if (ImGui::Button("Open folder", ImVec2(-1.0f, 0.0f))) openFolder(folderPath);
        if (ImGui::IsItemHovered()) HelpUi::textTip("Open the folder of this run in Explorer:\nruns.csv, summary, copies of the map, routes and experiment");
    }
    if (ImGui::Button("Delete...", ImVec2(-1.0f, 0.0f))) {
        deleteName = folderName;
        openDeletePopup = true;
    }
    ImGui::EndDisabled();
}

void ExperimentResultsView::requestDelete(const std::string& path) {
    deleteName = std::filesystem::u8path(path).filename().u8string();
    openDeletePopup = !deleteName.empty();
}

bool ExperimentResultsView::takeDeletedFolder(std::string& folderName) {
    if (deletedName.empty()) return false;
    folderName = deletedName;
    deletedName.clear();
    return true;
}

void ExperimentResultsView::renderDeletePopup(SessionContext& session) {
    if (openDeletePopup) {
        ImGui::OpenPopup("Delete Results Folder");
        openDeletePopup = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Delete Results Folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Delete the results folder\n%s/%s ?", root.c_str(), deleteName.c_str());
        ImGui::TextColored(UiTheme::ColorImportant, "All its files are removed from the disk. This cannot be undone.");
        ImGui::Spacing();
        if (ImGui::Button("Delete", ImVec2(110.0f, 0.0f))) {
            std::string err;
            if (ExperimentResultsFile::remove(root, deleteName, err)) {
                session.statusLog.info("Results folder deleted: " + deleteName);
                deletedName = deleteName;
            } else {
                session.statusLog.error("Results folder was not deleted: " + err);
            }
            loaded = false;
            folderPath.clear();
            listStale = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(110.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void ExperimentResultsView::renderTopLine() {
    const int done = static_cast<int>(set.runs.size());
    const int failed = set.failedRuns();
    char buf[256];
    // частини рядка поруч, поки вміщаються
    const float gap = 18.0f;
    std::snprintf(buf, sizeof(buf), "Map: %s", set.mapFile.empty() ? "?" : set.mapFile.c_str());
    ImGui::TextUnformatted(buf);
    const char* kind = set.drive ? "drive" : "search only";
    UiFlow::sameLine(UiFlow::textWidth(kind), gap);
    ImGui::TextDisabled("%s", kind);
    std::snprintf(buf, sizeof(buf), "Runs: %d", done);
    UiFlow::sameLine(UiFlow::textWidth(buf), gap);
    ImGui::TextUnformatted(buf);
    if (set.plannedRuns > done) {
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::TextColored(UiTheme::ColorImportant, "of %d (%s)", set.plannedRuns, set.cancelled ? "cancelled" : "not finished");
    }
    std::snprintf(buf, sizeof(buf), "Failed: %d", failed);
    UiFlow::sameLine(UiFlow::textWidth(buf) + 4.0f, gap);
    ImGui::TextUnformatted("Failed:");
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::TextColored(failed > 0 ? UiTheme::ColorCritical : UiTheme::ColorLight, "%d", failed);
    HelpUi::itemTip("Failed Runs", "Runs that did not arrive (time limit, Blocked) or found no path. "
                                   "They are counted apart and are not part of the statistics.");
    std::snprintf(buf, sizeof(buf), "Duration: %s", durationText(set.durationS).c_str());
    UiFlow::sameLine(UiFlow::textWidth(buf), gap);
    ImGui::TextUnformatted(buf);
    HelpUi::itemTip("Duration", "Real time the computation took on this computer (not simulation time).");
    std::snprintf(buf, sizeof(buf), "Warnings: %d", static_cast<int>(set.warnings.size()));
    UiFlow::sameLine(UiFlow::textWidth(buf) + 4.0f, gap);
    ImGui::TextUnformatted("Warnings:");
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::TextColored(set.warnings.empty() ? UiTheme::ColorLight : UiTheme::ColorImportant, "%d", static_cast<int>(set.warnings.size()));
    if (!set.warnings.empty() && ImGui::IsItemHovered()) {
        std::string all;
        for (const std::string& w : set.warnings) all += (all.empty() ? "- " : "\n- ") + w;
        HelpUi::textTip("%s", all.c_str());
    }
    // параметри, які не перебиралися, у значку (?)
    if (!baseRows.empty()) {
        UiFlow::sameLine(UiFlow::textWidth("Setup (?)") + 4.0f, gap);
        ImGui::TextDisabled("Setup");
        ImGui::SameLine(0.0f, 4.0f);
        HelpText help;
        help.title = "Setup of This Run";
        help.what = "The values that were the same in every run, and the conditions of the run.";
        help.rows = baseRows;
        help.note = "swept = the parameter changes from group to group (see the table).";
        HelpUi::marker(help);
    }
    ImGui::Spacing();
}

void ExperimentResultsView::renderStatCombo() {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Statistic:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150.0f);
    if (ImGui::BeginCombo("##ResultStat", resultStatName(stat))) {
        for (ResultStat s : { ResultStat::Mean, ResultStat::Median, ResultStat::Min, ResultStat::Max, ResultStat::Spread }) {
            if (ImGui::Selectable(resultStatName(s), s == stat)) stat = s;
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) {
        HelpUi::textTip("What a cell shows for the successful runs of a group:\nmean, median, smallest, largest value,\nor the spread = standard deviation.");
    }
}

// Кнопка Columns: галочки числових стовпців (Summary і Runs)
void ExperimentResultsView::renderColumnsButton() {
    if (ImGui::Button("Columns...")) ImGui::OpenPopup("##ResultColumns");
    if (ImGui::BeginPopup("##ResultColumns")) {
        ImGui::TextDisabled("Shown columns");
        ImGui::Separator();
        for (const std::string& key : set.metricKeys) {
            bool shown = hiddenMetrics.count(key) == 0;
            if (ImGui::Checkbox(resultMetricLabel(key).c_str(), &shown)) {
                if (shown) hiddenMetrics.erase(key);
                else hiddenMetrics.insert(key);
            }
            const char* tip = resultMetricInfo(key).tip;
            if (tip[0] && ImGui::IsItemHovered()) HelpUi::textTip("%s", tip);
        }
        ImGui::Separator();
        if (ImGui::Button("Show all")) hiddenMetrics.clear();
        ImGui::EndPopup();
    }
}

// Експорт таблиці як на екрані: у буфер обміну або у файл у папці запуску
void ExperimentResultsView::renderExportButtons(const char* id, const std::function<TextTable()>& build, const std::string& fileBase, SessionContext& session) {
    ImGui::PushID(id);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Export");
    ImGui::SameLine(0.0f, 4.0f);
    {
        HelpText help;
        help.title = "Export";
        help.what = "The table as it is shown: the visible columns, the current order and statistic. "
                    "With ticked rows - only they; without ticks - all rows.";
        help.note = "Files are written into the folder of this run.";
        HelpUi::marker(help);
    }
    UiFlow::sameLine(UiFlow::buttonWidth("Copy Markdown"));
    if (ImGui::Button("Copy Markdown")) {
        ImGui::SetClipboardText(tableToMarkdown(build()).c_str());
        session.statusLog.info("Table copied to the clipboard (Markdown)");
    }
    UiFlow::sameLine(UiFlow::buttonWidth("Copy CSV"));
    if (ImGui::Button("Copy CSV")) {
        ImGui::SetClipboardText(tableToCsv(build()).c_str());
        session.statusLog.info("Table copied to the clipboard (CSV)");
    }
    UiFlow::sameLine(UiFlow::buttonWidth("Save .md"));
    if (ImGui::Button("Save .md")) {
        const std::string path = ExperimentResultsFile::writeText(folderPath, fileBase + ".md", tableToMarkdown(build()));
        if (path.empty()) session.statusLog.error("Cannot write " + fileBase + ".md");
        else { session.statusLog.success("Saved " + path); lastSaved = path; }
    }
    if (ImGui::IsItemHovered()) HelpUi::textTip("Writes %s.md into the folder of this run", fileBase.c_str());
    UiFlow::sameLine(UiFlow::buttonWidth("Save .csv"));
    if (ImGui::Button("Save .csv")) {
        const std::string path = ExperimentResultsFile::writeText(folderPath, fileBase + ".csv", tableToCsv(build()));
        if (path.empty()) session.statusLog.error("Cannot write " + fileBase + ".csv");
        else { session.statusLog.success("Saved " + path); lastSaved = path; }
    }
    if (ImGui::IsItemHovered()) HelpUi::textTip("Writes %s.csv into the folder of this run", fileBase.c_str());
    ImGui::PopID();
}

// ========== Summary: рядок на групу ==========

void ExperimentResultsView::renderSummary(SessionContext& session) {
    const int metricCount = static_cast<int>(set.metricKeys.size());
    const int paramCount = static_cast<int>(set.paramKeys.size());
    const bool hasContacts = (set.metricIndex("contacts") >= 0);

    // Значення клітинок: статистика по вдалих заїздах групи
    struct Row {
        const ResultGroup* group = nullptr;
        std::vector<double> value;
        std::vector<bool> has;
    };
    std::vector<Row> rows;
    for (const ResultGroup& g : groups) {
        Row row;
        row.group = &g;
        row.value.assign(static_cast<size_t>(metricCount), 0.0);
        row.has.assign(static_cast<size_t>(metricCount), false);
        for (int m = 0; m < metricCount; ++m) {
            double v = 0.0;
            if (resultRunsStat(set, g.runs, m, stat, v)) {
                row.value[static_cast<size_t>(m)] = v;
                row.has[static_cast<size_t>(m)] = true;
            }
        }
        rows.push_back(row);
    }
    const Row* baseline = nullptr;
    for (const Row& row : rows) if (row.group->index == baselineGroup) baseline = &row;
    if (!baseline && !rows.empty()) {
        baseline = &rows[0];
        baselineGroup = rows[0].group->index;
    }

    // Найкраще значення кожного стовпця, для розкиду кращий менший
    std::vector<int> bestGroup(static_cast<size_t>(metricCount), -1);
    for (int m = 0; m < metricCount; ++m) {
        std::vector<double> column;
        std::vector<bool> has;
        for (const Row& row : rows) {
            column.push_back(row.value[static_cast<size_t>(m)]);
            has.push_back(row.has[static_cast<size_t>(m)]);
        }
        const int better = (stat == ResultStat::Spread) ? -1 : resultMetricInfo(set.metricKeys[static_cast<size_t>(m)]).better;
        const int best = resultBestIndex(column, has, better);
        if (best >= 0) bestGroup[static_cast<size_t>(m)] = rows[static_cast<size_t>(best)].group->index;
    }

    // Текст клітинки: число або відсоток від базової групи
    auto cellText = [&](const Row& row, int m) -> std::string {
        const size_t mi = static_cast<size_t>(m);
        if (!row.has[mi]) return "-";
        if (percentMode) {
            if (!baseline || !baseline->has[mi] || std::abs(baseline->value[mi]) < 1e-12) return "-";
            return formatResultNumber(row.value[mi] / baseline->value[mi] * 100.0, 1) + " %";
        }
        return formatResultNumber(row.value[mi], metricDecimals(m));
    };
    auto okPercent = [](const ResultGroup& g) {
        return g.runs.empty() ? 0.0 : 100.0 * g.okCount / static_cast<double>(g.runs.size());
    };

    // --- рядок керування ---
    renderStatCombo();
    UiFlow::sameLine(UiFlow::buttonWidth("Columns..."));
    renderColumnsButton();
    UiFlow::sameLine(UiFlow::textWidth("Show:") + 8.0f + UiFlow::checkWidth("Numbers"), 16.0f);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Show:");
    ImGui::SameLine();
    if (ImGui::RadioButton("Numbers", !percentMode)) percentMode = false;
    UiFlow::sameLine(UiFlow::checkWidth("% of baseline"));
    if (ImGui::RadioButton("% of baseline", percentMode)) percentMode = true;
    if (ImGui::IsItemHovered()) HelpUi::textTip("Every cell is shown in percent of the same cell of the baseline group (baseline = 100 %%).");
    UiFlow::sameLine(200.0f);
    ImGui::SetNextItemWidth(std::min(260.0f, ImGui::GetContentRegionAvail().x));
    if (ImGui::BeginCombo("##ResultBaseline", baseline ? baseline->group->label.c_str() : "")) {
        for (const ResultGroup& g : groups) {
            if (ImGui::Selectable(g.label.c_str(), g.index == baselineGroup)) baselineGroup = g.index;
        }
        ImGui::EndCombo();
    }
    HelpUi::itemTip("Baseline Group", "The group the other groups are compared with. A row of the table can choose it too.",
                    { Action::TableBaselineGroup });
    UiFlow::sameLine(UiFlow::checkWidth("Ticked only"), 16.0f);
    ImGui::Checkbox("Ticked only", &tickedGroupsOnly);
    if (ImGui::IsItemHovered()) HelpUi::textTip("Show only the ticked groups (all groups while nothing is ticked)");

    // --- таблиця ---
    int visibleMetrics = 0;
    for (int m = 0; m < metricCount; ++m) if (metricVisible(m)) ++visibleMetrics;
    const int groupColumns = std::max(1, paramCount);
    const int columnCount = 1 + groupColumns + 2 + (hasContacts ? 1 : 0) + visibleMetrics;
    const ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY
                                     | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_Sortable | ImGuiTableFlags_SortTristate
                                     | ImGuiTableFlags_NoSavedSettings;
    const float tableHeight = std::max(80.0f, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() - 6.0f);
    std::vector<const Row*> order;
    for (const Row& row : rows) {
        if (tickedGroupsOnly && !tickedGroups.empty() && tickedGroups.count(row.group->index) == 0) continue;
        order.push_back(&row);
    }
    TickRange tickRange;

    ImGui::PushID(columnCount); // інша кількість стовпців = інша таблиця
    if (ImGui::BeginTable("##ResultSummary", columnCount, tableFlags, ImVec2(0.0f, tableHeight))) {
        if (ImGui::IsWindowHovered()) tableHoverFrame = ImGui::GetFrameCount();
        ImGui::TableSetupScrollFreeze(1 + groupColumns, 1);
        ImGui::TableSetupColumn("##tick", ImGuiTableColumnFlags_NoSort | ImGuiTableColumnFlags_NoResize);
        if (paramCount == 0) ImGui::TableSetupColumn("Group", ImGuiTableColumnFlags_NoSort);
        for (int p = 0; p < paramCount; ++p) {
            ImGui::TableSetupColumn(set.paramKeys[static_cast<size_t>(p)].c_str(), 0, 0.0f, static_cast<ImGuiID>(COL_PARAM + p));
        }
        ImGui::TableSetupColumn("Runs", 0, 0.0f, COL_RUNS);
        ImGui::TableSetupColumn(set.drive ? "Arrived %" : "Found %", 0, 0.0f, COL_OK);
        if (hasContacts) ImGui::TableSetupColumn("Contact runs", 0, 0.0f, COL_CONTACTS);
        for (int m = 0; m < metricCount; ++m) {
            if (!metricVisible(m)) continue;
            ImGui::TableSetupColumn(resultMetricLabel(set.metricKeys[static_cast<size_t>(m)]).c_str(), 0, 0.0f, static_cast<ImGuiID>(COL_METRIC + m));
        }
        ImGui::TableHeadersRow();
        readSortSpecs(summarySortColumn, summarySortDescending);

        // Сортування. Рядки без значення завжди внизу
        const int sortColumn = summarySortColumn;
        const bool descending = summarySortDescending;
        std::stable_sort(order.begin(), order.end(), [&](const Row* a, const Row* b) {
            if (sortColumn >= COL_METRIC) {
                const size_t m = static_cast<size_t>(sortColumn - COL_METRIC);
                if (m >= a->has.size()) return false;
                if (a->has[m] != b->has[m]) return static_cast<bool>(a->has[m]);
                if (!a->has[m]) return false;
                return descending ? a->value[m] > b->value[m] : a->value[m] < b->value[m];
            }
            bool less = false, greater = false;
            if (sortColumn >= COL_PARAM) {
                const size_t p = static_cast<size_t>(sortColumn - COL_PARAM);
                if (p >= a->group->params.size()) return false;
                less = resultTextLess(a->group->params[p], b->group->params[p]);
                greater = resultTextLess(b->group->params[p], a->group->params[p]);
            } else {
                double x = a->group->index, y = b->group->index;
                if (sortColumn == COL_RUNS) { x = static_cast<double>(a->group->runs.size()); y = static_cast<double>(b->group->runs.size()); }
                if (sortColumn == COL_OK) { x = okPercent(*a->group); y = okPercent(*b->group); }
                if (sortColumn == COL_CONTACTS) { x = a->group->contactRuns; y = b->group->contactRuns; }
                less = x < y;
                greater = x > y;
            }
            return descending ? greater : less;
        });

        for (size_t pos = 0; pos < order.size(); ++pos) {
            const Row* row = order[pos];
            const ResultGroup& g = *row->group;
            // TableHeadersRow сам робить PushID(номер стовпця), рядкам треба інший простір ID
            ImGui::PushID("group");
            ImGui::PushID(g.index);
            ImGui::TableNextRow();
            // базова група у режимі відсотків: рядок іншого кольору
            if (percentMode && g.index == baselineGroup) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, IM_COL32(150, 112, 40, 80));
            ImGui::TableNextColumn();
            // Ctrl + ЛКМ у рядку робить групу базовою
            // висота рядка = рядок тексту + відступи клітинки
            {
                const float padY = ImGui::GetStyle().CellPadding.y;
                const float top = ImGui::GetCursorScreenPos().y - padY;
                const float bottom = top + ImGui::GetTextLineHeight() + 2.0f * padY;
                const float mouseY = ImGui::GetIO().MousePos.y;
                if (ImGui::GetIO().KeyCtrl && ImGui::IsWindowHovered() && mouseY >= top && mouseY < bottom
                    && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    baselineGroup = g.index;
                    percentMode = true;
                }
            }
            tickCell(tickedGroups.count(g.index) > 0, static_cast<int>(pos), groupTickDrag, tickRange);

            // назва групи, клік відкриває її заїзди
            for (int p = 0; p < groupColumns; ++p) {
                ImGui::TableNextColumn();
                const std::string text = (paramCount == 0) ? g.label : g.params[static_cast<size_t>(p)];
                if (p == 0) {
                    const std::string shown = text + (g.index == baselineGroup && percentMode ? "  (baseline)" : "");
                    if (ImGui::Selectable(shown.c_str(), false) && !ImGui::GetIO().KeyCtrl) {
                        groupFilter = g.index;
                        requestedTab = SubTab::Runs;
                        switchTab = true;
                    }
                    HelpUi::itemTip(g.label.c_str(), "Click: show the runs of this group.", { Action::TableBaselineGroup });
                } else {
                    ImGui::TextUnformatted(text.c_str());
                }
            }
            ImGui::TableNextColumn();
            ImGui::Text("%d", static_cast<int>(g.runs.size()));
            ImGui::TableNextColumn();
            const double pct = okPercent(g);
            ImGui::TextColored(pct >= 99.999 ? UiTheme::ColorLight : UiTheme::ColorImportant, "%.0f %%", pct);
            if (hasContacts) {
                ImGui::TableNextColumn();
                ImGui::TextColored(g.contactRuns > 0 ? UiTheme::ColorImportant : UiTheme::ColorLight, "%d", g.contactRuns);
            }
            for (int m = 0; m < metricCount; ++m) {
                if (!metricVisible(m)) continue;
                ImGui::TableNextColumn();
                const std::string text = cellText(*row, m);
                if (bestGroup[static_cast<size_t>(m)] == g.index) ImGui::TextColored(UiTheme::ColorCorrect, "%s", text.c_str());
                else ImGui::TextUnformatted(text.c_str());
            }
            ImGui::PopID();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
    if (tickRange.pending) {
        for (int pos = tickRange.from; pos <= tickRange.to && pos < static_cast<int>(order.size()); ++pos) {
            const int key = order[static_cast<size_t>(pos)]->group->index;
            if (tickRange.value) tickedGroups.insert(key);
            else tickedGroups.erase(key);
        }
    }

    // --- експорт ---
    auto build = [&]() {
        TextTable table;
        if (paramCount == 0) table.headers.push_back("group");
        for (const std::string& key : set.paramKeys) table.headers.push_back(key);
        table.headers.push_back("runs");
        table.headers.push_back(set.drive ? "arrived %" : "found %");
        if (hasContacts) table.headers.push_back("contact runs");
        const std::string suffix = " (" + shortStatName(stat) + (percentMode ? "; % of baseline" : "") + ")";
        for (int m = 0; m < metricCount; ++m) {
            if (metricVisible(m)) table.headers.push_back(set.metricKeys[static_cast<size_t>(m)] + suffix);
        }
        for (const Row* row : order) {
            const ResultGroup& g = *row->group;
            if (!tickedGroups.empty() && tickedGroups.count(g.index) == 0) continue;
            std::vector<std::string> cells;
            if (paramCount == 0) cells.push_back(g.label);
            for (const std::string& value : g.params) cells.push_back(value);
            cells.push_back(std::to_string(g.runs.size()));
            cells.push_back(formatResultNumber(okPercent(g), 0));
            if (hasContacts) cells.push_back(std::to_string(g.contactRuns));
            for (int m = 0; m < metricCount; ++m) if (metricVisible(m)) cells.push_back(cellText(*row, m));
            table.rows.push_back(cells);
        }
        return table;
    };
    renderExportButtons("summary", build, "export_summary", session);
    ImGui::SameLine(0.0f, 16.0f);
    ImGui::TextDisabled("%d groups, ticked %d. Green = the best value of a column.", static_cast<int>(groups.size()), static_cast<int>(tickedGroups.size()));
}

// ========== Runs: рядок на заїзд ==========

void ExperimentResultsView::renderRuns(SessionContext& session) {
    const int metricCount = static_cast<int>(set.metricKeys.size());
    const int contactsCol = set.metricIndex("contacts");
    if (groupFilter >= 0) {
        bool exists = false;
        for (const ResultGroup& g : groups) exists = exists || (g.index == groupFilter);
        if (!exists) groupFilter = -1;
    }
    if (runFilter == RunFilter::Contacts && contactsCol < 0) runFilter = RunFilter::All;
    pickMetric = std::clamp(pickMetric, 0, std::max(0, metricCount - 1));

    // --- рядок керування ---
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Group:");
    ImGui::SameLine();
    std::string groupName = "All groups";
    for (const ResultGroup& g : groups) if (g.index == groupFilter) groupName = g.label;
    ImGui::SetNextItemWidth(std::min(260.0f, ImGui::GetContentRegionAvail().x));
    if (ImGui::BeginCombo("##RunsGroup", groupName.c_str())) {
        if (ImGui::Selectable("All groups", groupFilter < 0)) groupFilter = -1;
        for (const ResultGroup& g : groups) {
            if (ImGui::Selectable(g.label.c_str(), g.index == groupFilter)) groupFilter = g.index;
        }
        ImGui::EndCombo();
    }
    UiFlow::sameLine(UiFlow::textWidth("Show:") + 8.0f + UiFlow::checkWidth("All"), 12.0f);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Show:");
    ImGui::SameLine();
    if (ImGui::RadioButton("All", runFilter == RunFilter::All)) runFilter = RunFilter::All;
    UiFlow::sameLine(UiFlow::checkWidth("Failed"));
    if (ImGui::RadioButton("Failed", runFilter == RunFilter::Failed)) runFilter = RunFilter::Failed;
    if (contactsCol >= 0) {
        UiFlow::sameLine(UiFlow::checkWidth("With contacts"));
        if (ImGui::RadioButton("With contacts", runFilter == RunFilter::Contacts)) runFilter = RunFilter::Contacts;
    }
    UiFlow::sameLine(UiFlow::buttonWidth("Columns..."), 12.0f);
    renderColumnsButton();

    // Фільтри за значенням стовпця: параметри перебору, маршрут, повтор, результат
    paramFilter.resize(set.paramKeys.size());
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Filter:");
    if (set.paramKeys.size() >= 2) {
        for (size_t p = 0; p < set.paramKeys.size(); ++p) {
            UiFlow::sameLine(170.0f);
            ImGui::PushID(static_cast<int>(p));
            const std::string all = set.paramKeys[p] + ": all";
            valueFilterCombo("##RunsParamFilter", all.c_str(), paramValues[p], paramFilter[p], 170.0f);
            ImGui::PopID();
        }
    }
    UiFlow::sameLine(160.0f);
    valueFilterCombo("##RunsRouteFilter", "Route: all", routeValues, routeFilter, 160.0f);
    UiFlow::sameLine(110.0f);
    valueFilterCombo("##RunsRepeatFilter", "Repeat: all", repeatValues, repeatFilter, 110.0f);
    UiFlow::sameLine(130.0f);
    valueFilterCombo("##RunsOutcomeFilter", "Outcome: all", outcomeValues, outcomeFilter, 130.0f);
    UiFlow::sameLine(UiFlow::checkWidth("Ticked only"), 12.0f);
    ImGui::Checkbox("Ticked only", &tickedRunsOnly);
    if (ImGui::IsItemHovered()) HelpUi::textTip("Show only the ticked runs (all runs while nothing is ticked)");
    UiFlow::sameLine(UiFlow::buttonWidth("Clear filters"), 12.0f);
    if (ImGui::Button("Clear filters")) {
        groupFilter = -1;
        runFilter = RunFilter::All;
        for (std::string& value : paramFilter) value.clear();
        routeFilter.clear();
        repeatFilter.clear();
        outcomeFilter.clear();
        tickedRunsOnly = false;
    }

    // Заїзди, які проходять фільтр
    std::vector<int> shown;
    for (size_t i = 0; i < set.runs.size(); ++i) {
        const ResultRun& r = set.runs[i];
        bool paramsFit = true;
        for (size_t p = 0; p < paramFilter.size() && p < r.params.size(); ++p) {
            if (!paramFilter[p].empty() && r.params[p] != paramFilter[p]) paramsFit = false;
        }
        if (!paramsFit) continue;
        if (!routeFilter.empty() && r.route != routeFilter) continue;
        if (!outcomeFilter.empty() && r.outcome != outcomeFilter) continue;
        if (!repeatFilter.empty() && std::to_string(r.repeat) != repeatFilter) continue;
        if (tickedRunsOnly && !tickedRuns.empty() && tickedRuns.count(r.run) == 0) continue;
        if (groupFilter >= 0 && r.group != groupFilter) continue;
        if (runFilter == RunFilter::Failed && r.ok) continue;
        if (runFilter == RunFilter::Contacts && r.metrics[static_cast<size_t>(contactsCol)] < 0.5) continue;
        shown.push_back(static_cast<int>(i));
    }

    // Швидкий вибір: найкращий / найгірший / типовий серед показаних
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Quick pick by");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150.0f);
    const std::string pickLabel = metricCount > 0 ? resultMetricLabel(set.metricKeys[static_cast<size_t>(pickMetric)]) : std::string();
    if (ImGui::BeginCombo("##RunsPickMetric", pickLabel.c_str())) {
        for (int m = 0; m < metricCount; ++m) {
            if (ImGui::Selectable(resultMetricLabel(set.metricKeys[static_cast<size_t>(m)]).c_str(), m == pickMetric)) pickMetric = m;
        }
        ImGui::EndCombo();
    }
    auto pickButton = [&](const char* label, ResultPick pick, const char* tip) {
        UiFlow::sameLine(UiFlow::buttonWidth(label));
        if (ImGui::Button(label)) {
            const int index = pickResultRun(set, shown, pickMetric, pick);
            highlightedRun = (index >= 0) ? set.runs[static_cast<size_t>(index)].run : -1;
            scrollToHighlighted = (index >= 0);
            if (index < 0) session.statusLog.warning("Quick pick: there are no successful runs in the shown list");
        }
        if (ImGui::IsItemHovered()) HelpUi::textTip("%s", tip);
    };
    pickButton("Best", ResultPick::Best, "Highlights the successful run with the best value of the chosen number.");
    pickButton("Worst", ResultPick::Worst, "Highlights the successful run with the worst value of the chosen number.");
    pickButton("Typical", ResultPick::Typical, "Highlights the successful run closest to the median of the chosen number.");
    if (highlightedRun > 0) {
        ImGui::SameLine();
        ImGui::TextColored(UiTheme::ColorAccent, "run #%d", highlightedRun);
    }

    // --- таблиця ---
    int visibleMetrics = 0;
    for (int m = 0; m < metricCount; ++m) if (metricVisible(m)) ++visibleMetrics;
    const int columnCount = 7 + visibleMetrics;
    const ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY
                                     | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_Sortable | ImGuiTableFlags_SortTristate
                                     | ImGuiTableFlags_NoSavedSettings;
    const float tableHeight = std::max(80.0f, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() - 6.0f);

    ImGui::PushID(columnCount);
    if (ImGui::BeginTable("##ResultRuns", columnCount, tableFlags, ImVec2(0.0f, tableHeight))) {
        if (ImGui::IsWindowHovered()) tableHoverFrame = ImGui::GetFrameCount();
        ImGui::TableSetupScrollFreeze(3, 1);
        ImGui::TableSetupColumn("##tick", ImGuiTableColumnFlags_NoSort | ImGuiTableColumnFlags_NoResize);
        ImGui::TableSetupColumn("##replay", ImGuiTableColumnFlags_NoSort | ImGuiTableColumnFlags_NoResize);
        ImGui::TableSetupColumn("Run", 0, 0.0f, COL_RUNS);
        ImGui::TableSetupColumn("Group", 0, 0.0f, COL_OK);
        ImGui::TableSetupColumn("Route", 0, 0.0f, COL_CONTACTS);
        ImGui::TableSetupColumn("Repeat", 0, 0.0f, COL_REPEAT);
        ImGui::TableSetupColumn("Outcome", 0, 0.0f, COL_OUTCOME);
        for (int m = 0; m < metricCount; ++m) {
            if (!metricVisible(m)) continue;
            ImGui::TableSetupColumn(resultMetricLabel(set.metricKeys[static_cast<size_t>(m)]).c_str(), 0, 0.0f, static_cast<ImGuiID>(COL_METRIC + m));
        }
        ImGui::TableHeadersRow();
        readSortSpecs(runsSortColumn, runsSortDescending);

        const int sortColumn = runsSortColumn;
        const bool descending = runsSortDescending;
        if (sortColumn != 0) {
            std::stable_sort(shown.begin(), shown.end(), [&](int ia, int ib) {
                const ResultRun& a = set.runs[static_cast<size_t>(ia)];
                const ResultRun& b = set.runs[static_cast<size_t>(ib)];
                bool less = false, greater = false;
                if (sortColumn == COL_CONTACTS) { less = resultTextLess(a.route, b.route); greater = resultTextLess(b.route, a.route); }
                else if (sortColumn == COL_OUTCOME) { less = a.outcome < b.outcome; greater = b.outcome < a.outcome; }
                else {
                    double x = a.run, y = b.run;
                    if (sortColumn == COL_OK) { x = a.group; y = b.group; }
                    if (sortColumn == COL_REPEAT) { x = a.repeat; y = b.repeat; }
                    if (sortColumn >= COL_METRIC) {
                        const size_t m = static_cast<size_t>(sortColumn - COL_METRIC);
                        if (m >= a.metrics.size() || m >= b.metrics.size()) return false;
                        x = a.metrics[m];
                        y = b.metrics[m];
                    }
                    less = x < y;
                    greater = x > y;
                }
                return descending ? greater : less;
            });
        }

        // знайдений заїзд прокручуємо у видиму частину
        const float rowHeight = ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2.0f;
        if (scrollToHighlighted) {
            scrollToHighlighted = false;
            for (size_t pos = 0; pos < shown.size(); ++pos) {
                if (set.runs[static_cast<size_t>(shown[pos])].run == highlightedRun) {
                    ImGui::SetScrollY(std::max(0.0f, static_cast<float>(pos) * rowHeight - tableHeight * 0.4f));
                }
            }
        }

        // малюємо лише видимі рядки, заїздів можуть бути тисячі
        TickRange tickRange;
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(shown.size()), rowHeight);
        while (clipper.Step()) {
            for (int pos = clipper.DisplayStart; pos < clipper.DisplayEnd; ++pos) {
                const ResultRun& r = set.runs[static_cast<size_t>(shown[static_cast<size_t>(pos)])];
                ImGui::PushID("run"); // свій простір ID, PushID(номер стовпця) зайняли заголовки
                ImGui::PushID(r.run);
                ImGui::TableNextRow();
                if (r.run == highlightedRun) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, IM_COL32(60, 110, 170, 110));
                ImGui::TableNextColumn();
                tickCell(tickedRuns.count(r.run) > 0, pos, runTickDrag, tickRange);
                ImGui::TableNextColumn();
                ImGui::BeginDisabled(!set.drive);
                if (ImGui::SmallButton("Replay")) {
                    replayRequested = true;
                    replayFolder = folderPath;
                    replayRun = r.run;
                }
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    HelpUi::textTip("%s", set.drive ? "Drive this run again in Simulation: the same map, route,\nrobot parameters and start (from the copies in the run folder)."
                                                      : "A search-only run has no drive to replay.");
                }
                ImGui::TableNextColumn();
                ImGui::Text("%d", r.run);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(resultGroupLabel(set.paramKeys, r.params).c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(r.route.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%d", r.repeat);
                ImGui::TableNextColumn();
                outcomeText(r);
                for (int m = 0; m < metricCount; ++m) {
                    if (!metricVisible(m)) continue;
                    ImGui::TableNextColumn();
                    const int decimals = resultMetricInfo(set.metricKeys[static_cast<size_t>(m)]).decimals;
                    ImGui::TextUnformatted(formatResultNumber(r.metrics[static_cast<size_t>(m)], decimals).c_str());
                }
                ImGui::PopID();
                ImGui::PopID();
            }
        }
        if (tickRange.pending) {
            for (int pos = tickRange.from; pos <= tickRange.to && pos < static_cast<int>(shown.size()); ++pos) {
                const int key = set.runs[static_cast<size_t>(shown[static_cast<size_t>(pos)])].run;
                if (tickRange.value) tickedRuns.insert(key);
                else tickedRuns.erase(key);
            }
        }
        ImGui::EndTable();
    }
    ImGui::PopID();

    // --- експорт ---
    auto build = [&]() {
        TextTable table;
        table.headers = { "run" };
        if (set.paramKeys.empty()) table.headers.push_back("group");
        for (const std::string& key : set.paramKeys) table.headers.push_back(key);
        for (const char* name : { "route", "repeat", "outcome" }) table.headers.push_back(name);
        for (int m = 0; m < metricCount; ++m) if (metricVisible(m)) table.headers.push_back(set.metricKeys[static_cast<size_t>(m)]);
        for (int index : shown) {
            const ResultRun& r = set.runs[static_cast<size_t>(index)];
            if (!tickedRuns.empty() && tickedRuns.count(r.run) == 0) continue;
            std::vector<std::string> cells = { std::to_string(r.run) };
            if (set.paramKeys.empty()) cells.push_back("base");
            for (const std::string& value : r.params) cells.push_back(value);
            cells.push_back(r.route);
            cells.push_back(std::to_string(r.repeat));
            cells.push_back(r.outcome);
            for (int m = 0; m < metricCount; ++m) {
                if (!metricVisible(m)) continue;
                cells.push_back(formatResultNumber(r.metrics[static_cast<size_t>(m)], resultMetricInfo(set.metricKeys[static_cast<size_t>(m)]).decimals));
            }
            table.rows.push_back(cells);
        }
        return table;
    };
    renderExportButtons("runs", build, "export_runs", session);
    ImGui::SameLine(0.0f, 16.0f);
    ImGui::TextDisabled("%d of %d runs shown, ticked %d", static_cast<int>(shown.size()), static_cast<int>(set.runs.size()), static_cast<int>(tickedRuns.size()));
}

// ========== Matrix: два параметри перебору, одне число в клітинках ==========

void ExperimentResultsView::renderMatrix(SessionContext& session) {
    const int paramCount = static_cast<int>(set.paramKeys.size());
    const int metricCount = static_cast<int>(set.metricKeys.size());
    if (paramCount == 0 || metricCount == 0) {
        ImGui::Spacing();
        ImGui::TextWrapped("The matrix needs swept parameters: this experiment has none (one group \"base\").");
        return;
    }
    matrixRowParam = std::clamp(matrixRowParam, 0, paramCount - 1);
    matrixColParam = std::clamp(matrixColParam, -1, paramCount - 1);
    if (matrixColParam == matrixRowParam) matrixColParam = -1;
    matrixMetric = std::clamp(matrixMetric, 0, metricCount - 1);

    auto paramCombo = [&](const char* id, int& value, bool allowNone, int other) {
        ImGui::SetNextItemWidth(170.0f);
        const char* preview = (value < 0) ? "(none)" : set.paramKeys[static_cast<size_t>(value)].c_str();
        if (ImGui::BeginCombo(id, preview)) {
            if (allowNone && ImGui::Selectable("(none)", value < 0)) value = -1;
            for (int p = 0; p < paramCount; ++p) {
                if (p == other) continue; // той самий параметр у рядках і стовпцях не потрібен
                if (ImGui::Selectable(set.paramKeys[static_cast<size_t>(p)].c_str(), p == value)) value = p;
            }
            ImGui::EndCombo();
        }
    };
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Rows:");
    ImGui::SameLine();
    paramCombo("##MatrixRows", matrixRowParam, false, matrixColParam);
    UiFlow::sameLine(UiFlow::buttonWidth("<-> Swap"));
    ImGui::BeginDisabled(matrixColParam < 0);
    if (ImGui::Button("<-> Swap")) std::swap(matrixRowParam, matrixColParam);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) HelpUi::textTip("Swap the parameters of the rows and of the columns");
    UiFlow::sameLine(UiFlow::textWidth("Columns:") + 8.0f + 170.0f);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Columns:");
    ImGui::SameLine();
    paramCombo("##MatrixCols", matrixColParam, true, matrixRowParam);
    UiFlow::sameLine(UiFlow::textWidth("Number:") + 8.0f + 150.0f, 12.0f);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Number:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150.0f);
    if (ImGui::BeginCombo("##MatrixMetric", resultMetricLabel(set.metricKeys[static_cast<size_t>(matrixMetric)]).c_str())) {
        for (int m = 0; m < metricCount; ++m) {
            if (ImGui::Selectable(resultMetricLabel(set.metricKeys[static_cast<size_t>(m)]).c_str(), m == matrixMetric)) matrixMetric = m;
        }
        ImGui::EndCombo();
    }
    UiFlow::sameLine(UiFlow::textWidth("Statistic:") + 8.0f + 150.0f, 12.0f);
    renderStatCombo();

    const ResultMatrix matrix = buildResultMatrix(set, matrixRowParam, matrixColParam, matrixMetric, stat);
    const std::string& metricKey = set.metricKeys[static_cast<size_t>(matrixMetric)];
    const int better = (stat == ResultStat::Spread) ? -1 : resultMetricInfo(metricKey).better;
    const int decimals = metricDecimals(matrixMetric);
    const std::string rowKey = set.paramKeys[static_cast<size_t>(matrixRowParam)];
    const std::string colKey = (matrixColParam >= 0) ? set.paramKeys[static_cast<size_t>(matrixColParam)] : std::string();

    const int columnCount = 1 + static_cast<int>(matrix.colValues.size());
    const ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY
                                     | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoSavedSettings;
    const float tableHeight = std::max(80.0f, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * 2.0f - 8.0f);
    ImGui::PushID(columnCount);
    if (ImGui::BeginTable("##ResultMatrix", columnCount, tableFlags, ImVec2(0.0f, tableHeight))) {
        ImGui::TableSetupScrollFreeze(1, 1);
        const std::string corner = colKey.empty() ? rowKey : rowKey + " \\ " + colKey;
        ImGui::TableSetupColumn(corner.c_str());
        for (const std::string& value : matrix.colValues) {
            ImGui::TableSetupColumn(value.empty() ? resultMetricLabel(metricKey).c_str() : value.c_str(), ImGuiTableColumnFlags_WidthFixed, 86.0f);
        }
        ImGui::TableHeadersRow();
        for (size_t row = 0; row < matrix.rowValues.size(); ++row) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(matrix.rowValues[row].c_str());
            for (size_t col = 0; col < matrix.colValues.size(); ++col) {
                ImGui::TableNextColumn();
                if (!matrix.has[row][col]) {
                    ImGui::TextDisabled("-");
                    continue;
                }
                // Колір клітинки: червоний (гірше) -> зелений (краще), без "краще" відтінки синього
                const double span = matrix.maxValue - matrix.minValue;
                const float t = (span > 1e-12) ? static_cast<float>((matrix.cells[row][col] - matrix.minValue) / span) : 0.5f;
                ImVec4 color;
                if (better == 0) {
                    color = ImVec4(0.16f, 0.24f + 0.16f * t, 0.36f + 0.34f * t, 0.85f);
                } else {
                    const float good = (better < 0) ? 1.0f - t : t;
                    color = ImVec4(0.58f - 0.42f * good, 0.20f + 0.32f * good, 0.20f, 0.85f);
                }
                ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, ImGui::ColorConvertFloat4ToU32(color));
                ImGui::TextUnformatted(formatResultNumber(matrix.cells[row][col], decimals).c_str());
            }
        }
        ImGui::EndTable();
    }
    ImGui::PopID();

    if (matrix.any) {
        ImGui::TextDisabled("%s of %s over the successful runs; from %s to %s. %s", resultStatName(stat), resultMetricLabel(metricKey).c_str(),
                            formatResultNumber(matrix.minValue, decimals).c_str(), formatResultNumber(matrix.maxValue, decimals).c_str(),
                            better == 0 ? "Darker = smaller, brighter = larger."
                                        : (better < 0 ? "Green = better (smaller), red = worse." : "Green = better (larger), red = worse."));
    } else {
        ImGui::TextDisabled("There are no successful runs for these parameters.");
    }

    auto build = [&]() {
        TextTable table;
        table.headers.push_back(colKey.empty() ? rowKey : rowKey + " \\ " + colKey);
        for (const std::string& value : matrix.colValues) {
            table.headers.push_back(value.empty() ? metricKey + " (" + shortStatName(stat) + ")" : value);
        }
        for (size_t row = 0; row < matrix.rowValues.size(); ++row) {
            std::vector<std::string> cells = { matrix.rowValues[row] };
            for (size_t col = 0; col < matrix.colValues.size(); ++col) {
                cells.push_back(matrix.has[row][col] ? formatResultNumber(matrix.cells[row][col], decimals) : "-");
            }
            table.rows.push_back(cells);
        }
        return table;
    };
    renderExportButtons("matrix", build, "export_matrix_" + metricKey, session);
}

// ========== Charts: число проти значення параметра ==========
// Лінія, коли значення осі X числа, стовпчики, коли це назви

// Саме малювання (осі, стовпчики, підписи, легенда) у ChartDraw

bool ExperimentResultsView::takeChartImageRequest(ChartImageRequest& out) {
    if (!chartShotReady) return false;
    chartShotReady = false;
    out = chartShot;
    return true;
}

void ExperimentResultsView::renderCharts(SessionContext& session) {
    const int metricCount = static_cast<int>(set.metricKeys.size());
    if (metricCount == 0 || set.runs.empty()) {
        ImGui::Spacing();
        ImGui::TextWrapped("There are no numbers to draw in this run.");
        return;
    }
    const int keyCount = resultChartKeyCount(set);
    chartX = std::clamp(chartX, 0, keyCount - 1);
    chartSeries = std::clamp(chartSeries, -1, keyCount - 1);
    if (chartSeries == chartX) chartSeries = -1;
    chartMetric = std::clamp(chartMetric, 0, metricCount - 1);

    const ResultChart chart = buildResultChart(set, chartX, chartSeries, chartMetric, stat);
    const std::string& metricKey = set.metricKeys[static_cast<size_t>(chartMetric)];
    const int decimals = metricDecimals(chartMetric);
    const std::string xName = resultChartKeyName(set, chartX);
    const bool spreadMarks = chartSpreadBars && stat != ResultStat::Spread; // для статистики "розкид" позначки не потрібні
    const bool bars = (chartKind == ChartKind::Bars) || (chartKind == ChartKind::Auto && !chart.numericX);
    const bool numericAxis = !bars && chart.numericX; // точки на числовій осі
    const size_t seriesCount = chart.series.size(), xCount = chart.xLabels.size();
    const bool legend = (chartSeries >= 0);

    // вибір змінився: вікно перегляду до початкового
    {
        char key[160];
        std::snprintf(key, sizeof(key), "%d|%d|%d|%d|%d|%d|%d|", chartX, chartSeries, chartMetric, static_cast<int>(stat),
                      bars ? 1 : 0, chartFromZero ? 1 : 0, spreadMarks ? 1 : 0);
        const std::string viewKey = key + folderPath;
        if (viewKey != chartViewKey) {
            chartViewKey = viewKey;
            chartView = ChartView{};
            chartPanning = false;
            chartBoxArmed = false;
            chartBoxDragging = false;
        }
        // виділені значення X належать осі X цього запуску
        const std::string focusKey = std::to_string(chartX) + "|" + folderPath;
        if (focusKey != chartFocusKey) {
            chartFocusKey = focusKey;
            chartFocus.clear();
        }
        // еталон порівняння належить ще й вибору Split by
        const std::string baseKey = std::to_string(chartX) + "|" + std::to_string(chartSeries) + "|" + folderPath;
        if (baseKey != chartBaseKey) {
            chartBaseKey = baseKey;
            chartBaseSet = false;
        }
    }


    // --- область графіка ---
    // діаграма ліворуч, розділи налаштувань праворуч (у вузькому вікні під нею)
    const ImVec2 tabAvail = ImGui::GetContentRegionAvail();
    const bool sideBySide = tabAvail.x >= 760.0f;
    const float sideW = 290.0f;
    const float areaW = sideBySide ? tabAvail.x - sideW - ImGui::GetStyle().ItemSpacing.x : 0.0f;
    const float areaH = sideBySide ? std::max(160.0f, tabAvail.y) : std::max(220.0f, tabAvail.y * 0.6f);
    ImGui::BeginChild("##ChartArea", ImVec2(areaW, areaH), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (!chart.any) {
        ImGui::TextDisabled("There are no successful runs to draw.");
    } else if (size.x < 220.0f || size.y < 120.0f) {
        ImGui::TextDisabled("The window is too small for the chart.");
    } else {
        // Невидима кнопка на всю область: графік отримує мишу, коліщатко не прокручує сторінку
        ImGui::InvisibleButton("##ChartCanvas", size,
                               ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight);
        const bool canvasHovered = ImGui::IsItemHovered();
        if (canvasHovered) chartHoverFrame = ImGui::GetFrameCount();
        ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);

        ImGuiIO& io = ImGui::GetIO();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float lineH = ImGui::GetTextLineHeight();
        const ChartDraw::Palette pal = ChartDraw::screenPalette();
        const ImU32 textCol = pal.text, dimCol = pal.dim, labelBg = pal.box;

        // X в од. даних: на числовій осі саме значення, інакше номер значення (крок 1)
        auto xData = [&](size_t x) { return numericAxis ? chart.xNumbers[x] : static_cast<double>(x); };

        // Початкове вікно: уся вісь X із полями, Y - круглі поділки навколо значень
        AxisRange baseX{ -0.5, static_cast<double>(xCount) - 0.5 };
        if (numericAxis) {
            const double first = chart.xNumbers.front(), last = chart.xNumbers.back();
            const double pad = (last - first > 1e-12) ? (last - first) * 0.06 : 1.0;
            baseX = AxisRange{ first - pad, last + pad };
        }
        double dataLo = spreadMarks ? chart.minLow : chart.minValue;
        double dataHi = spreadMarks ? chart.maxHigh : chart.maxValue;
        if (chartFromZero || bars) { // стовпчик не від нуля: висота нічого не означає
            dataLo = std::min(dataLo, 0.0);
            dataHi = std::max(dataHi, 0.0);
        }
        const int maxTicks = std::clamp(static_cast<int>(size.y / 55.0f), 3, 9);
        const AxisTicks baseTicks = niceAxisTicks(dataLo, dataHi, maxTicks);
        const AxisRange baseY{ baseTicks.first, baseTicks.last() };

        // Поточне вікно
        AxisRange viewX = chartView.custom ? chartView.x : baseX;
        AxisRange viewY = chartView.custom ? chartView.y : baseY;
        auto setView = [&](const AxisRange& x, const AxisRange& y) {
            viewX = x;
            viewY = y;
            chartView.custom = true;
            chartView.x = x;
            chartView.y = y;
        };

        // Поля: ліворуч підписи Y, знизу підписи X і назва осі, праворуч легенда
        // рахуємо двічі, якщо вікно змінилося: ширина підписів Y залежить від поділок
        float legendW = 0.0f;
        if (legend) {
            for (const std::string& name : chart.series) legendW = std::max(legendW, ImGui::CalcTextSize(name.c_str()).x + 18.0f);
            legendW = std::max(legendW, ImGui::CalcTextSize(resultChartKeyName(set, chartSeries).c_str()).x) + 20.0f;
        }
        std::vector<double> yTicks;
        int yTickDecimals = 0;
        ImVec2 p0, p1; // кути поля графіка
        auto layout = [&]() {
            yTicks = axisTickValues(viewY, maxTicks, &yTickDecimals);
            float yLabelW = ImGui::CalcTextSize("0000.000").x; // не менше, ніж треба підпису лінійки
            for (double v : yTicks) yLabelW = std::max(yLabelW, ImGui::CalcTextSize(formatResultNumber(v, yTickDecimals).c_str()).x);
            p0 = ImVec2(origin.x + yLabelW + 16.0f, origin.y + lineH + 8.0f);
            p1 = ImVec2(origin.x + size.x - legendW - 12.0f, origin.y + size.y - lineH * 2.0f - 14.0f);
        };
        layout();
        auto xToScreen = [&](double v) { return p0.x + static_cast<float>((v - viewX.lo) / viewX.span()) * (p1.x - p0.x); };
        auto yToScreen = [&](double v) { return p1.y - static_cast<float>((v - viewY.lo) / viewY.span()) * (p1.y - p0.y); };
        auto xFromScreen = [&](float sx) { return viewX.lo + static_cast<double>((sx - p0.x) / (p1.x - p0.x)) * viewX.span(); };
        auto yFromScreen = [&](float sy) { return viewY.lo + static_cast<double>((p1.y - sy) / (p1.y - p0.y)) * viewY.span(); };

        // ---------------- керування вікном перегляду ----------------
        const ImVec2 mouse = io.MousePos;
        const bool inPlot = canvasHovered && mouse.x >= p0.x && mouse.x <= p1.x && mouse.y >= p0.y && mouse.y <= p1.y;
        const bool keysFree = canvasHovered && !io.WantTextInput;
        bool viewChanged = false;

        // коліщатко: масштаб навколо курсора, Shift - лише X, Ctrl - лише Y
        if (inPlot && io.MouseWheel != 0.0f && !chartBoxDragging) {
            const double factor = std::pow(0.85, static_cast<double>(io.MouseWheel));
            const bool zoomX = !io.KeyCtrl || io.KeyShift;
            const bool zoomY = !io.KeyShift || io.KeyCtrl;
            AxisRange nx = viewX, ny = viewY;
            if (zoomX) nx = zoomAxisRange(viewX, xFromScreen(mouse.x), factor, baseX.span() * 1e-4, baseX.span() * 50.0);
            if (zoomY) ny = zoomAxisRange(viewY, yFromScreen(mouse.y), factor, baseY.span() * 1e-4, baseY.span() * 50.0);
            setView(nx, ny);
            viewChanged = true;
        }
        // СКМ: тягнути полотно
        if (inPlot && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) chartPanning = true;
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) chartPanning = false;
        if (chartPanning && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f)) {
            setView(panAxisRange(viewX, -static_cast<double>(io.MouseDelta.x / (p1.x - p0.x)) * viewX.span()),
                    panAxisRange(viewY, static_cast<double>(io.MouseDelta.y / (p1.y - p0.y)) * viewY.span()));
            viewChanged = true;
        }
        {
            // R або кнопка Reset view
            if ((keysFree && ActionInput::uiPressed(Action::ChartReset)) || chartWantReset) {
                chartView = ChartView{};
                viewX = baseX;
                viewY = baseY;
                chartBoxArmed = chartBoxDragging = false;
                viewChanged = true;
            }
            // F або Fit: увесь графік із позначками розкиду впритул
            if ((keysFree && ActionInput::uiPressed(Action::ChartFit)) || chartWantFit) {
                const double pad = (dataHi - dataLo > 1e-12) ? (dataHi - dataLo) * 0.05 : 1.0;
                setView(baseX, AxisRange{ dataLo - (dataLo < 0.0 || !(chartFromZero || bars) ? pad : 0.0), dataHi + pad });
                viewChanged = true;
            }
            chartWantReset = chartWantFit = false;
        }
        // Ctrl+B: масштаб рамкою, одноразово
        if (keysFree && ActionInput::uiPressed(Action::ChartBoxZoomStart)) {
            chartBoxArmed = true;
            chartBoxDragging = false;
        }
        if (chartBoxArmed) {
            if (ActionInput::uiPressed(Action::BoxZoomCancel) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                chartBoxArmed = chartBoxDragging = false; // скасувати інструмент або не застосовану рамку
            } else if (!chartBoxDragging && inPlot && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                chartBoxDragging = true;
                chartBoxStartX = mouse.x;
                chartBoxStartY = mouse.y;
            } else if (chartBoxDragging && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                const float ax = std::clamp(std::min(chartBoxStartX, mouse.x), p0.x, p1.x), bx = std::clamp(std::max(chartBoxStartX, mouse.x), p0.x, p1.x);
                const float ay = std::clamp(std::min(chartBoxStartY, mouse.y), p0.y, p1.y), by = std::clamp(std::max(chartBoxStartY, mouse.y), p0.y, p1.y);
                if (bx - ax > 4.0f && by - ay > 4.0f) {
                    AxisRange boxX{ xFromScreen(ax), xFromScreen(bx) };
                    AxisRange boxY{ yFromScreen(by), yFromScreen(ay) };
                    if (!io.KeyAlt) boxZoomKeepRatio(viewX, viewY, boxX, boxY); // без Alt зберігаємо співвідношення осей
                    setView(boxX, boxY);
                    viewChanged = true;
                }
                chartBoxArmed = chartBoxDragging = false;
            }
        }
        if (viewChanged) layout();
        // для вікна Save chart image: що показано і розмір поля
        chartTabViewX = viewX;
        chartTabViewY = viewY;
        chartTabFieldW = p1.x - p0.x;
        chartTabFieldH = p1.y - p0.y;
        // поле і видима область для ChartDraw, далі в кадрі не міняються
        ChartDraw::Field field;
        field.p0 = p0;
        field.p1 = p1;
        field.x = viewX;
        field.y = viewY;
        field.bars = bars;
        field.numericAxis = numericAxis;
        const ChartDraw::Focus focus{ &chartFocus, !chartFocus.empty() };

        // ---------------- сітка, осі, підписи ----------------
        const std::string yTitle = resultMetricLabel(metricKey) + " (" + shortStatName(stat) + ")";
        dl->AddText(ImVec2(origin.x + 4.0f, origin.y + 2.0f), textCol, yTitle.c_str());
        if (chartView.custom) {
            const std::string note = "view changed  -  " + actionKeyText(Action::ChartReset) + ": reset";
            dl->AddText(ImVec2(p1.x - ImGui::CalcTextSize(note.c_str()).x, origin.y + 2.0f), dimCol, note.c_str());
        }
        // Значення X під курсором у смузі підписів під віссю (для Alt + ЛКМ)
        // у його проміжку (стовпчики) або не далі пів підпису (числова вісь)
        int axisHover = -1;
        if (canvasHovered && !chartBoxArmed && !chartPanning && mouse.y > p1.y && mouse.y <= p1.y + lineH + 12.0f) {
            float best = 1e9f;
            for (size_t x = 0; x < xCount; ++x) {
                const float cx = xToScreen(xData(x));
                if (cx < p0.x - 0.5f || cx > p1.x + 0.5f) continue;
                const float reach = numericAxis ? std::max(14.0f, ImGui::CalcTextSize(chart.xLabels[x].c_str()).x * 0.5f + 6.0f)
                                                : (p1.x - p0.x) / static_cast<float>(viewX.span()) * 0.5f;
                const float d = std::abs(cx - mouse.x);
                if (d <= reach && d < best) {
                    best = d;
                    axisHover = static_cast<int>(x);
                }
            }
        }
        // сітка, осі й підписи
        auto focused = [&](size_t x) { return focus.has(chart, x); };
        ChartDraw::AxesOptions axesOptions;
        axesOptions.underlinePicked = true;
        axesOptions.hotX = io.KeyAlt ? axisHover : -1;
        ChartDraw::drawAxes(dl, chart, field, pal, focus, yTicks, yTickDecimals, xName, axesOptions);

        // ---------------- точки / стовпчики на екрані ----------------
        using Mark = ChartDraw::Mark;
        float barW = 0.0f;
        const std::vector<Mark> marks = ChartDraw::buildMarks(chart, field, spreadMarks, &barW);

        // ---------------- що під курсором ----------------
        // Part::Value - точка або стовпчик, High / Low - кінець позначки розкиду
        enum class Part { None, Value, High, Low };
        int hover = -1;
        Part hoverPart = Part::None;
        const bool toolBusy = chartBoxArmed || chartPanning;
        if (inPlot && !toolBusy) {
            float best = 12.0f * 12.0f;
            auto dist2 = [&](float x, float y) { return (x - mouse.x) * (x - mouse.x) + (y - mouse.y) * (y - mouse.y); };
            for (size_t i = 0; i < marks.size(); ++i) {
                const Mark& m = marks[i];
                if (bars) {
                    if (mouse.x >= m.left && mouse.x <= m.right) { hover = static_cast<int>(i); hoverPart = Part::Value; }
                } else if (m.visible && dist2(m.px, m.py) < best) {
                    best = dist2(m.px, m.py);
                    hover = static_cast<int>(i);
                    hoverPart = Part::Value;
                }
            }
            // кінці позначок розкиду: лінія - поруч немає точки, стовпчик - курсор біля кінця
            float bestCap = 7.0f * 7.0f;
            for (size_t i = 0; i < marks.size(); ++i) {
                const Mark& m = marks[i];
                if (!m.hasSpread) continue;
                if (!bars && hoverPart == Part::Value) break;
                if (m.top >= p0.y && m.top <= p1.y && dist2(m.px, m.top) < bestCap) {
                    bestCap = dist2(m.px, m.top);
                    hover = static_cast<int>(i);
                    hoverPart = Part::High;
                }
                if (m.bottom >= p0.y && m.bottom <= p1.y && dist2(m.px, m.bottom) < bestCap) {
                    bestCap = dist2(m.px, m.bottom);
                    hover = static_cast<int>(i);
                    hoverPart = Part::Low;
                }
            }
        }
        // Alt + ЛКМ: значення під віссю - виділити / зняти, порожнє місце - зняти всі
        if (canvasHovered && !toolBusy && io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            if (axisHover >= 0) {
                const std::string& label = chart.xLabels[static_cast<size_t>(axisHover)];
                if (chartFocus.count(label) > 0) chartFocus.erase(label);
                else chartFocus.insert(label);
            } else if (hover < 0) {
                chartFocus.clear();
            }
        }
        // ЛКМ без клавіш: точка під курсором стає еталоном, ще раз або повз - зняти
        if (inPlot && !toolBusy && !io.KeyAlt && !io.KeyCtrl && !io.KeyShift && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            if (hover >= 0) {
                const Mark& m = marks[static_cast<size_t>(hover)];
                const bool same = chartBaseSet && chartBaseSeries == chart.series[m.series] && chartBaseX == chart.xLabels[m.x];
                chartBaseSet = !same;
                chartBaseSeries = chart.series[m.series];
                chartBaseX = chart.xLabels[m.x];
            } else {
                chartBaseSet = false;
            }
        }
        int baseIdx = -1; // еталон серед намальованих позначок, може не бути
        for (size_t i = 0; chartBaseSet && i < marks.size(); ++i) {
            if (chart.series[marks[i].series] == chartBaseSeries && chart.xLabels[marks[i].x] == chartBaseX) baseIdx = static_cast<int>(i);
        }
        const double baseValue = baseIdx >= 0 ? chart.values[marks[static_cast<size_t>(baseIdx)].series][marks[static_cast<size_t>(baseIdx)].x] : 0.0;
        const RatioFormat ratioFormat = static_cast<RatioFormat>(std::clamp(chartRatioFormat, 0, 2));

        // Alt або галочка: лінійки від усіх точок. Під час рамки Alt належить їй
        const bool altHeld = io.KeyAlt && !toolBusy && ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);
        const bool rulersForAll = (altHeld || chartRulersAll) && !toolBusy;

        // ---------------- малювання ----------------
        auto withAlpha = [](ImU32 color, int alpha) { return ChartDraw::withAlpha(color, alpha); };
        auto dashed = [&](ImVec2 a, ImVec2 b, ImU32 color, float thickness, float dash, float gap) {
            ChartDraw::dashedLine(dl, a, b, color, thickness, dash, gap);
        };
        auto spreadMark = [&](const Mark& m, ImU32 color, float thickness) { ChartDraw::spreadMark(dl, m, color, thickness); };
        // лінійка від точки до осей
        auto ruler = [&](const Mark& m, float y, ImU32 color, float dash, float gap) { ChartDraw::ruler(dl, field, m, y, color, dash, gap); };

        dl->PushClipRect(ImVec2(p0.x, p0.y - 1.0f), ImVec2(p1.x + 1.0f, p1.y + 1.0f), true);
        // стовпчики або лінії з точками, точку під курсором малюємо нижче
        // Alt над точкою: решта точок рисками
        ChartDraw::MarksOptions marksOptions;
        marksOptions.hover = hover;
        marksOptions.dashesInstead = altHeld && hover >= 0;
        ChartDraw::drawMarks(dl, chart, field, marks, pal, focus, marksOptions);

        // лінійки від усіх (Alt): та що під курсором яскрава
        if (rulersForAll) {
            for (size_t i = 0; i < marks.size(); ++i) {
                if (static_cast<int>(i) == hover || !focused(marks[i].x)) continue;
                ruler(marks[i], marks[i].py, withAlpha(ChartDraw::seriesColor(marks[i].series), hover >= 0 ? 55 : 150), 5.0f, 4.0f);
            }
        }
        if (hover >= 0) {
            const Mark& m = marks[static_cast<size_t>(hover)];
            const ImU32 color = ChartDraw::seriesColor(m.series);
            if (!chartHoverRulers) {
                // лінійки під курсором вимкнено галочкою
            } else if (hoverPart == Part::Value) {
                ruler(m, m.py, IM_COL32(255, 255, 255, 220), 5.0f, 4.0f);
                if (altHeld && m.hasSpread) {
                    // з Alt ще й від обох кінців позначки розкиду
                    ruler(m, m.top, color, 2.0f, 3.0f);
                    ruler(m, m.bottom, color, 2.0f, 3.0f);
                }
            } else {
                // кінець позначки розкиду: дрібніший пунктир і слабка лінійка самого значення
                ruler(m, m.py, IM_COL32(255, 255, 255, 70), 5.0f, 4.0f);
                ruler(m, hoverPart == Part::High ? m.top : m.bottom, color, 2.0f, 3.0f);
            }
            if (!bars) { // точка під курсором і її позначка поверх решти, жирніші
                spreadMark(m, color, 2.5f);
                dl->AddCircleFilled(ImVec2(m.px, m.py), 6.0f, color);
                dl->AddCircle(ImVec2(m.px, m.py), 8.5f, IM_COL32(255, 255, 255, 230), 0, 1.5f);
            }
            if (hoverPart != Part::Value) {
                const float capY = (hoverPart == Part::High) ? m.top : m.bottom;
                dl->AddLine(ImVec2(m.px - 7.0f, capY), ImVec2(m.px + 7.0f, capY), IM_COL32(255, 255, 255, 255), 2.5f);
            }
        }

        // ---------------- порівняння з еталоном ----------------
        // рівень еталона, рамка і підписи над стовпчиками / точками
        if (baseIdx >= 0) {
            ChartDraw::ComparisonOptions compare;
            compare.hover = hover;
            compare.allLabels = chartShowRatios; // без Show ratios лише під курсором і еталон
            compare.format = ratioFormat;
            compare.barWidth = barW;
            ChartDraw::drawComparison(dl, chart, field, marks, pal, focus, baseIdx, compare);
        }
        dl->PopClipRect();

        // підписи лінійок біля осей: число на осі Y, значення параметра на осі X
        // faint - напівпрозоре тло і сірий текст
        auto yAxisLabel = [&](float y, double value, ImU32 border, bool faint = false) {
            ChartDraw::yAxisLabel(dl, field, pal, y, value, decimals + 1, border, faint);
        };
        auto xAxisLabel = [&](float x, const std::string& text, ImU32 border) {
            if (x < p0.x || x > p1.x) return;
            const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
            const ImVec2 a(x - ts.x * 0.5f - 5.0f, p1.y + 4.0f), b(x + ts.x * 0.5f + 5.0f, p1.y + 8.0f + lineH);
            dl->AddRectFilled(a, b, labelBg, 3.0f);
            dl->AddRect(a, b, border, 3.0f);
            dl->AddText(ImVec2(a.x + 5.0f, p1.y + 6.0f), textCol, text.c_str());
        };
        if (rulersForAll) {
            // Числа всіх точок на осі Y, ті що перекриваються пропускаємо
            // числа точки під курсором займають місце наперед, решта блякліші
            ChartDraw::RulerLabelOptions labels;
            if (hover >= 0 && chartHoverRulers) {
                const Mark& h = marks[static_cast<size_t>(hover)];
                if (hoverPart == Part::High) labels.taken.push_back(h.top);
                else if (hoverPart == Part::Low) labels.taken.push_back(h.bottom);
                else {
                    labels.taken.push_back(h.py);
                    if (altHeld && h.hasSpread && h.py - h.top >= lineH + 5.0f) {
                        labels.taken.push_back(h.top);
                        labels.taken.push_back(h.bottom);
                    }
                }
            }
            labels.skip = hover;
            labels.borderAlpha = hover >= 0 ? 130 : 200;
            labels.faint = hover >= 0;
            labels.decimals = decimals + 1;
            ChartDraw::drawRulerLabels(dl, chart, field, marks, pal, focus, labels);
        }
        if (hover >= 0 && chartHoverRulers) {
            const Mark& m = marks[static_cast<size_t>(hover)];
            const double value = chart.values[m.series][m.x], deviation = chart.spread[m.series][m.x];
            if (hoverPart == Part::High) yAxisLabel(m.top, value + deviation, ChartDraw::seriesColor(m.series));
            else if (hoverPart == Part::Low) yAxisLabel(m.bottom, value - deviation, ChartDraw::seriesColor(m.series));
            else {
                // з Alt: числа кінців розкиду (якщо не налазять на число значення)
                if (altHeld && m.hasSpread && m.py - m.top >= lineH + 5.0f) {
                    yAxisLabel(m.top, value + deviation, ChartDraw::seriesColor(m.series));
                    yAxisLabel(m.bottom, value - deviation, ChartDraw::seriesColor(m.series));
                }
                yAxisLabel(m.py, value, IM_COL32(255, 255, 255, 220));
            }
            if (!bars) xAxisLabel(m.px, chart.xLabels[m.x], IM_COL32(255, 255, 255, 220));
        }

        // легенда праворуч
        if (legend) {
            ChartDraw::drawLegend(dl, chart, pal, resultChartKeyName(set, chartSeries), ImVec2(p1.x + 16.0f, p0.y), origin.y + size.y);
        }

        // інструмент рамки: перехрестя, рамка і те, що справді буде показано
        if (chartBoxArmed) {
            const ImU32 toolCol = IM_COL32(255, 220, 120, 230);
            // підказка клавіш інструмента в рядку стану сторінки (hover() -> ChartBoxZoom)
            boxZoomFrame = ImGui::GetFrameCount();
            if (inPlot && !chartBoxDragging) {
                dashed(ImVec2(p0.x, mouse.y), ImVec2(p1.x, mouse.y), toolCol, 1.0f, 3.0f, 3.0f);
                dashed(ImVec2(mouse.x, p0.y), ImVec2(mouse.x, p1.y), toolCol, 1.0f, 3.0f, 3.0f);
            }
            if (chartBoxDragging) {
                const float ax = std::clamp(std::min(chartBoxStartX, mouse.x), p0.x, p1.x), bx = std::clamp(std::max(chartBoxStartX, mouse.x), p0.x, p1.x);
                const float ay = std::clamp(std::min(chartBoxStartY, mouse.y), p0.y, p1.y), by = std::clamp(std::max(chartBoxStartY, mouse.y), p0.y, p1.y);
                dl->AddRectFilled(ImVec2(ax, ay), ImVec2(bx, by), IM_COL32(255, 220, 120, 28));
                dl->AddRect(ImVec2(ax, ay), ImVec2(bx, by), toolCol);
                if (!io.KeyAlt && bx - ax > 4.0f && by - ay > 4.0f) {
                    AxisRange boxX{ xFromScreen(ax), xFromScreen(bx) };
                    AxisRange boxY{ yFromScreen(by), yFromScreen(ay) };
                    boxZoomKeepRatio(viewX, viewY, boxX, boxY);
                    const ImVec2 a(xToScreen(boxX.lo), yToScreen(boxY.hi)), b(xToScreen(boxX.hi), yToScreen(boxY.lo));
                    dl->PushClipRect(p0, ImVec2(p1.x + 1.0f, p1.y + 1.0f), true);
                    dashed(a, ImVec2(b.x, a.y), toolCol, 1.0f, 4.0f, 4.0f);
                    dashed(ImVec2(b.x, a.y), b, toolCol, 1.0f, 4.0f, 4.0f);
                    dashed(b, ImVec2(a.x, b.y), toolCol, 1.0f, 4.0f, 4.0f);
                    dashed(ImVec2(a.x, b.y), a, toolCol, 1.0f, 4.0f, 4.0f);
                    dl->PopClipRect();
                }
            }
        }

        if (hover >= 0) {
            const Mark& m = marks[static_cast<size_t>(hover)];
            ImGui::BeginTooltip();
            ImGui::Text("%s = %s", xName.c_str(), chart.xLabels[m.x].c_str());
            if (legend) ImGui::Text("%s = %s", resultChartKeyName(set, chartSeries).c_str(), chart.series[m.series].c_str());
            ImGui::Separator();
            ImGui::Text("%s: %s", yTitle.c_str(), formatResultNumber(chart.values[m.series][m.x], decimals).c_str());
            if (baseIdx >= 0 && hover != baseIdx) {
                ImGui::Text("vs baseline (%s%s%s): %s", chartBaseSeries.c_str(), chartBaseSeries.empty() ? "" : ", ", chartBaseX.c_str(),
                            resultRatioText(chart.values[m.series][m.x], baseValue, RatioFormat::Both).c_str());
            } else if (baseIdx >= 0) {
                ImGui::TextUnformatted("this is the baseline");
            }
            if (hoverPart == Part::High || hoverPart == Part::Low) {
                const double sign = (hoverPart == Part::High) ? 1.0 : -1.0;
                ImGui::Text("value %s spread: %s", sign > 0.0 ? "+" : "-",
                            formatResultNumber(chart.values[m.series][m.x] + sign * chart.spread[m.series][m.x], decimals).c_str());
            }
            ImGui::TextDisabled("spread (std dev): %s", formatResultNumber(chart.spread[m.series][m.x], decimals).c_str());
            ImGui::TextDisabled("successful runs: %d", chart.count[m.series][m.x]);
            ImGui::EndTooltip();
        }
    }
    ImGui::EndChild();

    // --- налаштування діаграми: розділи Data / Look / View / Compare / Export ---
    static const SectionUiOptions fallbackUi;
    const SectionUiOptions& ui = sectionUi ? *sectionUi : fallbackUi;
    if (sideBySide) {
        ImGui::SameLine();
        ImGui::BeginChild("##ChartSide", ImVec2(0.0f, areaH), ImGuiChildFlags_Borders);
    }
    auto one = [](const std::string& text) { return std::vector<SectionSummaryItem>{ SectionSummaryItem{ "summary", text, true } }; };
    auto fieldHelp = [](const char* what, std::initializer_list<Action> actions = {}) {
        SectionField::help(HelpUi::actionHelp("", what, actions));
    };
    const int seriesKey = chartSeries; // вибір цього кадру (розділ Data може змінити chartSeries)

    // експорт: ті самі числа таблицею (рядок на X, стовпець на лінію)
    auto build = [&]() {
        TextTable table;
        table.headers.push_back(legend ? xName + " \\ " + resultChartKeyName(set, seriesKey) : xName);
        for (const std::string& name : chart.series) {
            table.headers.push_back(name.empty() ? metricKey + " (" + shortStatName(stat) + ")" : name);
        }
        for (size_t x = 0; x < xCount; ++x) {
            std::vector<std::string> cells = { chart.xLabels[x] };
            for (size_t sIdx = 0; sIdx < seriesCount; ++sIdx) {
                cells.push_back(chart.count[sIdx][x] > 0 ? formatResultNumber(chart.values[sIdx][x], decimals) : "-");
            }
            table.rows.push_back(cells);
        }
        return table;
    };

    SectionGroup sections("exp.charts", session.sectionGroups, ui, 0);

    sections.add("data", "Data", one(resultMetricLabel(metricKey) + " by " + xName), [&]() {
        auto keyCombo = [&](const char* id, int& value, bool allowNone, int other) {
            const std::string preview = (value < 0) ? std::string("(none)") : resultChartKeyName(set, value);
            SectionField::value("%s", preview.c_str());
            if (ImGui::BeginCombo(id, preview.c_str())) {
                if (allowNone && ImGui::Selectable("(none)", value < 0)) value = -1;
                for (int k = 0; k < keyCount; ++k) {
                    if (k == other) continue;
                    if (ImGui::Selectable(resultChartKeyName(set, k).c_str(), k == value)) value = k;
                }
                ImGui::EndCombo();
            }
        };
        fieldHelp("What goes along the horizontal axis: a swept parameter or the route.");
        SectionField::label("x", "X axis", ui);
        keyCombo("##ChartX", chartX, false, chartSeries);
        fieldHelp("One line (or one bar colour) per value of this parameter. (none) = one line over all runs.");
        SectionField::label("split", "Split by", ui);
        keyCombo("##ChartSeries", chartSeries, true, chartX);
        ImGui::BeginDisabled(chartSeries < 0);
        if (ImGui::Button("<-> Swap X and Split##Chart")) std::swap(chartX, chartSeries);
        ImGui::EndDisabled();
        HelpUi::itemTip("Swap", "Exchange the parameter of the X axis and the Split by parameter.");
        fieldHelp("The measured number that is drawn.");
        SectionField::label("number", "Number", ui);
        SectionField::value("%s", resultMetricLabel(set.metricKeys[static_cast<size_t>(chartMetric)]).c_str());
        if (ImGui::BeginCombo("##ChartMetric", resultMetricLabel(set.metricKeys[static_cast<size_t>(chartMetric)]).c_str())) {
            for (int m = 0; m < metricCount; ++m) {
                if (ImGui::Selectable(resultMetricLabel(set.metricKeys[static_cast<size_t>(m)]).c_str(), m == chartMetric)) chartMetric = m;
            }
            ImGui::EndCombo();
        }
        fieldHelp("What a point shows for the successful runs: mean, median, smallest, largest value, or the spread = standard deviation.");
        SectionField::label("stat", "Statistic", ui);
        SectionField::value("%s", resultStatName(stat));
        if (ImGui::BeginCombo("##ChartStat", resultStatName(stat))) {
            for (ResultStat s : { ResultStat::Mean, ResultStat::Median, ResultStat::Min, ResultStat::Max, ResultStat::Spread }) {
                if (ImGui::Selectable(resultStatName(s), s == stat)) stat = s;
            }
            ImGui::EndCombo();
        }
    });

    sections.add("look", "Look", one(std::string(bars ? "Bars" : "Line") + (spreadMarks ? ", spread marks" : "")), [&]() {
        static const char* const kindNames[] = { "Auto", "Line", "Bars" };
        int kind = static_cast<int>(chartKind);
        fieldHelp("Auto: a line when the X values are numbers (a range), bars when they are names (a list).");
        if (SectionField::combo("kind", "Chart", &kind, kindNames, 3, ui)) chartKind = static_cast<ChartKind>(kind);
        fieldHelp("Thin vertical marks: the value minus / plus the standard deviation of the runs of this point. "
                  "Two points whose marks overlap do not really differ.");
        SectionField::checkbox("spread", "Spread marks", &chartSpreadBars, ui);
        fieldHelp("Start the vertical axis at zero: the real size of the difference is visible. "
                  "Off = the axis is stretched over the values. Bars always start at zero.");
        SectionField::checkbox("zero", "Y from zero", &chartFromZero, ui);
    });

    SectionExtras viewExtras;
    viewExtras.help = HelpUi::actionHelp("Chart Controls", "They work while the cursor is over the chart.",
                                         { Action::ChartZoom, Action::ChartZoomX, Action::ChartZoomY, Action::ChartPan, Action::ChartReset,
                                           Action::ChartFit, Action::ChartBoxZoomStart, Action::ChartRulersAll, Action::ChartHighlightX,
                                           Action::ChartBaseline });
    sections.addEx("view", "View", one(chartView.custom ? "zoomed" : "whole chart"), [&]() {
        if (ImGui::Button("Reset##ChartView")) chartWantReset = true;
        HelpUi::itemTip(nullptr, nullptr, { Action::ChartReset });
        UiFlow::sameLine(UiFlow::buttonWidth("Fit"));
        if (ImGui::Button("Fit##ChartView")) chartWantFit = true;
        HelpUi::itemTip(nullptr, nullptr, { Action::ChartFit });
        UiFlow::sameLine(UiFlow::buttonWidth("Box zoom"));
        if (ImGui::Button("Box zoom##ChartView")) {
            chartBoxArmed = true;
            chartBoxDragging = false;
        }
        HelpUi::itemTip("Box Zoom", "Then drag a rectangle on the chart: it becomes the visible area.",
                        { Action::ChartBoxZoomStart, Action::BoxZoomDraw, Action::BoxZoomFreeRatio, Action::BoxZoomCancel });
        fieldHelp("Dashed lines from the point under the cursor to the axes, with the exact number at the axis.");
        SectionField::checkbox("rulers", "Hover rulers", &chartHoverRulers, ui);
        fieldHelp("Rulers from all points to the axes. This choice is also used for the saved image.", { Action::ChartRulersAll });
        SectionField::checkbox("rulersAll", "All rulers", &chartRulersAll, ui);
        ImGui::BeginDisabled(chartFocus.empty());
        if (ImGui::Button("Clear highlight##ChartView")) chartFocus.clear();
        ImGui::EndDisabled();
        HelpUi::itemTip("Clear Highlight", "Highlighted values of the X axis stay bright, the others fade. This removes the highlight.",
                        { Action::ChartHighlightX });
    }, viewExtras);

    std::string baseText = "no baseline";
    if (chartBaseSet) baseText = chartBaseSeries + (chartBaseSeries.empty() ? "" : ", ") + xName + " " + chartBaseX;
    sections.add("compare", "Compare", one(baseText), [&]() {
        ImGui::PushTextWrapPos(0.0f);
        if (chartBaseSet) {
            ImGui::Text("Baseline: %s", baseText.c_str());
        } else {
            ImGui::TextDisabled("Click a bar or a point: it becomes the baseline.");
        }
        ImGui::PopTextWrapPos();
        ImGui::BeginDisabled(!chartBaseSet);
        if (ImGui::Button("Clear baseline##ChartView")) chartBaseSet = false;
        ImGui::EndDisabled();
        HelpUi::itemTip("Clear Baseline", "The values are no longer compared with a baseline.", { Action::ChartBaseline });
        fieldHelp("Write over every bar / point how it compares with the baseline. A label is written upright when it does not fit, "
                  "and left out when there is no room at all. Without the tick only the bar under the cursor has a label.",
                  { Action::ChartZoomX });
        SectionField::checkbox("ratios", "Show ratios", &chartShowRatios, ui);
        fieldHelp("How the comparison is written: times (value / baseline), percent ((value / baseline - 1) * 100) or both.");
        SectionField::label("ratioAs", "Written as", ui);
        SectionField::valueOf(chartRatioFormat, "x1.84\0+84 %\0x1.84 (+84 %)\0");
        ImGui::Combo("##ChartRatioAs", &chartRatioFormat, "x1.84\0+84 %\0x1.84 (+84 %)\0");
    });

    sections.add("export", "Export", one("image, table"), [&]() {
        ImGui::BeginDisabled(!chart.any || chartTabFieldW < 1.0f);
        if (ImGui::Button("Save image...##ChartView")) {
            // вікно починає з того, що показано зараз
            chartExport = ChartExport{};
            chartExport.open = true;
            chartExport.x = chartExport.screenX = chartTabViewX;
            chartExport.y = chartExport.screenY = chartTabViewY;
            chartExport.screenW = chartTabFieldW;
            chartExport.screenH = chartTabFieldH;
            chartExport.showSpread = chartSpreadBars;
            chartExport.showRulers = chartRulersAll;
            chartExport.showRatios = chartBaseSet;
            chartExport.baseSet = chartBaseSet;
            chartExport.baseSeries = chartBaseSeries;
            chartExport.baseX = chartBaseX;
            std::string name = "chart_" + metricKey + "_by_" + xName;
            for (char& ch : name) if (ch == ' ') ch = '_';
            std::snprintf(chartExport.fileName, sizeof(chartExport.fileName), "%s", name.c_str());
        }
        ImGui::EndDisabled();
        HelpUi::itemTip("Save Chart Image", "Opens the window of the chart picture: size, cutting the empty parts off, light or dark theme, "
                                            "what to show. The picture is written as a PNG file into the folder of this run. "
                                            "The chart of this tab does not change.");
        renderExportButtons("chart", build, "export_chart_" + metricKey, session);
    });

    sections.render();
    if (sideBySide) ImGui::EndChild();

    if (chart.any) renderChartExportWindow(chart, bars, numericAxis, metricKey, xName, decimals, session);
    else chartExport.open = false;
}

// ========== Вікно Save chart image ==========
// Ліворуч картинка, якою вона піде у файл (знімає з екрана App), праворуч налаштування
void ExperimentResultsView::renderChartExportWindow(const ResultChart& chart, bool bars, bool numericAxis,
                                                    const std::string& metricKey, const std::string& xName, int decimals,
                                                    SessionContext& session) {
    ChartExport& ex = chartExport;
    if (!ex.open) return;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f)); // по центру
    ImGui::SetNextWindowSize(ImVec2(viewport->Size.x * 0.94f, viewport->Size.y * 0.90f), ImGuiCond_Appearing);
    // Модальне вікно з помітною рамкою
    const char* popupName = "Save chart image###ChartExportWindow";
    if (!ImGui::IsPopupOpen(popupName)) ImGui::OpenPopup(popupName);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    // рамка кольору акценту (#80c0ff), край під курсором для зміни розміру біло-блакитний
    const ImU32 edgeHot = IM_COL32(215, 235, 255, 255);
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(128, 192, 255, 230));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 150));
    ImGui::PushStyleColor(ImGuiCol_SeparatorHovered, edgeHot);
    ImGui::PushStyleColor(ImGuiCol_SeparatorActive, IM_COL32(255, 255, 255, 255));
    ImGui::PushStyleColor(ImGuiCol_ResizeGripHovered, edgeHot);
    ImGui::PushStyleColor(ImGuiCol_ResizeGripActive, IM_COL32(255, 255, 255, 255));
    const bool visible = ImGui::BeginPopupModal(popupName, &ex.open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor(6);
    ImGui::PopStyleVar();
    if (!visible) return; // закрито хрестиком або ще не відкрилося

    const bool shot = ex.shotNext; // цей кадр знімається, ручки не малюємо
    ex.shotNext = false;
    const size_t seriesCount = chart.series.size(), xCount = chart.xLabels.size();
    const bool hasSeries = (chartSeries >= 0);
    const bool legendOn = ex.showLegend && hasSeries;
    const bool spreadOn = ex.showSpread && stat != ResultStat::Spread;
    const bool focusOn = ex.showHighlight && !chartFocus.empty();
    const ChartDraw::Focus focus{ &chartFocus, focusOn };

    // Кольори теми
    const ChartDraw::Palette pal = ChartDraw::picturePalette(ex.lightTheme);
    const ImU32 backgroundCol = ex.lightTheme ? IM_COL32(255, 255, 255, 255) : IM_COL32(28, 28, 31, 255);

    // Уся область даних (Crop to data): X із полями, Y із позначками розкиду і 5 % запасу
    AxisRange dataX{ -0.5, static_cast<double>(xCount) - 0.5 };
    if (numericAxis && xCount > 0) {
        const double first = chart.xNumbers.front(), last = chart.xNumbers.back();
        const double pad = (last - first > 1e-12) ? (last - first) * 0.06 : 1.0;
        dataX = AxisRange{ first - pad, last + pad };
    }
    double dataLo = spreadOn ? chart.minLow : chart.minValue, dataHi = spreadOn ? chart.maxHigh : chart.maxValue;
    if (chartFromZero || bars) {
        dataLo = std::min(dataLo, 0.0);
        dataHi = std::max(dataHi, 0.0);
    }
    const double dataPad = (dataHi - dataLo > 1e-12) ? (dataHi - dataLo) * 0.05 : 1.0;
    // зверху більший запас під підписи порівняння
    const AxisRange dataY{ dataLo - (dataLo < 0.0 ? dataPad : 0.0), dataHi + dataPad * ((ex.showRatios && ex.baseSet) ? 3.0 : 1.0) };

    const float panelW = 370.0f; // підписи рядків мають вміщатися цілком
    const float minW = 320.0f, minH = 240.0f; // менша картинка нечитабельна

    // ================= ліворуч: картинка =================
    ImGui::BeginChild("##ChartExportPreview", ImVec2(-panelW - ImGui::GetStyle().ItemSpacing.x, 0.0f), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoMove);
    ImGui::SetWindowFontScale(ex.fontScale);
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImGuiIO& io = ImGui::GetIO();
        const float lineH = ImGui::GetTextLineHeight();
        const ImVec2 areaPos = ImGui::GetCursorScreenPos();
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        ex.maxW = std::max(minW, std::floor(avail.x));   // знімаємо з екрана, тож не більша за це місце
        ex.maxH = std::max(minH, std::floor(avail.y));

        // Поля: ліворуч підписи Y, зверху назва, знизу підписи X і назва осі, праворуч легенда
        const std::string yTitle = resultMetricLabel(metricKey) + " (" + shortStatName(stat) + ")";
        const std::string seriesTitle = hasSeries ? resultChartKeyName(set, chartSeries) : std::string();
        float legendW = 0.0f;
        if (legendOn) {
            for (const std::string& name : chart.series) legendW = std::max(legendW, ImGui::CalcTextSize(name.c_str()).x + 18.0f);
            legendW = std::max(legendW, ImGui::CalcTextSize(seriesTitle.c_str()).x) + 20.0f;
        }
        const int maxTicks = std::clamp(static_cast<int>((ex.imgH > 0.0f ? ex.imgH : ex.screenH) / (55.0f * ex.fontScale)), 3, 9);
        int yTickDecimals = 0;
        const std::vector<double> yTicks = axisTickValues(ex.y, maxTicks, &yTickDecimals);
        float yLabelW = ImGui::CalcTextSize("000.0").x;
        for (double v : yTicks) yLabelW = std::max(yLabelW, ImGui::CalcTextSize(formatResultNumber(v, yTickDecimals).c_str()).x);
        const float marginL = yLabelW + 16.0f;
        const float marginT = ex.showTitle ? lineH + 10.0f : 10.0f;
        const float marginB = lineH * 2.0f + 14.0f;
        const float marginR = (legendOn && !ex.legendInside) ? legendW + 12.0f : 14.0f;

        // перший кадр: поле графіка як у вкладці
        if (ex.initSize) {
            ex.initSize = false;
            ex.imgW = ex.screenW + marginL + marginR;
            ex.imgH = ex.screenH + marginT + marginB;
        }
        // Crop to data: область = усі дані, масштаб (px на одиницю) той самий, міняється розмір картинки
        if (ex.wantCropToData) {
            ex.wantCropToData = false;
            const float fieldW = ex.imgW - marginL - marginR, fieldH = ex.imgH - marginT - marginB;
            const double scaleX = fieldW / ex.x.span(), scaleY = fieldH / ex.y.span();
            ex.x = dataX;
            ex.y = dataY;
            ex.imgW = static_cast<float>(scaleX * dataX.span()) + marginL + marginR;
            ex.imgH = static_cast<float>(scaleY * dataY.span()) + marginT + marginB;
        }
        ex.imgW = std::floor(std::clamp(ex.imgW, minW, ex.maxW));
        ex.imgH = std::floor(std::clamp(ex.imgH, minH, ex.maxH));

        // картинка по центру вільного місця
        const ImVec2 origin(std::floor(areaPos.x + std::max(0.0f, (avail.x - ex.imgW) * 0.5f)),
                            std::floor(areaPos.y + std::max(0.0f, (avail.y - ex.imgH) * 0.5f)));
        const ImVec2 corner(origin.x + ex.imgW, origin.y + ex.imgH);
        const ImVec2 p0(origin.x + marginL, origin.y + marginT), p1(corner.x - marginR, corner.y - marginB); // поле графіка
        const float fieldW = p1.x - p0.x, fieldH = p1.y - p0.y;
        ChartDraw::Field field;
        field.p0 = p0;
        field.p1 = p1;
        field.x = ex.x;
        field.y = ex.y;
        field.bars = bars;
        field.numericAxis = numericAxis;

        // ---- тло, назва, сітка, осі ----
        dl->AddRectFilled(origin, corner, backgroundCol);
        if (ex.showTitle) dl->AddText(ImVec2(origin.x + 6.0f, origin.y + 4.0f), pal.text, yTitle.c_str());
        ChartDraw::AxesOptions axesOptions;
        axesOptions.grid = ex.showGrid;
        ChartDraw::drawAxes(dl, chart, field, pal, focus, yTicks, yTickDecimals, xName, axesOptions);

        // ---- точки / стовпчики ----
        using Mark = ChartDraw::Mark;
        float barW = 0.0f;
        const std::vector<Mark> marks = ChartDraw::buildMarks(chart, field, spreadOn, &barW);
        const float zeroY = field.yToScreen(0.0);

        dl->PushClipRect(ImVec2(p0.x, p0.y - 1.0f), ImVec2(p1.x + 1.0f, p1.y + 1.0f), true);
        ChartDraw::drawMarks(dl, chart, field, marks, pal, focus, ChartDraw::MarksOptions());
        // лінійки від усіх точок до осі Y (у лінії ще й до X)
        if (ex.showRulers) {
            for (const Mark& m : marks) {
                if (!m.visible || !focus.has(chart, m.x)) continue;
                ChartDraw::ruler(dl, field, m, m.py, ChartDraw::withAlpha(ChartDraw::seriesColor(m.series), 150), 5.0f, 4.0f);
            }
        }
        // порівняння з еталоном: рівень, рамка і підписи
        int baseIdx = -1;
        for (size_t i = 0; ex.showRatios && ex.baseSet && i < marks.size(); ++i) {
            if (chart.series[marks[i].series] == ex.baseSeries && chart.xLabels[marks[i].x] == ex.baseX) baseIdx = static_cast<int>(i);
        }
        if (baseIdx >= 0) {
            ChartDraw::ComparisonOptions compare;
            compare.format = static_cast<RatioFormat>(std::clamp(chartRatioFormat, 0, 2));
            compare.barWidth = barW;
            ChartDraw::drawComparison(dl, chart, field, marks, pal, focus, baseIdx, compare);
        }
        dl->PopClipRect();

        // числа лінійок біля осі Y
        if (ex.showRulers) {
            ChartDraw::RulerLabelOptions labels;
            labels.borderAlpha = 220;
            labels.minLeft = origin.x + 1.0f;
            labels.decimals = decimals + 1;
            ChartDraw::drawRulerLabels(dl, chart, field, marks, pal, focus, labels);
        }

        // легенда: праворуч від поля або всередині у правому верхньому куті
        if (legendOn) {
            const float boxH = lineH + 6.0f + static_cast<float>(seriesCount) * (lineH + 3.0f) + 8.0f;
            float lx = p1.x + 16.0f, ly = p0.y;
            if (ex.legendInside) {
                lx = p1.x - legendW - 4.0f;
                ly = p0.y + 8.0f;
                dl->AddRectFilled(ImVec2(lx - 8.0f, ly - 5.0f), ImVec2(p1.x - 6.0f, ly - 5.0f + boxH), pal.box, 3.0f);
                dl->AddRect(ImVec2(lx - 8.0f, ly - 5.0f), ImVec2(p1.x - 6.0f, ly - 5.0f + boxH), pal.grid, 3.0f);
            }
            ChartDraw::drawLegend(dl, chart, pal, seriesTitle, ImVec2(lx, ly), corner.y);
        }

        if (shot) {
            // кадр без ручок готовий: App зніме цей прямокутник
            chartShot.x = origin.x;
            chartShot.y = origin.y;
            chartShot.w = ex.imgW;
            chartShot.h = ex.imgH;
            chartShot.folder = folderPath;
            std::string name = ex.fileName;
            for (char& ch : name) {
                if (ch == ' ' || ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|') ch = '_';
            }
            if (name.empty()) name = "chart";
            chartShot.fileName = name + ".png";
            chartShotReady = true;
            lastSaved = folderPath + "/" + chartShot.fileName;
        } else {
            // ---- ручки обрізання на чотирьох краях поля графіка ----
            // зрізаємо шматок видимої області і на стільки ж меншає картинка: масштаб той самий
            dl->AddRect(origin, corner, IM_COL32(128, 128, 128, 160)); // межа картинки
            struct Edge { const char* id; ImVec2 a, b; bool horizontalDrag; };
            const float grip = 9.0f;
            const Edge edges[4] = {
                { "##cropL", ImVec2(p0.x - grip * 0.5f, p0.y), ImVec2(p0.x + grip * 0.5f, p1.y), true },
                { "##cropR", ImVec2(p1.x - grip * 0.5f, p0.y), ImVec2(p1.x + grip * 0.5f, p1.y), true },
                { "##cropT", ImVec2(p0.x, p0.y - grip * 0.5f), ImVec2(p1.x, p0.y + grip * 0.5f), false },
                { "##cropB", ImVec2(p0.x, p1.y - grip * 0.5f), ImVec2(p1.x, p1.y + grip * 0.5f), false },
            };
            const double unitsPerPxX = ex.x.span() / fieldW, unitsPerPxY = ex.y.span() / fieldH;
            for (int e = 0; e < 4; ++e) {
                const Edge& edge = edges[e];
                ImGui::SetCursorScreenPos(edge.a);
                ImGui::InvisibleButton(edge.id, ImVec2(edge.b.x - edge.a.x, edge.b.y - edge.a.y));
                const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
                if (hot) ImGui::SetMouseCursor(edge.horizontalDrag ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
                const ImU32 color = hot ? IM_COL32(255, 200, 80, 255) : IM_COL32(255, 200, 80, 120);
                const ImVec2 mid((edge.a.x + edge.b.x) * 0.5f, (edge.a.y + edge.b.y) * 0.5f);
                if (edge.horizontalDrag) dl->AddLine(ImVec2(mid.x, mid.y - 22.0f), ImVec2(mid.x, mid.y + 22.0f), color, hot ? 4.0f : 3.0f);
                else dl->AddLine(ImVec2(mid.x - 22.0f, mid.y), ImVec2(mid.x + 22.0f, mid.y), color, hot ? 4.0f : 3.0f);
                if (!ImGui::IsItemActive()) continue;
                // d - на скільки px поле більшає від цього руху миші
                if (e == 0 || e == 1) {
                    float d = (e == 0) ? -io.MouseDelta.x : io.MouseDelta.x;
                    d = std::clamp(d, minW - ex.imgW, ex.maxW - ex.imgW);
                    if (fieldW + d < 40.0f) d = 40.0f - fieldW;
                    ex.imgW += d;
                    if (e == 0) ex.x.lo -= d * unitsPerPxX;
                    else ex.x.hi += d * unitsPerPxX;
                } else {
                    float d = (e == 2) ? -io.MouseDelta.y : io.MouseDelta.y;
                    d = std::clamp(d, minH - ex.imgH, ex.maxH - ex.imgH);
                    if (fieldH + d < 40.0f) d = 40.0f - fieldH;
                    ex.imgH += d;
                    if (e == 2) ex.y.hi += d * unitsPerPxY;
                    else ex.y.lo -= d * unitsPerPxY;
                }
            }

            // ---- краї самої картинки: розмір ----
            // область та сама. Картинка по центру, росте в обидва боки: множник 2 тримає край під курсором
            struct Side { const char* id; ImVec2 a, b; bool horizontalDrag; float sign; };
            const Side sides[4] = {
                { "##sizeL", ImVec2(origin.x - 5.0f, origin.y), ImVec2(origin.x + 3.0f, corner.y), true, -1.0f },
                { "##sizeR", ImVec2(corner.x - 3.0f, origin.y), ImVec2(corner.x + 5.0f, corner.y), true, 1.0f },
                { "##sizeT", ImVec2(origin.x, origin.y - 5.0f), ImVec2(corner.x, origin.y + 3.0f), false, -1.0f },
                { "##sizeB", ImVec2(origin.x, corner.y - 3.0f), ImVec2(corner.x, corner.y + 5.0f), false, 1.0f },
            };
            for (const Side& side : sides) {
                ImGui::SetCursorScreenPos(side.a);
                ImGui::InvisibleButton(side.id, ImVec2(side.b.x - side.a.x, side.b.y - side.a.y));
                const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
                if (!hot) continue;
                ImGui::SetMouseCursor(side.horizontalDrag ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
                const ImU32 color = ImGui::IsItemActive() ? IM_COL32(255, 255, 255, 255) : IM_COL32(215, 235, 255, 255);
                if (side.horizontalDrag) {
                    const float x = side.sign < 0.0f ? origin.x : corner.x;
                    dl->AddLine(ImVec2(x, origin.y), ImVec2(x, corner.y), color, 2.0f);
                    if (ImGui::IsItemActive()) ex.imgW = std::clamp(ex.imgW + 2.0f * side.sign * io.MouseDelta.x, minW, ex.maxW);
                } else {
                    const float y = side.sign < 0.0f ? origin.y : corner.y;
                    dl->AddLine(ImVec2(origin.x, y), ImVec2(corner.x, y), color, 2.0f);
                    if (ImGui::IsItemActive()) ex.imgH = std::clamp(ex.imgH + 2.0f * side.sign * io.MouseDelta.y, minH, ex.maxH);
                }
            }

            // ---- поле графіка: масштаб і зсув, як у вкладці ----
            // коліщатко - масштаб навколо курсора, СКМ - зсув. Кнопка після ручок: над ними миша їхня
            ImGui::SetCursorScreenPos(p0);
            ImGui::InvisibleButton("##exportCanvas", ImVec2(fieldW, fieldH), ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonLeft);
            if (ImGui::IsItemHovered()) exportHoverFrame = ImGui::GetFrameCount();
            // ЛКМ по стовпчику / точці: еталон картинки, ще раз або повз - зняти
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                int hit = -1;
                for (size_t i = 0; i < marks.size(); ++i) {
                    const Mark& m = marks[i];
                    const ImVec2 mp = io.MousePos;
                    const bool inside = bars
                        ? (mp.x >= m.left && mp.x <= m.right && mp.y >= std::min(m.py, zeroY) - 3.0f && mp.y <= std::max(m.py, zeroY) + 3.0f)
                        : ((mp.x - m.px) * (mp.x - m.px) + (mp.y - m.py) * (mp.y - m.py) <= 9.0f * 9.0f);
                    if (inside) hit = static_cast<int>(i);
                }
                const bool same = hit >= 0 && ex.baseSet && chart.series[marks[hit].series] == ex.baseSeries && chart.xLabels[marks[hit].x] == ex.baseX;
                if (hit < 0 || same) {
                    ex.baseSet = false;
                } else {
                    ex.baseSet = true;
                    ex.baseSeries = chart.series[marks[hit].series];
                    ex.baseX = chart.xLabels[marks[hit].x];
                    ex.showRatios = true;
                }
            }
            ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
            ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelX);
            const float wheel = (io.MouseWheel != 0.0f) ? io.MouseWheel : io.MouseWheelH; // Shift + коліщатко може прийти як горизонтальне
            if (ImGui::IsItemHovered() && wheel != 0.0f) {
                const double factor = std::pow(0.85, static_cast<double>(wheel));
                const double ax = ex.x.lo + (io.MousePos.x - p0.x) / fieldW * ex.x.span();
                const double ay = ex.y.lo + (p1.y - io.MousePos.y) / fieldH * ex.y.span();
                if (!io.KeyCtrl || io.KeyShift) ex.x = zoomAxisRange(ex.x, ax, factor, dataX.span() * 1e-4, dataX.span() * 50.0);
                if (!io.KeyShift || io.KeyCtrl) ex.y = zoomAxisRange(ex.y, ay, factor, dataY.span() * 1e-4, dataY.span() * 50.0);
            }
            if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)) {
                ex.x = panAxisRange(ex.x, -static_cast<double>(io.MouseDelta.x) * unitsPerPxX);
                ex.y = panAxisRange(ex.y, static_cast<double>(io.MouseDelta.y) * unitsPerPxY);
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            }
        }
    }
    ImGui::SetWindowFontScale(1.0f);
    ImGui::EndChild();

    // ================= праворуч: налаштування =================
    ImGui::SameLine();
    ImGui::BeginChild("##ChartExportPanel", ImVec2(0.0f, 0.0f));
    // Розділи Size / Look / Show, блок File під ними завжди на виду
    static const SectionUiOptions fallbackUi;
    const SectionUiOptions& ui = sectionUi ? *sectionUi : fallbackUi;
    auto one = [](const std::string& text) { return std::vector<SectionSummaryItem>{ SectionSummaryItem{ "summary", text, true } }; };
    auto fieldHelp = [](const char* what, std::initializer_list<Action> actions = {}) {
        SectionField::help(HelpUi::actionHelp("", what, actions));
    };
    SectionGroup sections("exp.chartExport", session.sectionGroups, ui, 0);

    char sizeText[48];
    std::snprintf(sizeText, sizeof(sizeText), "%.0f x %.0f px", ex.imgW, ex.imgH);
    SectionExtras sizeExtras;
    sizeExtras.help = HelpUi::actionHelp("Changing the Picture with the Mouse",
                                         "A yellow mark on an edge of the chart cuts a part off: the scale stays, the image shrinks. "
                                         "The border of the picture changes its size: the same area is stretched.",
                                         { Action::ExportCrop, Action::ExportZoom, Action::ExportZoomX, Action::ExportZoomY, Action::ExportPan,
                                           Action::ExportBaseline });
    sections.addEx("size", "Size", one(sizeText), [&]() {
        // Готові розміри картинки. Що не вміщається у вікно, вибрати не можна (знімаємо з екрана)
        struct Preset { const char* name; float w, h; };
        const Preset presets[] = { { "800 x 600 (4:3)", 800, 600 },   { "1200 x 900 (4:3)", 1200, 900 }, { "1280 x 720 (16:9)", 1280, 720 },
                                   { "1600 x 900 (16:9)", 1600, 900 }, { "800 x 800 (square)", 800, 800 }, { "1000 x 1000 (square)", 1000, 1000 } };
        fieldHelp("\"As on screen\": the chart field as large as in the Charts tab, the same visible area. "
                  "Grey sizes do not fit this window (make the program window larger).");
        SectionField::label("preset", "Presets", ui);
        if (ImGui::BeginCombo("##ExportPreset", "Choose...")) {
            if (ImGui::Selectable("As on screen")) {
                ex.x = ex.screenX;
                ex.y = ex.screenY;
                ex.initSize = true;
            }
            for (const Preset& preset : presets) {
                const bool fits = preset.w <= ex.maxW && preset.h <= ex.maxH;
                if (ImGui::Selectable(preset.name, false, fits ? 0 : ImGuiSelectableFlags_Disabled)) {
                    ex.imgW = preset.w;
                    ex.imgH = preset.h;
                }
            }
            ImGui::EndCombo();
        }
        int w = static_cast<int>(ex.imgW), h = static_cast<int>(ex.imgH);
        char limits[96];
        std::snprintf(limits, sizeof(limits), "Width of the whole picture, from %.0f to %.0f px (the place in this window).", minW, ex.maxW);
        fieldHelp(limits);
        SectionField::label("width", "Width, px", ui);
        SectionField::value("%d", static_cast<int>(w));
        if (ImGui::InputInt("##ExportW", &w, 0, 0)) ex.imgW = static_cast<float>(w);
        std::snprintf(limits, sizeof(limits), "Height of the whole picture, from %.0f to %.0f px (the place in this window).", minH, ex.maxH);
        fieldHelp(limits);
        SectionField::label("height", "Height, px", ui);
        SectionField::value("%d", static_cast<int>(h));
        if (ImGui::InputInt("##ExportH", &h, 0, 0)) ex.imgH = static_cast<float>(h);
        if (ImGui::Button("Crop to data", ImVec2(-1.0f, 0.0f))) ex.wantCropToData = true;
        HelpUi::itemTip("Crop to Data", "Cut the empty space around the bars / points. The scale stays, the image becomes smaller.",
                        { Action::ExportCrop });
    }, sizeExtras);

    sections.add("look", "Look", one(std::string(ex.lightTheme ? "Light" : "Dark")), [&]() {
        static const char* const themeNames[] = { "Dark", "Light" };
        int theme = ex.lightTheme ? 1 : 0;
        fieldHelp("Dark: as in the program. Light: a white background, for printing.");
        if (SectionField::combo("theme", "Theme", &theme, themeNames, 2, ui)) ex.lightTheme = (theme == 1);
        fieldHelp("Size of all the text of the picture.");
        SectionField::sliderFloat("font", "Text size", &ex.fontScale, 0.8f, 2.0f, "x%.2f", ui);
        ex.fontScale = std::clamp(ex.fontScale, 0.8f, 2.0f);
    });

    sections.add("show", "Show", one("parts of the picture"), [&]() {
        fieldHelp("The number and the statistic above the chart.");
        SectionField::checkbox("title", "Title", &ex.showTitle, ui);
        ImGui::BeginDisabled(!hasSeries);
        fieldHelp("The colours of the lines / bars. Needs a Split by parameter.");
        SectionField::checkbox("legend", "Legend", &ex.showLegend, ui);
        ImGui::BeginDisabled(!ex.showLegend);
        fieldHelp("Put the legend into the top right corner of the chart instead of the right of it.");
        SectionField::checkbox("legendInside", "Legend inside", &ex.legendInside, ui);
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        SectionField::checkbox("grid", "Grid lines", &ex.showGrid, ui);
        ImGui::BeginDisabled(stat == ResultStat::Spread);
        SectionField::checkbox("spread", "Spread marks", &ex.showSpread, ui);
        ImGui::EndDisabled();
        fieldHelp("Dashed lines from all points to the axes with the numbers at the Y axis.");
        SectionField::checkbox("rulers", "All rulers", &ex.showRulers, ui);
        ImGui::BeginDisabled(!ex.baseSet);
        fieldHelp("Labels over the bars / points: how they compare with the baseline. "
                  "Click it again or an empty place to clear. The baseline of the Charts tab does not change.",
                  { Action::ExportBaseline });
        SectionField::checkbox("ratios", "Comparison", &ex.showRatios, ui);
        ImGui::EndDisabled();
        ImGui::BeginDisabled(chartFocus.empty());
        fieldHelp("Keep the values of the X axis highlighted in the Charts tab bright, the others faint.", { Action::ChartHighlightX });
        SectionField::checkbox("highlight", "X highlight", &ex.showHighlight, ui);
        ImGui::EndDisabled();
    });

    sections.render();

    ImGui::SeparatorText("File");
    {
        ImGui::SetNextItemWidth(std::max(60.0f, ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(".png").x - 8.0f));
        ImGui::InputText("##ExportName", ex.fileName, sizeof(ex.fileName));
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::TextUnformatted(".png");
        ImGui::TextDisabled("in the folder of this run");
        const float buttonW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if (ImGui::Button("Save", ImVec2(buttonW, 28.0f))) ex.shotNext = true;
        // у кадрі для знімка підказки не малюємо: потрапили б на картинку
        if (!shot && !ex.shotNext) {
            HelpUi::itemTip("Save Picture", "Write the picture on the left to the file. An existing file of this name is replaced.");
        }
        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(buttonW, 28.0f))) {
            ex.open = false;
            ImGui::CloseCurrentPopup();
        }
        if (!lastSaved.empty()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("Saved:");
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(128, 192, 255, 255));
            ImGui::TextUnformatted(lastSaved.c_str());
            ImGui::PopStyleColor();
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (!shot && !ex.shotNext) HelpUi::textTip("Click: show this file in Explorer");
            }
            if (ImGui::IsItemClicked()) revealRequest = lastSaved;
            ImGui::PopTextWrapPos();
        }
    }
    ImGui::EndChild();
    ImGui::EndPopup();
}

