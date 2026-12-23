#include "ExperimentsPage.h"
#include "HelpUi.h"
#include "SectionUi.h"
#include "UiFlow.h"
#include "StatusBarFormat.h"
#include "GuiManager.h"
#include "ConfigLoader.h"
#include "ExperimentFile.h"
#include "../constants.h"
#include "../model/CircleObstacle.h"
#include "../model/Environment.h"
#include "../model/PathTypes.h"
#include "../model/Robot.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <sstream>

#ifdef _WIN32
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #define GLFW_EXPOSE_NATIVE_WIN32
    #include <windows.h>
    #include <commdlg.h>
    #include <shellapi.h>
    #include <GLFW/glfw3native.h>
#endif

namespace fs = std::filesystem;

namespace {

const char* RESULTS_ROOT = "results/experiments";
// Вигляд рядків параметрів, задається на початку render
const SectionUiOptions* pageUi = nullptr;

bool fileExists(const std::string& relPath) {
    std::error_code ec;
    return !relPath.empty() && fs::exists(fs::u8path(ConfigLoader::resolveDataPath(relPath)), ec);
}

// "less than 1 s", "42 s", "3 min 05 s"
std::string timeText(double seconds) {
    char buf[48];
    if (seconds < 1.0) return "less than 1 s";
    if (seconds < 100.0) {
        std::snprintf(buf, sizeof(buf), "%.0f s", seconds);
    } else {
        const int total = static_cast<int>(seconds + 0.5);
        std::snprintf(buf, sizeof(buf), "%d min %02d s", total / 60, total % 60);
    }
    return buf;
}

// Підпис поля ліворуч, поле праворуч
void fieldLabel(const char* text, const char* tooltip = nullptr) {
    if (tooltip) {
        HelpText help;
        help.what = tooltip;
        SectionField::help(help);
    }
    SectionField::label(text, text, *pageUi);
}

// Поле до кінця рядка мінус reserve px для кнопки за ним
void fieldWidthLeaving(float reserve) {
    ImGui::SetNextItemWidth(std::max(60.0f, ImGui::GetContentRegionAvail().x - reserve - ImGui::GetStyle().ItemSpacing.x));
}

void wrappedColored(const ImVec4& color, const std::string& text) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

// Вікно вибору файлу JSON. Шлях відносно теки програми, або повний якщо файл не в ній
std::string chooseJsonFile(GLFWwindow* window, const wchar_t* title, const char* subDir) {
#ifdef _WIN32
    wchar_t fileBuf[MAX_PATH * 4] = {};
    std::error_code ec;
    fs::path initDir = ConfigLoader::getBaseDir() / subDir;
    if (!fs::exists(initDir, ec)) initDir = ConfigLoader::getBaseDir();
    const std::wstring initDirW = initDir.wstring();

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = window ? glfwGetWin32Window(window) : NULL;
    ofn.lpstrFilter = L"JSON Files (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = static_cast<DWORD>(sizeof(fileBuf) / sizeof(wchar_t));
    ofn.lpstrInitialDir = initDirW.c_str();
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) {
        const fs::path chosen(fileBuf);
        const fs::path rel = chosen.lexically_relative(ConfigLoader::getBaseDir());
        if (!rel.empty() && rel.native().rfind(L"..", 0) != 0) return rel.generic_u8string();
        return chosen.generic_u8string();
    }
#else
    (void)window; (void)title; (void)subDir;
#endif
    return {};
}

void openFolderInExplorer(const std::string& relPath) {
#ifdef _WIN32
    std::error_code ec;
    const fs::path dir = fs::u8path(ConfigLoader::resolveDataPath(relPath));
    fs::create_directories(dir, ec);
    // Провіднику потрібен повний шлях зі зворотними скісними рисками
    fs::path full = fs::absolute(dir, ec);
    if (ec) full = dir;
    full = full.lexically_normal();
    full.make_preferred();
    const std::wstring dirW = full.wstring();
    const HINSTANCE res = ShellExecuteW(NULL, L"explore", dirW.c_str(), NULL, NULL, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(res) <= 32) {
        // Запасний шлях: сам Провідник із текою в лапках
        const std::wstring arg = L"\"" + dirW + L"\"";
        ShellExecuteW(NULL, L"open", L"explorer.exe", arg.c_str(), NULL, SW_SHOWNORMAL);
    }
#else
    (void)relPath;
#endif
}

// Провідник із виділеним файлом
void showFileInExplorer(const std::string& relPath) {
#ifdef _WIN32
    std::error_code ec;
    fs::path full = fs::absolute(fs::u8path(ConfigLoader::resolveDataPath(relPath)), ec);
    if (ec) return;
    full = full.lexically_normal();
    full.make_preferred();
    const std::wstring arg = L"/select,\"" + full.wstring() + L"\"";
    ShellExecuteW(NULL, L"open", L"explorer.exe", arg.c_str(), NULL, SW_SHOWNORMAL);
#else
    (void)relPath;
#endif
}

// Текст як посилання. true = клацнули
bool linkText(const char* text, const char* tooltip) {
    ImGui::TextColored(UiTheme::ColorAccent, "%s", text);
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) {
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, b.y), ImVec2(b.x, b.y), ImGui::ColorConvertFloat4ToU32(UiTheme::ColorAccent));
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (tooltip) HelpUi::textTip("%s", tooltip);
    }
    return hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
}

// Висота нижнього рядка сторінки
float footerHeight() { return ImGui::GetFrameHeightWithSpacing() + 8.0f; }
const float FOOTER_BUTTON_W = 190.0f;

// Сірий текст із перенесенням (ширший за панель текст дає прокрутку вбік)
void wrappedGrey(const std::string& text) {
    wrappedColored(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled), text);
}

// "maps/maze.json" -> "maze.json"
std::string fileNameOnly(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool validFileStem(const char* text) {
    if (!text || !*text) return false;
    for (const char* c = text; *c; ++c) {
        const bool ok = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_' || *c == '-';
        if (!ok) return false;
    }
    return true;
}

std::string valuesToText(const SweepAxis& axis) {
    std::string out;
    for (float v : axis.values) {
        if (!out.empty()) out += ", ";
        out += sweepValueText(axis.param, v);
    }
    return out;
}

// "20, 40 60" -> числа, нерозпізнане пропускаємо
std::vector<float> textToValues(const std::string& text) {
    std::string clean = text;
    std::replace(clean.begin(), clean.end(), ',', ' ');
    std::replace(clean.begin(), clean.end(), ';', ' ');
    std::stringstream ss(clean);
    std::vector<float> out;
    std::string token;
    while (ss >> token) {
        try {
            out.push_back(std::stof(token));
        } catch (...) {
        }
    }
    return out;
}

bool axisUses(const Experiment& exp, SweepParam p) {
    for (const SweepAxis& a : exp.axes) if (a.param == p) return true;
    return false;
}

} // namespace

// ---------- Стан експерименту: новий, відкрити, зберегти ----------

bool ExperimentsPage::dirty() const {
    return initialised && seenText != savedText;
}

std::string ExperimentsPage::title() const {
    return (fileStem.empty() ? std::string("new experiment") : fileStem) + (dirty() ? " *" : "");
}

void ExperimentsPage::markSaved() {
    savedText = ExperimentFile::toText(exp);
    seenText = savedText;
    savedExp = exp;
}

void ExperimentsPage::syncAxisText() {
    axisText.assign(exp.axes.size(), std::string());
    for (size_t i = 0; i < exp.axes.size(); ++i) axisText[i] = valuesToText(exp.axes[i]);
}

void ExperimentsPage::ensureInitialised(Scene* scene, SessionContext& session) {
    if (initialised) return;
    newExperiment(scene, session);
    initialised = true;
}

// Новий експеримент: поточна карта, робот і маршрут (або випадкові пари)
void ExperimentsPage::newExperiment(Scene* scene, SessionContext& session) {
    exp = Experiment();
    exp.name = "experiment";
    exp.mapFile = session.currentMapPath;
    exp.mapChecksum = ExperimentFile::mapChecksum(exp.mapFile);
    if (scene) {
        exp.robot = ConfigLoader::extractRobotProfile(*scene, session.currentProfileName);
    }
    const std::string routeFile = "routes/" + session.currentRouteName + ".json";
    if (!session.currentRouteName.empty() && fileExists(routeFile)) {
        exp.routes.random = false;
        exp.routes.files = { routeFile };
    } else {
        exp.routes.random = true;
        exp.routes.count = 10;
        exp.routes.seed = 42;
        exp.routes.minDistance = 200.0f;
    }
    fileStem.clear();
    markSaved();
    syncAxisText();
    forceCheck = true;
}

bool ExperimentsPage::openExperiment(const std::string& stem, SessionContext& session) {
    Experiment loaded;
    std::string err;
    if (!ExperimentFile::load("experiments/" + stem + ".json", loaded, err)) {
        session.statusLog.error("Cannot open experiment '" + stem + "': " + err);
        return false;
    }
    exp = loaded;
    fileStem = stem;
    markSaved();
    syncAxisText();
    forceCheck = true;
    session.statusLog.info("Opened experiment: " + stem);
    return true;
}

bool ExperimentsPage::saveExperiment(const std::string& stem, SessionContext& session) {
    if (exp.name.empty()) exp.name = stem;
    std::string err;
    if (!ExperimentFile::save("experiments/" + stem + ".json", exp, &err)) {
        session.statusLog.error("Failed to save experiment '" + stem + "': " + err);
        return false;
    }
    fileStem = stem;
    markSaved();
    session.statusLog.success("Saved experiment: experiments/" + stem + ".json");
    return true;
}

void ExperimentsPage::saveShortcut(SessionContext& session) {
    if (running()) return;
    if (fileStem.empty()) {
        std::snprintf(saveNameBuf, sizeof(saveNameBuf), "%s", validFileStem(exp.name.c_str()) ? exp.name.c_str() : "experiment");
        openSaveAsPopup = true;
    } else {
        saveExperiment(fileStem, session);
    }
}

void ExperimentsPage::requestAction(PendingAction action, const std::string& stem, Scene* scene, SessionContext& session) {
    pendingAction = action;
    pendingStem = stem;
    if (dirty()) {
        openUnsavedPopup = true;
    } else {
        executePending(scene, session);
    }
}

void ExperimentsPage::executePending(Scene* scene, SessionContext& session) {
    const PendingAction action = pendingAction;
    pendingAction = PendingAction::None;
    if (action == PendingAction::NewExperiment) {
        newExperiment(scene, session);
        session.statusLog.info("New experiment");
    } else if (action == PendingAction::OpenExperiment) {
        openExperiment(pendingStem, session);
    } else if (action == PendingAction::Quit) {
        quitContinue = true;
    }
}

void ExperimentsPage::askBeforeQuit() {
    if (running()) {
        openAbortPopup = true;
    } else if (dirty()) {
        pendingAction = PendingAction::Quit;
        openUnsavedPopup = true;
    }
}

bool ExperimentsPage::takeQuitContinue() {
    const bool value = quitContinue;
    quitContinue = false;
    return value;
}

std::vector<std::string> ExperimentsPage::unsavedInputs(Scene* scene, const SessionContext& session, const GuiManager& gui) const {
    std::vector<std::string> out;
    if (!scene) return out;
    if (session.mapDirty && session.currentMapPath == exp.mapFile) {
        out.push_back("map " + exp.mapFile);
    }
    if (!exp.routes.random && !session.currentRouteName.empty() && gui.routeDirty(scene, session)) {
        const std::string routeFile = "routes/" + session.currentRouteName + ".json";
        if (std::find(exp.routes.files.begin(), exp.routes.files.end(), routeFile) != exp.routes.files.end()) {
            out.push_back("route " + routeFile);
        }
    }
    return out;
}

// ---------- Перевірка і запуск ----------

// prepare повторюємо через 0.35 с після останньої зміни і при відкритті сторінки
void ExperimentsPage::updateCheck() {
    const std::string text = ExperimentFile::toText(exp);
    const double now = ImGui::GetTime();
    if (text != seenText) {
        seenText = text;
        lastChangeTime = now;
    }
    if (running()) return;
    if (forceCheck || (text != checkedText && now - lastChangeTime > 0.35)) {
        forceCheck = false;
        checkedText = text;
        checkValid = checker.prepare(exp);
        estimatedSeconds = checkValid ? checker.estimateSeconds() : 0.0;
    }
}

void ExperimentsPage::startRun(SessionContext& session) {
    runner = std::make_unique<ExperimentRunner>();
    if (!runner->start(exp, RESULTS_ROOT)) {
        session.statusLog.error("Experiment cannot start: " + (runner->errors.empty() ? std::string("unknown error") : runner->errors[0]));
        runner.reset();
        runState = RunState::Idle;
        forceCheck = true;
        return;
    }
    runState = RunState::Running;
    runStartTime = ImGui::GetTime();
    requestedTab = PageTab::Run;
    switchTab = true;
    session.statusLog.info("Experiment started: " + std::to_string(runner->totalRuns()) + " runs");
}

// За кадр рахуємо близько 14 мс і повертаємось малювати, без потоків
void ExperimentsPage::updateRun(SessionContext& session) {
    if (runState != RunState::Running || !runner) return;
    runner->advance(14.0);
    if (runner->isFinished()) {
        runState = RunState::Finished;
        runEndTime = ImGui::GetTime();
        results.select(runner->folder()); // Results одразу покаже цей запуск
        int failed = 0;
        for (const ExperimentRunRecord& r : runner->records()) if (!r.ok) ++failed;
        session.statusLog.success("Experiment finished: " + std::to_string(runner->records().size()) + " runs, failed "
                                  + std::to_string(failed) + "; results: " + runner->folder());
    }
}

// ---------- Сторінка ----------

void ExperimentsPage::render(const Rect2D& rect, GLFWwindow* window, Scene* scene, SessionContext& session, GuiManager& gui) {
    ensureInitialised(scene, session);
    const int frame = ImGui::GetFrameCount();
    if (frame != lastFrame + 1) forceCheck = true; // сторінку щойно відкрили
    lastFrame = frame;
    updateCheck();
    updateRun(session);
    pageUi = &gui.sectionUi;
    results.sectionUi = &gui.sectionUi;

    ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(rect.w, rect.h), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 10.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.11f, 0.11f, 0.12f, 1.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar |
                                   ImGuiWindowFlags_NoScrollWithMouse;
    if (ImGui::Begin("##ExperimentsPage", nullptr, flags)) {
        if (switchTab) {
            currentTab = requestedTab;
            switchTab = false;
        }
        if (running()) currentTab = PageTab::Run; // під час запуску лише вкладка Run
        renderFileRow(scene, session);
        ImGui::Separator();
        ImGui::Spacing();
        switch (currentTab) {
            case PageTab::Setup: renderSetup(window, scene, session, gui); break;
            case PageTab::Run: renderRun(session); break;
            case PageTab::Results: renderResults(session, gui); break;
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

// Верхній рядок: файл експерименту ліворуч, вкладки праворуч
void ExperimentsPage::renderFileRow(Scene* scene, SessionContext& session) {
    ImGui::BeginDisabled(running());
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Experiment");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::clamp(ImGui::GetContentRegionAvail().x - 230.0f, 120.0f, 280.0f));
    if (ImGui::BeginCombo("##ExperimentFile", title().c_str())) {
        const std::vector<std::string> files = ExperimentFile::list();
        if (files.empty()) ImGui::TextDisabled("No files in experiments/");
        for (const std::string& stem : files) {
            if (ImGui::Selectable(stem.c_str(), stem == fileStem) && stem != fileStem) {
                requestAction(PendingAction::OpenExperiment, stem, scene, session);
            }
        }
        ImGui::EndCombo();
    }
    HelpUi::itemTip("Experiment File", "The files of the folder experiments/ (*.json). Choose one to open it; * marks unsaved changes.");
    UiFlow::sameLine(UiFlow::buttonWidth("Save"));
    if (ImGui::Button("Save")) saveShortcut(session);
    HelpUi::itemTip(nullptr, nullptr, { Action::SaveExperiment });
    UiFlow::sameLine(UiFlow::buttonWidth("Save as..."));
    if (ImGui::Button("Save as...")) {
        std::snprintf(saveNameBuf, sizeof(saveNameBuf), "%s", fileStem.empty() ? "experiment" : fileStem.c_str());
        openSaveAsPopup = true;
    }
    HelpUi::itemTip("Save As", "Save the experiment under another name.");
    UiFlow::sameLine(UiFlow::buttonWidth("New"));
    if (ImGui::Button("New")) requestAction(PendingAction::NewExperiment, std::string(), scene, session);
    HelpUi::itemTip("New Experiment", "A new experiment from the current map, robot and route.");
    ImGui::EndDisabled();

    // вкладки: у тому ж рядку якщо вміщаються, інакше окремим
    static const char* const names[] = { "Setup", "Run", "Results" };
    static const char* const tips[] = {
        "What is run: the map, the routes, the start, the robot parameters and the swept parameters.",
        "Progress of the experiment that is running or was run last.",
        "Tables and charts of the finished runs; a run can be replayed in Simulation."
    };
    const float tabPad = 16.0f, tabGap = 2.0f;
    float tabsW = 0.0f;
    for (const char* name : names) tabsW += UiFlow::buttonWidth(name) + tabPad;
    tabsW += tabGap * 2.0f;
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    if (ImGui::GetItemRectMax().x + 24.0f + tabsW <= right) ImGui::SameLine(right - tabsW - ImGui::GetWindowPos().x);
    for (int i = 0; i < 3; ++i) {
        const PageTab tab = static_cast<PageTab>(i);
        const bool selected = (currentTab == tab);
        if (i > 0) ImGui::SameLine(0.0f, tabGap);
        ImGui::BeginDisabled(running() && tab != PageTab::Run);
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(selected ? ImGuiCol_TabSelected : ImGuiCol_Tab));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_TabHovered));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetStyleColorVec4(ImGuiCol_TabSelected));
        if (ImGui::Button(names[i], ImVec2(UiFlow::buttonWidth(names[i]) + tabPad, 0.0f))) currentTab = tab;
        ImGui::PopStyleColor(3);
        ImGui::EndDisabled();
        HelpUi::itemTip(names[i], tips[i]);
    }
}

std::string ExperimentsPage::checkSummary() const {
    if (seenText != checkedText) return "checking...";
    const int errors = static_cast<int>(checker.errors.size());
    const int warnings = static_cast<int>(checker.warnings.size());
    if (errors == 0 && warnings == 0) return "ready to run";
    std::string out;
    if (errors > 0) out += std::to_string(errors) + (errors == 1 ? " error" : " errors");
    if (warnings > 0) out += (out.empty() ? "" : ", ") + std::to_string(warnings) + (warnings == 1 ? " warning" : " warnings");
    return out;
}

// Setup: ліворуч розділи з полями, праворуч міні-карта і Check
// у вузькому вікні права колонка стає розділами над рештою
void ExperimentsPage::renderSetup(GLFWwindow* window, Scene* scene, SessionContext& session, GuiManager& gui) {
    const float footerH = footerHeight();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float bodyH = std::max(120.0f, avail.y - footerH);
    const bool narrow = avail.x < 820.0f;
    // Ширина правої колонки: автоматична, поки не потягнули смужку (ui.experiments_side_width)
    static float sideDragW = 0.0f; // ширина під час перетягування, 0 = не тягнуть
    const float splitW = 7.0f;
    float sideW = session.experimentsSideWidth > 0.0f ? session.experimentsSideWidth : std::clamp(avail.x * 0.36f, 300.0f, 460.0f);
    if (sideDragW > 0.0f) sideW = sideDragW;
    sideW = std::clamp(sideW, 240.0f, std::max(240.0f, avail.x - 380.0f));
    const float leftW = narrow ? 0.0f : avail.x - sideW - splitW;

    ImGui::BeginChild("##SetupFields", ImVec2(leftW, bodyH), ImGuiChildFlags_Borders);
    renderSetupFields(window, scene, session, gui, narrow);
    ImGui::EndChild();

    if (!narrow) {
        // смужка між колонками, подвійне клацання = автоматична ширина
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::InvisibleButton("##SetupSplit", ImVec2(splitW, bodyH));
        const bool splitHot = ImGui::IsItemHovered() || ImGui::IsItemActive();
        if (splitHot) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            const float midX = std::floor((a.x + b.x) * 0.5f);
            ImGui::GetWindowDrawList()->AddLine(ImVec2(midX, a.y), ImVec2(midX, b.y),
                                                ImGui::GetColorU32(ImGui::IsItemActive() ? ImGuiCol_SeparatorActive : ImGuiCol_SeparatorHovered), 2.0f);
        }
        if (ImGui::IsItemActive()) {
            sideDragW = std::clamp(sideW - ImGui::GetIO().MouseDelta.x, 240.0f, std::max(240.0f, avail.x - 380.0f));
        } else if (ImGui::IsItemHovered()) {
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) session.experimentsSideWidth = 0.0f;
            else HelpUi::textTip("Drag: width of the right column.\nDouble-click: automatic width.");
        }
        if (ImGui::IsItemDeactivated() && sideDragW > 0.0f) {
            session.experimentsSideWidth = sideDragW; // зберігаємо, коли кнопку відпущено
            sideDragW = 0.0f;
        }
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::BeginChild("##SetupSide", ImVec2(0.0f, bodyH), ImGuiChildFlags_Borders);
        renderMiniMap(scene, session, std::max(160.0f, bodyH * 0.5f));
        ImGui::SeparatorText("Check");
        renderCheckMessages();
        ImGui::EndChild();
    }

    // Нижній рядок: кількість заїздів і кнопка запуску
    const bool checkPending = (seenText != checkedText);
    const bool shortRow = avail.x < 720.0f;
    const float buttonW = shortRow ? 110.0f : FOOTER_BUTTON_W;
    ImGui::AlignTextToFramePadding();
    if (checkPending) {
        ImGui::TextDisabled("Checking...");
    } else if (checkValid) {
        if (shortRow) {
            ImGui::Text("%d runs", checker.totalRuns());
            ImGui::SameLine();
            ImGui::TextDisabled("about %s", timeText(estimatedSeconds).c_str());
        } else {
            ImGui::Text("%d groups x %d routes x %d repeats = %d runs", static_cast<int>(checker.groups().size()),
                        static_cast<int>(checker.cases().size()), experimentRepeats(exp), checker.totalRuns());
            ImGui::SameLine();
            ImGui::TextDisabled("  estimated time: about %s", timeText(estimatedSeconds).c_str());
        }
        HelpUi::itemTip("Estimated Time", "A rough estimate from a short trial on this computer and the route lengths. "
                                          "The Run tab shows the real remaining time.");
    } else {
        ImGui::TextColored(UiTheme::ColorCritical, "%s", shortRow ? "Fix the errors (see Check)"
                                                                  : "Fix the errors (see Check) to run the experiment");
    }
    ImGui::SameLine(std::max(0.0f, ImGui::GetWindowContentRegionMax().x - buttonW));
    ImGui::BeginDisabled(!checkValid || checkPending);
    if (ImGui::Button(shortRow ? "Run###RunExperiment" : "Run experiment###RunExperiment", ImVec2(buttonW, 0.0f))) {
        if (!unsavedInputs(scene, session, gui).empty()) {
            openUnsavedFilesPopup = true;
        } else {
            startRun(session);
        }
    }
    ImGui::EndDisabled();
    HelpUi::itemTip("Run Experiment", "Starts all runs of the experiment and opens the tab Run.");
}

void ExperimentsPage::renderSetupFields(GLFWwindow* window, Scene* scene, SessionContext& session, GuiManager& gui, bool narrow) {
    const bool drive = (exp.kind == ExperimentKind::Drive);
    const std::vector<std::string> unsaved = unsavedInputs(scene, session, gui);
    char buf[160];

    // Зведення розділів (текст у згорнутому заголовку)
    auto one = [](const std::string& text) { return std::vector<SectionSummaryItem>{ SectionSummaryItem{ "summary", text, true } }; };
    if (drive) std::snprintf(buf, sizeof(buf), "Drive, limit %.0f s", exp.timeLimit);
    else std::snprintf(buf, sizeof(buf), "Search only, %d repeats", exp.searchRepeats);
    const std::string generalSummary = buf;
    if (exp.routes.random) std::snprintf(buf, sizeof(buf), "%d random pairs, seed %u", exp.routes.count, exp.routes.seed);
    else std::snprintf(buf, sizeof(buf), "%d file%s", static_cast<int>(exp.routes.files.size()), exp.routes.files.size() == 1 ? "" : "s");
    const std::string routesSummary = buf;
    if (exp.routes.random) std::snprintf(buf, sizeof(buf), "own points of the pairs");
    else if (exp.start.useSpawn) std::snprintf(buf, sizeof(buf), "spawn point");
    else std::snprintf(buf, sizeof(buf), "%.0f, %.0f, %.0f deg", exp.start.position.x, exp.start.position.y, exp.start.headingDeg);
    const std::string startSummary = buf;
    if (drive) std::snprintf(buf, sizeof(buf), "+-%.1f px, +-%.1f deg, %d repeats", exp.jitter.positionPx, exp.jitter.headingDeg, exp.jitter.repeats);
    else std::snprintf(buf, sizeof(buf), "not used");
    const std::string shiftSummary = buf;
    const std::string robotSummary = sweepValueText(SweepParam::Algorithm, profileSweepValue(exp.robot, SweepParam::Algorithm))
                                     + ", cell " + sweepValueText(SweepParam::CellSize, profileSweepValue(exp.robot, SweepParam::CellSize))
                                     + ", margin " + sweepValueText(SweepParam::SafetyMargin, profileSweepValue(exp.robot, SweepParam::SafetyMargin));
    std::string sweepSummary;
    for (const SweepAxis& axis : exp.axes) sweepSummary += (sweepSummary.empty() ? "" : " x ") + std::string(sweepParamInfo(axis.param).key);
    if (sweepSummary.empty()) sweepSummary = "none";
    else if (checkValid && seenText == checkedText) sweepSummary += ", " + std::to_string(checker.groups().size()) + " groups";

    if (narrow) {
        SectionGroup side("exp.side", session.sectionGroups, *pageUi, 0);
        side.add("check", "Check", one(checkSummary()), [&]() { renderCheckMessages(); });
        side.add("preview", "Preview", one("mini map"), [&]() { renderMiniMap(scene, session, 220.0f); }, false);
        side.render();
    }

    SectionGroup sections("exp.setup", session.sectionGroups, *pageUi, 0);

    sections.add("general", "General", one(generalSummary), [&]() {
        fieldLabel("Name", "Name of the experiment: the results folder is called <name>_<date_time>");
        char nameBuf[96];
        std::snprintf(nameBuf, sizeof(nameBuf), "%s", exp.name.c_str());
        SectionField::value("%s", nameBuf);
        if (ImGui::InputText("##ExpName", nameBuf, sizeof(nameBuf))) exp.name = nameBuf;

        fieldLabel("Type");
        SectionField::value("%s", drive ? "Drive" : "Search");
        if (ImGui::RadioButton("Drive", drive)) exp.kind = ExperimentKind::Drive;
        if (ImGui::IsItemHovered()) HelpUi::textTip("The robot drives every route: time, distance, contacts, cross-track error");
        ImGui::SameLine();
        if (ImGui::RadioButton("Search only", !drive)) exp.kind = ExperimentKind::Search;
        if (ImGui::IsItemHovered()) HelpUi::textTip("Only the path search is run: expanded cells, path length, turns, search time");

        if (drive) {
            fieldLabel("Time limit", "A run that takes longer is stopped and counted as failed (timeout)");
            SectionField::value("%.0f s", static_cast<double>(exp.timeLimit));
            ImGui::DragFloat("##TimeLimit", &exp.timeLimit, 1.0f, 1.0f, 3600.0f, "%.0f s", ImGuiSliderFlags_AlwaysClamp);
        } else {
            fieldLabel("Search repeats", "Every search is repeated this many times; the median time is taken");
            SectionField::value("%d", static_cast<int>(exp.searchRepeats));
            ImGui::SliderInt("##SearchRepeats", &exp.searchRepeats, 1, 50, "%d", ImGuiSliderFlags_AlwaysClamp);
        }
    });

    sections.add("map", "Map", one(fileNameOnly(exp.mapFile)), [&]() {
        fieldLabel("Map file");
        fieldWidthLeaving(UiFlow::buttonWidth("Use current map"));
        SectionField::value("%s", exp.mapFile.c_str());
        if (ImGui::BeginCombo("##ExpMap", exp.mapFile.c_str())) {
            for (const std::string& m : ConfigLoader::listAvailableMaps()) {
                if (ImGui::Selectable(m.c_str(), m == exp.mapFile)) {
                    exp.mapFile = m;
                    exp.mapChecksum = ExperimentFile::mapChecksum(m);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(exp.mapFile == session.currentMapPath);
        if (ImGui::Button("Use current map")) {
            exp.mapFile = session.currentMapPath;
            exp.mapChecksum = ExperimentFile::mapChecksum(exp.mapFile);
        }
        ImGui::EndDisabled();
        if (!fileExists(exp.mapFile)) {
            wrappedColored(UiTheme::ColorCritical, "File not found: " + exp.mapFile);
            UiFlow::sameLine(UiFlow::buttonWidth("Locate..."));
            if (ImGui::SmallButton("Locate...##Map")) {
                const std::string chosen = chooseJsonFile(window, L"Locate Map File", "maps");
                if (!chosen.empty()) {
                    exp.mapFile = chosen;
                    exp.mapChecksum = ExperimentFile::mapChecksum(chosen);
                }
            }
        } else if (!checker.warnings.empty() && seenText == checkedText) {
            // змінена карта: тут кнопка "прийняти", попередження дає перевірка
            for (const std::string& w : checker.warnings) {
                if (w.find("has changed since") == std::string::npos) continue;
                wrappedColored(UiTheme::ColorImportant, "The map file has changed since the experiment was saved.");
                if (ImGui::SmallButton("Accept current map")) exp.mapChecksum = ExperimentFile::mapChecksum(exp.mapFile);
                break;
            }
        }
        for (const std::string& u : unsaved) {
            if (u.rfind("map ", 0) == 0) {
                wrappedColored(UiTheme::ColorImportant, "The map has unsaved changes: the experiment reads the file on disk.");
            }
        }
    });

    sections.add("routes", "Routes", one(routesSummary), [&]() {
        fieldLabel("Source");
        SectionField::value("%s", exp.routes.random ? "random pairs" : "route files");
        if (ImGui::RadioButton("Route files", !exp.routes.random)) exp.routes.random = false;
        ImGui::SameLine();
        if (ImGui::RadioButton("Random pairs", exp.routes.random)) exp.routes.random = true;
        if (ImGui::IsItemHovered()) HelpUi::textTip("Pairs start -> goal in free cells of the map, the same for the same seed");

        if (!exp.routes.random) {
            int removeIndex = -1;
            for (size_t i = 0; i < exp.routes.files.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                const std::string& file = exp.routes.files[i];
                const bool missing = !fileExists(file);
                ImGui::Bullet();
                ImGui::SameLine();
                if (missing) ImGui::TextColored(UiTheme::ColorCritical, "%s  (file not found)", file.c_str());
                else ImGui::TextUnformatted(file.c_str());
                if (missing) {
                    UiFlow::sameLine(UiFlow::buttonWidth("Locate..."));
                    if (ImGui::SmallButton("Locate...##RouteFile")) {
                        const std::string chosen = chooseJsonFile(window, L"Locate Route File", "routes");
                        if (!chosen.empty()) exp.routes.files[i] = chosen;
                    }
                }
                UiFlow::sameLine(UiFlow::buttonWidth("Remove"));
                if (ImGui::SmallButton("Remove##RouteFile")) removeIndex = static_cast<int>(i);
                ImGui::PopID();
            }
            if (removeIndex >= 0) exp.routes.files.erase(exp.routes.files.begin() + removeIndex);
            if (exp.routes.files.empty()) wrappedGrey("No routes yet: add at least one.");

            fieldLabel("Add route");
            fieldWidthLeaving(UiFlow::buttonWidth("Browse..."));
            if (ImGui::BeginCombo("##AddRoute", "choose a route file...")) {
                int shown = 0;
                for (const ConfigLoader::RouteFileInfo& info : ConfigLoader::listRoutes()) {
                    const std::string file = "routes/" + info.stem + ".json";
                    if (std::find(exp.routes.files.begin(), exp.routes.files.end(), file) != exp.routes.files.end()) continue;
                    const std::string row = info.stem + (info.mapFile.empty() ? std::string() : "   (map: " + info.mapFile + ")");
                    if (ImGui::Selectable(row.c_str())) exp.routes.files.push_back(file);
                    ++shown;
                }
                if (shown == 0) ImGui::TextDisabled("No more files in routes/");
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::Button("Browse...")) {
                const std::string chosen = chooseJsonFile(window, L"Add Route File", "routes");
                if (!chosen.empty() && std::find(exp.routes.files.begin(), exp.routes.files.end(), chosen) == exp.routes.files.end()) {
                    exp.routes.files.push_back(chosen);
                }
            }
            for (const std::string& u : unsaved) {
                if (u.rfind("route ", 0) == 0) {
                    wrappedColored(UiTheme::ColorImportant, "The current route has unsaved changes: the experiment reads the file on disk.");
                }
            }
        } else {
            fieldLabel("Pairs");
            SectionField::value("%d", static_cast<int>(exp.routes.count));
            ImGui::InputInt("##PairCount", &exp.routes.count);
            exp.routes.count = std::clamp(exp.routes.count, 1, 500);
            fieldLabel("Seed", "The same seed gives the same pairs");
            int seed = static_cast<int>(exp.routes.seed);
            SectionField::value("%d", static_cast<int>(seed));
            if (ImGui::InputInt("##PairSeed", &seed)) exp.routes.seed = static_cast<unsigned int>(std::max(0, seed));
            fieldLabel("Min distance", "Pairs closer than this (straight line) are skipped");
            SectionField::value("%.0f px", static_cast<double>(exp.routes.minDistance));
            ImGui::DragFloat("##PairMinDist", &exp.routes.minDistance, 5.0f, 0.0f, 5000.0f, "%.0f px", ImGuiSliderFlags_AlwaysClamp);
        }
    });

    sections.add("start", "Start", one(startSummary), [&]() {
        if (exp.routes.random) {
            wrappedGrey("Random pairs start at their own points, heading 0 deg.");
        } else {
            fieldLabel("Start from");
            SectionField::value("%s", exp.start.useSpawn ? "spawn point" : "fixed position");
            if (ImGui::RadioButton("Spawn point", exp.start.useSpawn)) exp.start.useSpawn = true;
            UiFlow::sameLine(UiFlow::checkWidth("Fixed position"));
            if (ImGui::RadioButton("Fixed position", !exp.start.useSpawn)) exp.start.useSpawn = false;
            if (!exp.start.useSpawn) {
                fieldLabel("Position");
                SectionField::value("%.0f, %.0f", static_cast<double>((&exp.start.position.x)[0]), static_cast<double>((&exp.start.position.x)[1]));
                ImGui::DragFloat2("##StartPos", &exp.start.position.x, 1.0f, -10000.0f, 10000.0f, "%.0f");
                fieldLabel("Heading");
                SectionField::value("%.0f deg", static_cast<double>(exp.start.headingDeg));
                ImGui::DragFloat("##StartHeading", &exp.start.headingDeg, 1.0f, -180.0f, 180.0f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
            }
            // положення робота пишемо координатами, на спавні кнопка не потрібна
            const bool sameMap = scene && session.currentMapPath == exp.mapFile;
            const bool onSpawn = scene && scene->robotOnSpawn();
            ImGui::BeginDisabled(!sameMap || onSpawn || !scene->getRobot());
            if (ImGui::Button("Take current robot position")) {
                exp.start.useSpawn = false;
                exp.start.position = scene->getRobot()->entityPos;
                exp.start.headingDeg = glm::degrees(scene->getRobot()->getAngle());
            }
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                HelpUi::textTip("%s", !sameMap ? "The map opened in the program is not the map of the experiment"
                                        : onSpawn ? "The robot stands on the spawn point: choose Spawn point instead"
                                                  : "Writes the position and heading of the robot as the fixed start");
            }
        }
    });

    sections.add("shift", "Start shift and repeats", one(shiftSummary), [&]() {
        if (drive) {
            fieldLabel("Position +/-", "Every repeat starts from a point shifted by a random amount up to this value");
            SectionField::value("%.1f px", static_cast<double>(exp.jitter.positionPx));
            ImGui::DragFloat("##JitterPos", &exp.jitter.positionPx, 0.5f, 0.0f, 200.0f, "%.1f px", ImGuiSliderFlags_AlwaysClamp);
            fieldLabel("Heading +/-");
            SectionField::value("%.1f deg", static_cast<double>(exp.jitter.headingDeg));
            ImGui::DragFloat("##JitterHeading", &exp.jitter.headingDeg, 0.5f, 0.0f, 180.0f, "%.1f deg", ImGuiSliderFlags_AlwaysClamp);
            fieldLabel("Repeats", "How many times every route is driven in every group");
            SectionField::value("%d", static_cast<int>(exp.jitter.repeats));
            ImGui::SliderInt("##JitterRepeats", &exp.jitter.repeats, 1, 50, "%d", ImGuiSliderFlags_AlwaysClamp);
            fieldLabel("Seed");
            int seed = static_cast<int>(exp.jitter.seed);
            SectionField::value("%d", static_cast<int>(seed));
            if (ImGui::InputInt("##JitterSeed", &seed)) exp.jitter.seed = static_cast<unsigned int>(std::max(0, seed));
            wrappedColored(UiTheme::ColorLight, "Every group starts from the same shifted poses, so the groups are compared on the same runs.");
        } else {
            wrappedGrey("Search only: one search per route; shift and repeats are not used.");
        }
    });

    sections.add("robot", "Robot parameters (base values)", one(robotSummary), [&]() {
        renderRobotFields(scene, session);
    });

    sections.add("sweep", "Swept parameters", one(sweepSummary), [&]() {
        renderSweepFields();
    });

    sections.render();
}

void ExperimentsPage::renderRobotFields(Scene* scene, SessionContext& session) {
    ImGui::BeginDisabled(!scene);
    if (ImGui::Button("Take from current robot")) {
        exp.robot = ConfigLoader::extractRobotProfile(*scene, session.currentProfileName);
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        HelpUi::textTip("Copies the parameters of the robot in the program (profile '%s').\n"
                          "They are stored in the experiment file; the profile itself is not changed.",
                          session.currentProfileName.c_str());
    }

    for (int i = 0; i < SWEEP_PARAM_COUNT; ++i) {
        const SweepParam p = static_cast<SweepParam>(i);
        const SweepParamInfo& info = sweepParamInfo(p);
        ImGui::PushID(i);
        fieldLabel(info.label);
        if (axisUses(exp, p)) fieldWidthLeaving(UiFlow::textWidth("(swept)"));
        float v = profileSweepValue(exp.robot, p);
        if (p == SweepParam::Algorithm) {
            int index = static_cast<int>(std::lround(v));
            if (ImGui::BeginCombo("##Value", pathAlgorithmName(pathAlgorithmFromIndex(index)))) {
                for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) {
                    if (ImGui::Selectable(pathAlgorithmName(pathAlgorithmFromIndex(a)), a == index)) {
                        setProfileSweepValue(exp.robot, p, static_cast<float>(a));
                    }
                }
                ImGui::EndCombo();
            }
        } else if (p == SweepParam::MapSource) {
            int index = static_cast<int>(std::lround(v));
            const char* names[] = { "Global Static", "Live Lidar" };
            if (ImGui::Combo("##Value", &index, names, 2)) setProfileSweepValue(exp.robot, p, static_cast<float>(index));
        } else {
            const std::string fmt = std::string("%.1f ") + info.unit;
            if (ImGui::SliderFloat("##Value", &v, info.minValue, info.maxValue, fmt.c_str(), ImGuiSliderFlags_AlwaysClamp)) {
                setProfileSweepValue(exp.robot, p, v);
            }
        }
        if (axisUses(exp, p)) {
            ImGui::SameLine();
            ImGui::TextDisabled("(swept)");
            if (ImGui::IsItemHovered()) {
                HelpUi::textTip("This parameter is swept. The base value is used only in the mode\n'One at a time' (while another parameter changes).");
            }
        }
        ImGui::PopID();
    }

    fieldLabel("Radius");
    SectionField::value("%.1f px", static_cast<double>(exp.robot.radius));
    ImGui::SliderFloat("##RobotRadius", &exp.robot.radius, ROBOT_RADIUS_MIN, 100.0f, "%.1f px", ImGuiSliderFlags_AlwaysClamp);
    fieldLabel("Reverse factor", "Share of the max speed when driving backwards");
    SectionField::value("%.2f x", static_cast<double>(exp.robot.motion.reverseSpeedFactor));
    ImGui::SliderFloat("##RevFactor", &exp.robot.motion.reverseSpeedFactor, 0.1f, 1.0f, "%.2f x", ImGuiSliderFlags_AlwaysClamp);
    fieldLabel("Arrival tolerance");
    SectionField::value("%.1f px", static_cast<double>(exp.robot.autopilot.arrivalTolerance));
    ImGui::SliderFloat("##ArrivalTol", &exp.robot.autopilot.arrivalTolerance, AUTOPILOT_TOLERANCE_MIN, AUTOPILOT_TOLERANCE_MAX,
                       "%.1f px", ImGuiSliderFlags_AlwaysClamp);
    fieldLabel("Kink speed", "Speed on a moderate bend of the path (20..60 deg)");
    SectionField::value("%.0f px/s", static_cast<double>(exp.robot.autopilot.kinkSpeed));
    ImGui::SliderFloat("##KinkSpeed", &exp.robot.autopilot.kinkSpeed, AUTOPILOT_KINK_SPEED_MIN, AUTOPILOT_KINK_SPEED_MAX,
                       "%.0f px/s", ImGuiSliderFlags_AlwaysClamp);
    fieldLabel("Corner speed", "Speed of the approach to a sharp corner (more than 60 deg)");
    SectionField::value("%.0f px/s", static_cast<double>(exp.robot.autopilot.cornerSpeed));
    ImGui::SliderFloat("##CornerSpeed", &exp.robot.autopilot.cornerSpeed, AUTOPILOT_CORNER_SPEED_MIN, AUTOPILOT_CORNER_SPEED_MAX,
                       "%.0f px/s", ImGuiSliderFlags_AlwaysClamp);
    fieldLabel("Anti-oscillation");
    SectionField::value("%s", exp.robot.autopilot.antiOscillation ? "on" : "off");
    ImGui::Checkbox("##AntiOsc", &exp.robot.autopilot.antiOscillation);
    fieldLabel("Lidar range");
    SectionField::value("%.0f px", static_cast<double>(exp.robot.lidarMaxDistance));
    ImGui::SliderFloat("##LidarRange", &exp.robot.lidarMaxDistance, LIDAR_DIST_MIN, 2000.0f, "%.0f px", ImGuiSliderFlags_AlwaysClamp);
    fieldLabel("Lidar FOV");
    float fovDeg = glm::degrees(exp.robot.lidarFov);
    SectionField::value("%.0f deg", static_cast<double>(fovDeg));
    if (ImGui::SliderFloat("##LidarFov", &fovDeg, 0.0f, 360.0f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp)) {
        exp.robot.lidarFov = glm::radians(fovDeg);
    }
    fieldLabel("Lidar rays");
    SectionField::value("%d", static_cast<int>(exp.robot.lidarRayCount));
    ImGui::SliderInt("##LidarRays", &exp.robot.lidarRayCount, LIDAR_RAY_MIN, LIDAR_RAY_MAX, "%d", ImGuiSliderFlags_AlwaysClamp);
}

void ExperimentsPage::renderSweepFields() {
    if (axisText.size() != exp.axes.size()) syncAxisText();

    fieldLabel("Mode");
    SectionField::value("%s", exp.sweepMode == SweepMode::AllCombinations ? "all combinations" : "one at a time");
    if (ImGui::RadioButton("All combinations", exp.sweepMode == SweepMode::AllCombinations)) exp.sweepMode = SweepMode::AllCombinations;
    if (ImGui::IsItemHovered()) HelpUi::textTip("Every value of every parameter with every value of the others (3 x 4 = 12 groups)");
    UiFlow::sameLine(UiFlow::checkWidth("One at a time"));
    if (ImGui::RadioButton("One at a time", exp.sweepMode == SweepMode::OneAtATime)) exp.sweepMode = SweepMode::OneAtATime;
    if (ImGui::IsItemHovered()) HelpUi::textTip("One group with the base values, then every parameter changes alone (1 + 2 + 3 groups)");

    if (exp.axes.empty()) wrappedGrey("No swept parameters: one group with the base values.");

    int removeIndex = -1;
    for (size_t i = 0; i < exp.axes.size(); ++i) {
        SweepAxis& axis = exp.axes[i];
        const SweepParamInfo& info = sweepParamInfo(axis.param);
        const bool named = sweepParamIsNamed(axis.param);
        ImGui::PushID(static_cast<int>(i));
        ImGui::Spacing();

        ImGui::SetNextItemWidth(std::min(170.0f, ImGui::GetContentRegionAvail().x));
        if (ImGui::BeginCombo("##Param", info.label)) {
            for (int k = 0; k < SWEEP_PARAM_COUNT; ++k) {
                const SweepParam p = static_cast<SweepParam>(k);
                if (p != axis.param && axisUses(exp, p)) continue; // параметр уже перебирається
                if (ImGui::Selectable(sweepParamInfo(p).label, p == axis.param) && p != axis.param) {
                    axis.param = p;
                    axis.isRange = false;
                    axis.values = { profileSweepValue(exp.robot, p) };
                    axisText[i] = valuesToText(axis);
                }
            }
            ImGui::EndCombo();
        }
        if (!named) {
            UiFlow::sameLine(UiFlow::checkWidth("List"));
            if (ImGui::RadioButton("List", !axis.isRange)) {
                axis.isRange = false;
                if (axis.values.empty()) axis.values = { profileSweepValue(exp.robot, axis.param) };
                axisText[i] = valuesToText(axis);
            }
            UiFlow::sameLine(UiFlow::checkWidth("Range"));
            if (ImGui::RadioButton("Range", axis.isRange)) {
                if (!axis.isRange) {
                    axis.isRange = true;
                    axis.from = axis.values.empty() ? info.minValue : *std::min_element(axis.values.begin(), axis.values.end());
                    axis.to = axis.values.empty() ? info.maxValue : *std::max_element(axis.values.begin(), axis.values.end());
                    if (axis.step <= 0.0f) axis.step = std::max(1.0f, (axis.to - axis.from) / 4.0f);
                }
            }
        }
        UiFlow::sameLine(UiFlow::buttonWidth("Remove"));
        if (ImGui::SmallButton("Remove##SweepParam")) removeIndex = static_cast<int>(i);

        ImGui::Indent(18.0f);
        if (named) {
            const int options = (axis.param == SweepParam::Algorithm) ? PATH_ALGORITHM_COUNT : 2;
            for (int k = 0; k < options; ++k) {
                const float value = static_cast<float>(k);
                auto it = std::find_if(axis.values.begin(), axis.values.end(),
                                       [k](float v) { return static_cast<int>(std::lround(v)) == k; });
                bool on = (it != axis.values.end());
                if (ImGui::Checkbox(sweepValueText(axis.param, value).c_str(), &on)) {
                    if (on) axis.values.push_back(value);
                    else axis.values.erase(it);
                    std::sort(axis.values.begin(), axis.values.end());
                }
                if (k + 1 < options) UiFlow::sameLine(UiFlow::checkWidth(sweepValueText(axis.param, static_cast<float>(k + 1)).c_str()));
            }
        } else if (!axis.isRange) {
            char buf[256];
            std::snprintf(buf, sizeof(buf), "%s", axisText[i].c_str());
            char unitText[64];
            std::snprintf(unitText, sizeof(unitText), "%s (%.0f...%.0f)", info.unit, info.minValue, info.maxValue);
            ImGui::SetNextItemWidth(std::clamp(ImGui::GetContentRegionAvail().x - UiFlow::textWidth(unitText) - ImGui::GetStyle().ItemSpacing.x,
                                               120.0f, 360.0f));
            if (ImGui::InputTextWithHint("##Values", "values separated by commas, e.g. 20, 40, 60", buf, sizeof(buf))) {
                axisText[i] = buf;
                axis.values = textToValues(axisText[i]);
            }
            UiFlow::sameLine(UiFlow::textWidth(unitText));
            ImGui::TextDisabled("%s", unitText);
        } else {
            ImGui::SetNextItemWidth(90.0f);
            ImGui::DragFloat("from", &axis.from, 1.0f, info.minValue, info.maxValue, "%.1f");
            UiFlow::sameLine(90.0f + UiFlow::textWidth("  to"));
            ImGui::SetNextItemWidth(90.0f);
            ImGui::DragFloat("to", &axis.to, 1.0f, info.minValue, info.maxValue, "%.1f");
            UiFlow::sameLine(90.0f + UiFlow::textWidth("  step"));
            ImGui::SetNextItemWidth(90.0f);
            ImGui::DragFloat("step", &axis.step, 0.5f, 0.0f, info.maxValue, "%.1f");
            UiFlow::sameLine(UiFlow::textWidth(info.unit));
            ImGui::TextDisabled("%s", info.unit);
        }
        if (!named) {
            const std::vector<float> values = axis.expanded();
            std::string list;
            for (size_t k = 0; k < values.size() && k < 10; ++k) {
                if (k > 0) list += ", ";
                list += sweepValueText(axis.param, values[k]);
            }
            if (values.size() > 10) list += ", ...";
            wrappedGrey(std::to_string(values.size()) + (values.size() == 1 ? " value: " : " values: ") + list);
        }
        ImGui::Unindent(18.0f);
        ImGui::PopID();
    }
    if (removeIndex >= 0) {
        exp.axes.erase(exp.axes.begin() + removeIndex);
        syncAxisText();
    }

    ImGui::Spacing();
    ImGui::BeginDisabled(static_cast<int>(exp.axes.size()) >= SWEEP_PARAM_COUNT);
    if (ImGui::Button("Add parameter")) ImGui::OpenPopup("##AddSweepParam");
    ImGui::EndDisabled();
    if (ImGui::BeginPopup("##AddSweepParam")) {
        for (int k = 0; k < SWEEP_PARAM_COUNT; ++k) {
            const SweepParam p = static_cast<SweepParam>(k);
            if (axisUses(exp, p)) continue;
            if (ImGui::Selectable(sweepParamInfo(p).label)) {
                SweepAxis axis;
                axis.param = p;
                axis.values = { profileSweepValue(exp.robot, p) };
                exp.axes.push_back(axis);
                syncAxisText();
            }
        }
        ImGui::EndPopup();
    }
}

// Міні-карта: арена, перешкоди, маршрути або пари, спавн і задане положення
void ExperimentsPage::renderMiniMap(Scene* scene, const SessionContext& session, float height) {
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::Dummy(ImVec2(width, height));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, ImVec2(p0.x + width, p0.y + height), IM_COL32(24, 24, 27, 255));

    Scene* mapScene = checker.mapScene();
    Environment* env = mapScene ? mapScene->getEnvironmentPointer() : nullptr;
    if (!env || env->width <= 0.0f || env->height <= 0.0f) {
        dl->AddText(ImVec2(p0.x + 12.0f, p0.y + 12.0f), IM_COL32(150, 150, 150, 255), "The map is not loaded");
        return;
    }
    const float pad = 10.0f;
    const float scale = std::min((width - 2.0f * pad) / env->width, (height - 2.0f * pad) / env->height);
    const float ox = p0.x + (width - env->width * scale) * 0.5f;
    const float oy = p0.y + (height - env->height * scale) * 0.5f;
    auto toScreen = [&](const glm::vec2& w) {
        return ImVec2(ox + (w.x - env->entityPos.x) * scale, oy + (w.y - env->entityPos.y) * scale);
    };

    const glm::vec2 arenaMax = env->entityPos + glm::vec2(env->width, env->height);
    dl->AddRectFilled(toScreen(env->entityPos), toScreen(arenaMax), IM_COL32(40, 40, 40, 255));
    dl->PushClipRect(toScreen(env->entityPos), toScreen(arenaMax), true);
    const ImU32 obstacleColor = IM_COL32(120, 120, 128, 255);
    for (const auto& obstacle : env->getObstacles()) {
        if (const auto* circle = dynamic_cast<const CircleObstacle*>(obstacle.get())) {
            dl->AddCircleFilled(toScreen(circle->entityPos), circle->getRadius() * scale, obstacleColor, 32);
        } else {
            glm::vec2 bMin, bMax;
            if (obstacle->getBounds(bMin, bMax)) dl->AddRectFilled(toScreen(bMin), toScreen(bMax), obstacleColor);
        }
    }
    dl->PopClipRect();
    dl->AddRect(toScreen(env->entityPos), toScreen(arenaMax), IM_COL32(200, 200, 200, 255));

    // маршрути
    static const ImU32 routeColors[] = {
        IM_COL32(128, 192, 255, 255), IM_COL32(255, 200, 90, 255), IM_COL32(200, 130, 255, 255),
        IM_COL32(110, 230, 190, 255), IM_COL32(255, 130, 130, 255), IM_COL32(230, 230, 120, 255)
    };
    const Robot* mapRobot = mapScene->getRobot();
    const glm::vec2 spawnPos = mapRobot ? mapRobot->startPos : env->entityPos;
    const glm::vec2 baseStart = exp.start.useSpawn ? spawnPos : exp.start.position;
    const auto& cases = checker.cases();
    for (size_t i = 0; i < cases.size(); ++i) {
        const ExperimentCase& c = cases[i];
        const ImU32 color = routeColors[i % (sizeof(routeColors) / sizeof(routeColors[0]))];
        glm::vec2 prev = c.hasOwnStart ? c.ownStart : baseStart;
        if (c.hasOwnStart) dl->AddCircle(toScreen(prev), 4.0f, color, 12, 1.5f);
        for (const glm::vec2& goal : c.goals) {
            dl->AddLine(toScreen(prev), toScreen(goal), color, 1.5f);
            dl->AddCircleFilled(toScreen(goal), 3.5f, color, 12);
            prev = goal;
        }
    }
    // зсунуті старти повторів
    if (!exp.routes.random && exp.kind == ExperimentKind::Drive && !checker.starts().empty()) {
        for (const ExperimentStartPose& pose : checker.starts()[0]) {
            dl->AddCircleFilled(toScreen(pose.position), 2.0f, IM_COL32(255, 255, 255, 170), 8);
        }
    }

    // дві стартові точки: обрана яскрава, інша тьмяна
    const bool spawnChosen = !exp.routes.random && exp.start.useSpawn;
    const bool positionChosen = !exp.routes.random && !exp.start.useSpawn;
    const ImU32 spawnColor = IM_COL32(82, 255, 95, spawnChosen ? 255 : 110);
    if (spawnChosen) dl->AddCircleFilled(toScreen(spawnPos), 6.0f, spawnColor, 16);
    else dl->AddCircle(toScreen(spawnPos), 6.0f, spawnColor, 16, 1.5f);

    bool hasOther = positionChosen;
    glm::vec2 otherPos = exp.start.position;
    if (!positionChosen && scene && scene->getRobot() && session.currentMapPath == exp.mapFile && !scene->robotOnSpawn()) {
        otherPos = scene->getRobot()->entityPos; // поточне положення робота
        hasOther = true;
    }
    if (hasOther) {
        const ImU32 otherColor = IM_COL32(255, 160, 60, positionChosen ? 255 : 110);
        if (positionChosen) dl->AddCircleFilled(toScreen(otherPos), 6.0f, otherColor, 16);
        else dl->AddCircle(toScreen(otherPos), 6.0f, otherColor, 16, 1.5f);
    }

    wrappedColored(UiTheme::ColorLight, "Green: spawn point. Orange: fixed start / robot position. The bright one is used. Lines: routes.");
}

void ExperimentsPage::renderCheckMessages() {
    if (seenText != checkedText) {
        ImGui::TextDisabled("Checking...");
        return;
    }
    for (const std::string& e : checker.errors) wrappedColored(UiTheme::ColorCritical, "Error: " + e);
    for (const std::string& w : checker.warnings) wrappedColored(UiTheme::ColorImportant, "Warning: " + w);
    if (checkValid && checker.warnings.empty()) ImGui::TextColored(UiTheme::ColorCorrect, "Ready to run.");
    else if (checkValid) ImGui::TextColored(UiTheme::ColorCorrect, "Can be run (see the warnings).");
}

// Вкладка Run
void ExperimentsPage::renderRun(SessionContext& session) {
    ImGui::BeginChild("##RunBody", ImVec2(0.0f, -footerHeight()));
    renderRunBody(session);
    ImGui::EndChild();

    const bool haveFolder = runner && !runner->folder().empty();
    const bool shortRow = ImGui::GetContentRegionAvail().x < 720.0f;
    const float showW = shortRow ? 120.0f : FOOTER_BUTTON_W;
    // Видалити щойно зроблений запуск, з тим самим підтвердженням що в Results
    const float deleteW = shortRow ? 90.0f : 150.0f;
    const float buttonsX = std::max(0.0f, ImGui::GetWindowContentRegionMax().x - showW - deleteW - ImGui::GetStyle().ItemSpacing.x);
    // текст ліворуч обрізаємо перед кнопками
    const ImVec2 rowPos = ImGui::GetCursorScreenPos();
    ImGui::PushClipRect(rowPos, ImVec2(ImGui::GetWindowPos().x + buttonsX - 8.0f, rowPos.y + ImGui::GetFrameHeight()), true);
    ImGui::AlignTextToFramePadding();
    if (!haveFolder) {
        ImGui::TextDisabled("The results folder appears here when an experiment is started.");
    } else {
        if (!shortRow) {
            ImGui::TextUnformatted("Results folder:");
            ImGui::SameLine();
        }
        if (linkText(runner->folder().c_str(), "Click: open this folder in Explorer")) openFolderInExplorer(runner->folder());
    }
    ImGui::PopClipRect();
    ImGui::SameLine(buttonsX);
    ImGui::BeginDisabled(!haveFolder || running());
    if (ImGui::Button(shortRow ? "Delete...###DeleteRun" : "Delete this run...###DeleteRun", ImVec2(deleteW, 0.0f))) results.requestDelete(runner->folder());
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        HelpUi::textTip("%s", running() ? "Available when the run is over or cancelled"
                                         : "Delete the results folder of this run from the disk (asks first)");
    }
    results.renderDeletePopup(session);
    std::string deletedFolder;
    if (results.takeDeletedFolder(deletedFolder) && runner
        && fs::u8path(runner->folder()).filename().u8string() == deletedFolder) {
        // папки запуску вже немає: Run у початковий стан
        runner.reset();
        runState = RunState::Idle;
        return;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!haveFolder || running());
    if (ImGui::Button("Show results", ImVec2(showW, 0.0f))) {
        results.select(runner->folder());
        requestedTab = PageTab::Results;
        switchTab = true;
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        HelpUi::textTip("%s", running() ? "Available when the run is over or cancelled"
                                         : "Open this run in the tab Results: tables by group and by run, export, Replay");
    }
}

void ExperimentsPage::renderRunBody(SessionContext& session) {
    if (runState == RunState::Idle || !runner) {
        ImGui::Spacing();
        wrappedGrey("Nothing has been run yet. Set up the experiment on the Setup tab and press Run experiment.");
        return;
    }
    const Experiment& runExp = runner->experiment();
    const bool search = (runExp.kind == ExperimentKind::Search);
    const int total = runner->totalRuns();
    const int done = runner->finishedRuns();
    int failed = 0;
    for (const ExperimentRunRecord& r : runner->records()) if (!r.ok) ++failed;
    const double now = ImGui::GetTime();
    const double elapsed = (running() ? now : runEndTime) - runStartTime;

    ImGui::Spacing();
    ImGui::TextWrapped("Experiment: %s (%s), map %s", runExp.name.c_str(), search ? "search only" : "drive", runExp.mapFile.c_str());
    char overlay[64];
    std::snprintf(overlay, sizeof(overlay), "run %d of %d", std::min(done + (running() ? 1 : 0), total), total);
    ImGui::ProgressBar(total > 0 ? static_cast<float>(done) / static_cast<float>(total) : 0.0f, ImVec2(-1.0f, 24.0f), overlay);

    if (running()) {
        const int repeats = experimentRepeats(runExp);
        const int caseCount = std::max(1, static_cast<int>(runner->cases().size()));
        const int g = done / (caseCount * repeats);
        const int c = (done / repeats) % caseCount;
        if (g < static_cast<int>(runner->groups().size())) {
            ImGui::TextWrapped("Now: %s  |  route %s  |  repeat %d  |  simulated %.1f s", runner->groups()[static_cast<size_t>(g)].label.c_str(),
                        runner->cases()[static_cast<size_t>(c)].name.c_str(), done % repeats, runner->activeRunSimTime());
        }
        const double remaining = (done > 0) ? elapsed * static_cast<double>(total - done) / static_cast<double>(done) : estimatedSeconds;
        ImGui::Text("Elapsed: %s    Remaining: about %s", timeText(elapsed).c_str(), timeText(remaining).c_str());
        ImGui::Text("Successful: %d    Failed: %d", done - failed, failed);
        if (ImGui::Button("Cancel", ImVec2(140.0f, 0.0f))) {
            runner->cancel();
            runState = RunState::Cancelled;
            runEndTime = now;
            session.statusLog.warning("Experiment cancelled: " + std::to_string(done) + " of " + std::to_string(total)
                                      + " runs are kept in " + runner->folder());
        }
        if (ImGui::IsItemHovered()) HelpUi::textTip("Stops the experiment. The runs already computed stay in the results folder.");
    } else {
        if (runState == RunState::Cancelled) {
            ImGui::TextColored(UiTheme::ColorImportant, "Cancelled: %d of %d runs were computed and are kept.", done, total);
        } else {
            ImGui::TextColored(UiTheme::ColorCorrect, "Finished: %d runs.", done);
        }
        ImGui::Text("Elapsed: %s    Successful: %d    Failed: %d", timeText(elapsed).c_str(), done - failed, failed);
        if (ImGui::Button("Back to Setup")) {
            requestedTab = PageTab::Setup;
            switchTab = true;
        }
    }

    // Групи: середні по вдалих заїздах
    ImGui::SeparatorText("Groups (means over the successful runs)");
    const std::vector<ExperimentGroupSummary> sums = runner->summaries();
    const float rowH = ImGui::GetTextLineHeightWithSpacing();
    const float groupsH = std::min(ImGui::GetContentRegionAvail().y * 0.45f, rowH * (static_cast<float>(sums.size()) + 1.6f));
    // Вузьке вікно: таблиця прокручується вбік, перший стовпець на місці
    const bool narrowTables = ImGui::GetContentRegionAvail().x < 760.0f;
    const ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp
                                       | (narrowTables ? ImGuiTableFlags_ScrollX : 0);
    if (ImGui::BeginTable("##ExperimentGroups", search ? 8 : 10, tableFlags, ImVec2(0.0f, std::max(groupsH, rowH * 2.6f)),
                          narrowTables ? 980.0f : 0.0f)) {
        ImGui::TableSetupScrollFreeze(narrowTables ? 1 : 0, 1);
        ImGui::TableSetupColumn("Group", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        if (search) {
            for (const char* name : { "Runs", "Found", "Expanded", "Length px", "Points", "Turns deg", "Search ms" }) ImGui::TableSetupColumn(name);
        } else {
            for (const char* name : { "Runs", "OK", "Failed", "Time s", "Driven px", "Avg speed", "CTE rms px", "Contacts", "Min clearance" }) {
                ImGui::TableSetupColumn(name);
            }
        }
        ImGui::TableHeadersRow();
        for (size_t g = 0; g < sums.size(); ++g) {
            const ExperimentGroupSummary& s = sums[g];
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(runner->groups()[g].label.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%d", s.runs);
            ImGui::TableNextColumn(); ImGui::Text("%d", s.ok);
            if (search) {
                ImGui::TableNextColumn(); ImGui::Text("%.1f", s.meanExpanded);
                ImGui::TableNextColumn(); ImGui::Text("%.1f", s.meanLengthPx);
                ImGui::TableNextColumn(); ImGui::Text("%.1f", s.meanPoints);
                ImGui::TableNextColumn(); ImGui::Text("%.1f", s.meanTurnDeg);
                ImGui::TableNextColumn(); ImGui::Text("%.4f", s.meanPlanMs);
            } else {
                ImGui::TableNextColumn();
                if (s.failed > 0) ImGui::TextColored(UiTheme::ColorCritical, "%d", s.failed);
                else ImGui::Text("%d", s.failed);
                ImGui::TableNextColumn(); ImGui::Text("%.2f", s.meanTimeS);
                ImGui::TableNextColumn(); ImGui::Text("%.1f", s.meanDrivenPx);
                ImGui::TableNextColumn(); ImGui::Text("%.1f", s.meanSpeed);
                ImGui::TableNextColumn(); ImGui::Text("%.2f", s.meanCteRmsPx);
                ImGui::TableNextColumn(); ImGui::Text("%d", s.contacts);
                ImGui::TableNextColumn(); ImGui::Text("%.2f", s.minClearancePx);
            }
        }
        ImGui::EndTable();
    }

    // Заїзди, найновіший зверху
    ImGui::SeparatorText("Runs (newest first)");
    const auto& records = runner->records();
    if (ImGui::BeginTable("##ExperimentRuns", 7, tableFlags, ImVec2(0.0f, std::max(rowH * 3.0f, ImGui::GetContentRegionAvail().y)),
                          narrowTables ? 760.0f : 0.0f)) {
        ImGui::TableSetupScrollFreeze(narrowTables ? 1 : 0, 1);
        ImGui::TableSetupColumn("#");
        ImGui::TableSetupColumn("Group", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Route", ImGuiTableColumnFlags_WidthStretch, 1.5f);
        ImGui::TableSetupColumn("Repeat");
        ImGui::TableSetupColumn("Outcome");
        ImGui::TableSetupColumn(search ? "Expanded" : "Time s");
        ImGui::TableSetupColumn(search ? "Length px" : "Driven px");
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(records.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const ExperimentRunRecord& r = records[records.size() - 1 - static_cast<size_t>(row)];
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::Text("%d", r.run);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(runner->groups()[static_cast<size_t>(r.group)].label.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(runner->cases()[static_cast<size_t>(r.route)].name.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%d", r.repeat);
                ImGui::TableNextColumn(); ImGui::TextColored(r.ok ? UiTheme::ColorCorrect : UiTheme::ColorCritical, "%s", r.outcome.c_str());
                ImGui::TableNextColumn();
                if (search) ImGui::Text("%d", r.expanded); else ImGui::Text("%.2f", r.timeS);
                ImGui::TableNextColumn();
                if (search) ImGui::Text("%.1f", r.lengthPx); else ImGui::Text("%.1f", r.drivenPx);
            }
        }
        ImGui::EndTable();
    }
}

// Вкладка Results: таблиці малює ExperimentResultsView, тут лише запит Replay
void ExperimentsPage::renderResults(SessionContext& session, GuiManager& gui) {
    std::function<void(const std::string&)> openFolder;
#ifdef _WIN32
    openFolder = [](const std::string& path) { openFolderInExplorer(path); };
#endif
    ImGui::BeginChild("##ResultsArea", ImVec2(0.0f, -footerHeight()));
    results.render(session, openFolder);
    {
        // клацання по "Saved: ..." у вікні Save chart image
        const std::string reveal = results.takeRevealRequest();
        if (!reveal.empty()) showFileInExplorer(reveal);
    }
    ImGui::EndChild();

    // Нижній рядок: останній файл експорту або папка запуску
    ImGui::AlignTextToFramePadding();
    if (!results.lastSavedFile().empty()) {
        ImGui::TextUnformatted("Saved:");
        ImGui::SameLine();
        if (linkText(results.lastSavedFile().c_str(), "Click: show this file in Explorer")) showFileInExplorer(results.lastSavedFile());
    } else if (!results.currentFolder().empty()) {
        ImGui::TextUnformatted("Run folder:");
        ImGui::SameLine();
        if (linkText(results.currentFolder().c_str(), "Click: open this folder in Explorer")) openFolderInExplorer(results.currentFolder());
    } else {
        ImGui::TextDisabled("Choose a run in the list on the left.");
    }

    std::string deletedFolder;
    if (results.takeDeletedFolder(deletedFolder) && runner && !running()
        && fs::u8path(runner->folder()).filename().u8string() == deletedFolder) {
        runner.reset(); // запуск із вкладки Run видалено
        runState = RunState::Idle;
    }

    std::string folder;
    int runNumber = 0;
    if (results.takeReplayRequest(folder, runNumber)) gui.requestReplay(folder, runNumber);
}

void ExperimentsPage::renderStatusLine(float screenW, float screenH, float barHeight, SessionContext& session, GuiManager& gui) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, screenH - barHeight), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(screenW, barHeight), ImGuiCond_Always);
    // текст посередині смуги по висоті
    const float padY = std::floor((barHeight - ImGui::GetTextLineHeight()) * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, padY));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.082f, 0.082f, 0.092f, 1.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
                                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus;
    if (ImGui::Begin("##ExperimentsStatusBar", nullptr, flags)) {
        const char* stateText = "Idle";
        if (runState == RunState::Running) stateText = "Running";
        else if (runState == RunState::Finished) stateText = "Finished";
        else if (runState == RunState::Cancelled) stateText = "Cancelled";
        ImGui::Text("Experiments  |  %s  |  %s", title().c_str(), stateText);
        if (runState == RunState::Running && runner) {
            ImGui::SameLine();
            ImGui::Text(" run %d of %d", std::min(runner->finishedRuns() + 1, runner->totalRuns()), runner->totalRuns());
        }
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        const float leftEnd = ImGui::GetItemRectMax().x;

        // Праворуч: останнє повідомлення і кнопка Log
        const float logW = ImGui::CalcTextSize("Log").x + 12.0f;
        const float logX = screenW - logW - 10.0f;
        const LogEntry* banner = session.statusLog.activeBanner();
        float rightStart = logX;
        float bannerX = 0.0f;
        if (banner) {
            // повідомлення лише якщо ліворуч лишається місце на підказки
            bannerX = logX - ImGui::CalcTextSize(banner->message.c_str()).x - 12.0f;
            if (bannerX > leftEnd + 220.0f) rightStart = bannerX;
            else banner = nullptr;
        }

        // Посередині: клавіші того, над чим курсор (з реєстру дій)
        ImGui::SameLine(0.0f, 8.0f);
        const float hintsAvail = rightStart - ImGui::GetCursorPosX() - 10.0f;
        if (hintsAvail > 60.0f) {
            unsigned heldMods = ModNone;
            const ImGuiIO& io = ImGui::GetIO();
            if (io.KeyCtrl) heldMods |= ModCtrl;
            if (io.KeyShift) heldMods |= ModShift;
            if (io.KeyAlt) heldMods |= ModAlt;
            ExperimentsHover hover = ExperimentsHover::Page;
            if (currentTab == PageTab::Results) {
                switch (results.hover()) {
                    case ExperimentResultsView::Hover::Table: hover = ExperimentsHover::Table; break;
                    case ExperimentResultsView::Hover::Chart: hover = ExperimentsHover::Chart; break;
                    case ExperimentResultsView::Hover::ChartBoxZoom: hover = ExperimentsHover::ChartBoxZoom; break;
                    case ExperimentResultsView::Hover::ChartExport: hover = ExperimentsHover::ChartExport; break;
                    case ExperimentResultsView::Hover::None: break;
                }
            }
            ActionHintContext hintCtx = experimentsHintContext(hover, running(), heldMods, session.keyHints);
            ActionHintContext fullCtx = experimentsHintContext(hover, running(), ModNone);
            if (!gui.pieTitle().empty()) {
                // відкрите pie-меню Mode: лише його дії
                StatusBarInput pieIn;
                pieIn.pieTitle = gui.pieTitle();
                pieIn.keyHints = session.keyHints;
                hintCtx = statusBarHintContext(pieIn);
                pieIn.keyHints = KeyHintMode::All;
                fullCtx = statusBarHintContext(pieIn);
            }
            const ActionHintLine line = buildActionHints(hintCtx);
            // повний список для таблиці при наведенні
            ActionHintLine full;
            if (session.keyHints != KeyHintMode::Off) full = buildActionHints(fullCtx);
            ImVec2 clipMin = ImGui::GetCursorScreenPos();
            const ImVec2 clipMax(clipMin.x + hintsAvail, clipMin.y + barHeight);
            clipMin.y -= 6.0f; // рамки клавіш виступають над рядком тексту
            ImGui::PushClipRect(clipMin, clipMax, true);
            const int shownHints = HelpUi::hintLine(line, hintsAvail);
            ImGui::PopClipRect();
            // у рядку не все: наведення показує всі дії таблицею
            if (shownHints < static_cast<int>(full.hints.size()) && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(clipMin, clipMax)) {
                HelpText all;
                all.title = full.title.empty() ? "Mouse and keys here" : full.title;
                all.keys = HelpUi::hintRows(full);
                HelpUi::tooltip(all);
            }
        }

        if (banner) {
            ImGui::SameLine(bannerX);
            ImGui::TextUnformatted(banner->message.c_str());
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                HelpUi::textTip("Click: %s the message log", showLogWindow ? "close" : "open");
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) showLogWindow = !showLogWindow;
            }
        }
        ImGui::SameLine(logX);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 0.0f));
        if (ImGui::Button("Log")) showLogWindow = !showLogWindow;
        ImGui::PopStyleVar();
        if (ImGui::IsItemHovered()) HelpUi::textTip("Message log (the same as the Log panel of Simulation and Map Editor)");
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    // Журнал: вікном над рядком стану, панелей стикування тут немає
    if (showLogWindow) {
        const float w = std::min(900.0f, screenW * 0.7f);
        const float h = std::min(280.0f, screenH * 0.4f);
        ImGui::SetNextWindowPos(ImVec2(screenW - w - 8.0f, screenH - barHeight - h - 6.0f), ImGuiCond_Appearing);
        ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Appearing);
        if (ImGui::Begin("Log###ExperimentsLogWindow", &showLogWindow,
                         ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse)) {
            gui.renderLogPanelBody(false, session);
        }
        ImGui::End();
    }
}

// ---------- Вікна запитів ----------

void ExperimentsPage::renderPopups(Scene* scene, SessionContext& session, GuiManager& gui) {
    if (openUnsavedPopup) { ImGui::OpenPopup("Unsaved Experiment Changes"); openUnsavedPopup = false; }
    if (openAbortPopup) { ImGui::OpenPopup("Abort Experiment Run"); openAbortPopup = false; }
    if (openSaveAsPopup) { ImGui::OpenPopup("Save Experiment As"); openSaveAsPopup = false; }
    if (openUnsavedFilesPopup) { ImGui::OpenPopup("Unsaved Map or Route"); openUnsavedFilesPopup = false; }

    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Unsaved Experiment Changes", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Experiment '%s' has unsaved changes.", fileStem.empty() ? "new experiment" : fileStem.c_str());
        ImGui::TextUnformatted("Do you want to save them before continuing?");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button(fileStem.empty() ? "Save as..." : "Save", ImVec2(100, 28))) {
            if (fileStem.empty()) {
                std::snprintf(saveNameBuf, sizeof(saveNameBuf), "%s", validFileStem(exp.name.c_str()) ? exp.name.c_str() : "experiment");
                openSaveAsPopup = true; // після збереження виконається відкладена дія
            } else if (saveExperiment(fileStem, session)) {
                executePending(scene, session);
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard", ImVec2(100, 28))) {
            exp = savedExp; // повертаємось до збереженого стану
            markSaved();
            syncAxisText();
            forceCheck = true;
            executePending(scene, session);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 28))) {
            pendingAction = PendingAction::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Save Experiment As", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("File name (letters, digits, '_' and '-'):");
        ImGui::SetNextItemWidth(300.0f);
        ImGui::InputText("##SaveExperimentName", saveNameBuf, sizeof(saveNameBuf));
        ImGui::SameLine();
        ImGui::TextDisabled(".json");
        const bool nameOk = validFileStem(saveNameBuf);
        const bool exists = nameOk && fileExists(std::string("experiments/") + saveNameBuf + ".json");
        if (!nameOk) ImGui::TextColored(UiTheme::ColorCritical, "Use only letters, digits, '_' and '-'.");
        else if (exists) ImGui::TextColored(UiTheme::ColorImportant, "The file exists and will be overwritten.");
        ImGui::Spacing();
        ImGui::BeginDisabled(!nameOk);
        if (ImGui::Button(exists ? "Overwrite" : "Save", ImVec2(100, 28))) {
            if (saveExperiment(saveNameBuf, session) && pendingAction != PendingAction::None) executePending(scene, session);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 28))) {
            pendingAction = PendingAction::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Abort Experiment Run", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (runner) {
            ImGui::Text("An experiment is running: %d of %d runs are done.", runner->finishedRuns(), runner->totalRuns());
        }
        ImGui::TextUnformatted("Abort the run and quit? The runs already computed are kept in the results folder.");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button("Abort and quit", ImVec2(140, 28))) {
            if (runner && running()) {
                runner->cancel();
                runState = RunState::Cancelled;
                runEndTime = ImGui::GetTime();
                session.statusLog.warning("Experiment cancelled: the computed runs are kept in " + runner->folder());
            }
            if (dirty()) {
                pendingAction = PendingAction::Quit;
                openUnsavedPopup = true;
            } else {
                quitContinue = true;
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Continue the run", ImVec2(140, 28))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Unsaved Map or Route", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("The experiment reads files from disk, and these have unsaved changes:");
        const std::vector<std::string> unsaved = unsavedInputs(scene, session, gui);
        for (const std::string& u : unsaved) ImGui::BulletText("%s", u.c_str());
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button("Save and run", ImVec2(140, 28))) {
            bool ok = true;
            for (const std::string& u : unsaved) {
                if (u.rfind("map ", 0) == 0) {
                    ok = gui.saveCurrentMap(scene, session) && ok;
                    // запускаємо саме для щойно збереженої карти
                    exp.mapChecksum = ExperimentFile::mapChecksum(exp.mapFile);
                } else {
                    ok = gui.saveRouteNow(session.currentRouteName, scene, session) && ok;
                }
            }
            if (ok) startRun(session);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Run saved files", ImVec2(140, 28))) {
            startRun(session);
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::IsItemHovered()) HelpUi::textTip("Runs with the files as they are on disk; the unsaved changes are not used");
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 28))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}
