#pragma once

#include "../model/Experiment.h"
#include "../view/Camera2D.h"
#include "ExperimentResultsView.h"
#include "ExperimentRunner.h"

#include <memory>
#include <string>
#include <vector>

struct GLFWwindow;
class Scene;
class GuiManager;
struct SessionContext;

// Сторінка Experiments: вкладки Setup | Run | Results, без панелей стикування
// Перевірку і заїзди виконує ExperimentRunner, порціями по кілька мс за кадр
class ExperimentsPage {
public:
    // rect - між рядком вкладок режимів і рядком стану
    void render(const Rect2D& rect, GLFWwindow* window, Scene* scene, SessionContext& session, GuiManager& gui);
    // Вікна запитів сторінки, малюються в будь-якому режимі
    void renderPopups(Scene* scene, SessionContext& session, GuiManager& gui);
    // Рядок стану сторінки
    void renderStatusLine(float screenW, float screenH, float barHeight, SessionContext& session, GuiManager& gui);
    // Відкрити Results наступного кадру (повернення з Replay)
    void showResultsTab() { requestedTab = PageTab::Results; switchTab = true; }
    // Знімок графіка: true один раз, у кадрі для знімка
    bool takeChartImageRequest(ExperimentResultsView::ChartImageRequest& out) { return results.takeChartImageRequest(out); }

    bool running() const { return runState == RunState::Running; }
    bool dirty() const;               // змінено після збереження / відкриття
    std::string title() const;        // назва файлу або "new experiment", із зірочкою

    // Закриття програми: іде запуск або є незбережені зміни
    bool needsQuitQuestion() const { return running() || dirty(); }
    void askBeforeQuit();
    // true один раз після відповіді, що дозволяє закривати далі
    bool takeQuitContinue();

    void saveShortcut(SessionContext& session); // Ctrl+S
    // Відкрити експеримент за назвою файлу, про незбережені зміни питає
    void requestOpen(const std::string& stem, Scene* scene, SessionContext& session) {
        requestAction(PendingAction::OpenExperiment, stem, scene, session);
    }

private:
    enum class RunState { Idle, Running, Finished, Cancelled };
    enum class PageTab { Setup, Run, Results };
    enum class PendingAction { None, NewExperiment, OpenExperiment, Quit };

    // --- експеримент, який редагується ---
    Experiment exp;
    std::string fileStem;        // experiments/<fileStem>.json, порожньо = не збережений
    std::string savedText;       // текст файлу на момент збереження / відкриття
    Experiment savedExp;         // до нього повертає Discard
    bool initialised = false;

    // --- перевірка (prepare) ---
    ExperimentRunner checker;
    std::string checkedText;     // для якого тексту остання перевірка
    std::string seenText;        // текст минулого кадру
    double lastChangeTime = 0.0;
    bool checkValid = false;
    bool forceCheck = true;
    double estimatedSeconds = 0.0;
    int lastFrame = -10;

    // --- запуск ---
    std::unique_ptr<ExperimentRunner> runner;
    RunState runState = RunState::Idle;
    double runStartTime = 0.0;
    double runEndTime = 0.0;
    PageTab currentTab = PageTab::Setup;
    PageTab requestedTab = PageTab::Setup;
    bool switchTab = false;

    // --- результати ---
    ExperimentResultsView results{ "results/experiments" };
    bool showLogWindow = false;

    // --- вікна запитів ---
    PendingAction pendingAction = PendingAction::None;
    std::string pendingStem;
    bool openUnsavedPopup = false;
    bool openAbortPopup = false;
    bool openSaveAsPopup = false;
    bool openUnsavedFilesPopup = false;
    bool quitContinue = false;
    char saveNameBuf[96] = "experiment";
    std::vector<std::string> axisText; // текст списку значень кожного параметра перебору

    void ensureInitialised(Scene* scene, SessionContext& session);
    void newExperiment(Scene* scene, SessionContext& session);
    bool openExperiment(const std::string& stem, SessionContext& session);
    bool saveExperiment(const std::string& stem, SessionContext& session);
    void markSaved();
    void requestAction(PendingAction action, const std::string& stem, Scene* scene, SessionContext& session);
    void executePending(Scene* scene, SessionContext& session);
    void syncAxisText();

    void updateCheck();
    void updateRun(SessionContext& session);
    void startRun(SessionContext& session);

    void renderFileRow(Scene* scene, SessionContext& session);
    void renderSetup(GLFWwindow* window, Scene* scene, SessionContext& session, GuiManager& gui);
    // narrow: перевірка і міні-карта стають розділами над рештою
    void renderSetupFields(GLFWwindow* window, Scene* scene, SessionContext& session, GuiManager& gui, bool narrow);
    std::string checkSummary() const; // "2 errors, 1 warning" для заголовка Check
    void renderRobotFields(Scene* scene, SessionContext& session);
    void renderSweepFields();
    void renderMiniMap(Scene* scene, const SessionContext& session, float height);
    void renderCheckMessages();
    void renderRun(SessionContext& session);
    void renderRunBody(SessionContext& session);
    void renderResults(SessionContext& session, GuiManager& gui);

    // Незбережені карта / маршрут експерименту (він читає файли з диска)
    std::vector<std::string> unsavedInputs(Scene* scene, const SessionContext& session, const GuiManager& gui) const;
};
