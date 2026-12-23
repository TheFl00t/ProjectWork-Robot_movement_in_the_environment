#include "ExperimentReplay.h"
#include "ConfigLoader.h"
#include "ExperimentFile.h"
#include "HeadlessSim.h"
#include "Scene.h"

#include <filesystem>

namespace fs = std::filesystem;

bool ExperimentReplay::load(const std::string& folder, int runNumber, ReplayRun& out, std::string& error) {
    error.clear();
    Experiment exp;
    if (!ExperimentFile::load(folder + "/experiment.json", exp, error)) {
        error = "cannot read experiment.json in " + folder + ": " + error;
        return false;
    }
    if (exp.kind != ExperimentKind::Drive) {
        error = "only drive experiments can be replayed (this one is search only)";
        return false;
    }

    // беремо копії з папки результатів: робочі файли могли змінити
    exp.mapFile = folder + "/map.json";
    exp.mapChecksum.clear();
    for (std::string& file : exp.routes.files) {
        file = folder + "/routes/" + fs::u8path(file).filename().u8string();
    }

    // prepare з тим самим seed дає ті самі пари, старти і групи
    ExperimentRunner runner;
    if (!runner.prepare(exp)) {
        error = runner.errors.empty() ? std::string("the experiment cannot be prepared") : runner.errors[0];
        return false;
    }
    if (runNumber < 1 || runNumber > runner.totalRuns()) {
        error = "there is no run #" + std::to_string(runNumber) + " in this experiment";
        return false;
    }
    const ExperimentRunRecord plan = runner.runPlan(runNumber);
    const ExperimentGroup& group = runner.groups()[static_cast<size_t>(plan.group)];

    out = ReplayRun{};
    out.folder = folder;
    out.runNumber = runNumber;
    out.group = plan.group;
    out.repeat = plan.repeat;
    out.groupLabel = group.label;
    out.mapFile = exp.mapFile;
    out.profile = experimentGroupProfile(exp, group);
    out.route = runner.cases()[static_cast<size_t>(plan.route)];
    out.start = plan.start;
    out.timeLimit = exp.timeLimit;
    return true;
}

std::unique_ptr<Scene> ExperimentReplay::buildScene(const ReplayRun& run) {
    auto scene = ConfigLoader::loadScene(run.mapFile, 1280, 720);
    if (!scene || !scene->getRobot() || !scene->getEnvironmentPointer()) return nullptr;

    // ті самі налаштування, що ExperimentRunner передає у HeadlessSim
    // карта вже завантажена, ліміт часу перевіряє той, хто крокує сцену
    ExperimentRunRecord record;
    record.start = run.start;
    ExperimentRunner helper;
    const SimConfig cfg = helper.driveConfig(record, run.profile, run.route);
    HeadlessSim::configureScene(*scene, cfg);
    return scene;
}
