#include "ExperimentResultsFile.h"
#include "ConfigLoader.h"
#include "ExperimentFile.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

std::string readWholeFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) return {};
    std::stringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

// позначка часу в кінці назви папки: "_РРРРММДД_ГГХХСС" (може бути ще "_2")
// за нею папки сортуються від нових до старих
std::string stampOf(const std::string& name) {
    for (size_t pos = name.size(); pos-- > 0;) {
        if (name[pos] != '_' || pos + 16 > name.size()) continue;
        bool ok = (name[pos + 9] == '_');
        for (size_t i = 1; i <= 15 && ok; ++i) {
            if (i == 9) continue;
            ok = (name[pos + i] >= '0' && name[pos + i] <= '9');
        }
        if (ok) return name.substr(pos + 1);
    }
    return {};
}

} // namespace

std::vector<ExperimentResultsFile::FolderInfo> ExperimentResultsFile::list(const std::string& root) {
    std::vector<FolderInfo> out;
    std::error_code ec;
    const fs::path dir = fs::u8path(ConfigLoader::resolveDataPath(root));
    if (!fs::is_directory(dir, ec)) return out;
    for (const fs::directory_entry& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_directory(ec)) continue;
        if (!fs::exists(entry.path() / "runs.csv", ec)) continue;
        FolderInfo info;
        info.name = entry.path().filename().u8string();
        info.path = root + "/" + info.name;
        out.push_back(info);
    }
    std::sort(out.begin(), out.end(), [](const FolderInfo& a, const FolderInfo& b) {
        const std::string sa = stampOf(a.name), sb = stampOf(b.name);
        if (sa != sb) return sa > sb;
        return a.name < b.name;
    });
    return out;
}

bool ExperimentResultsFile::load(const std::string& folder, ResultSet& out, std::string& error) {
    out = ResultSet{};
    const fs::path dir = fs::u8path(ConfigLoader::resolveDataPath(folder));
    const std::string csv = readWholeFile(dir / "runs.csv");
    if (csv.empty()) {
        error = "cannot read runs.csv in " + folder;
        return false;
    }
    if (!parseRunsCsv(csv, out, error)) return false;

    // Довідка про запуск
    bool haveInfo = false;
    const std::string infoText = readWholeFile(dir / "run_info.json");
    if (!infoText.empty()) {
        try {
            const nlohmann::json info = nlohmann::json::parse(infoText);
            out.experimentName = info.value("experiment", std::string());
            out.mapFile = info.value("map", std::string());
            out.drive = info.value("type", std::string("drive")) != "search";
            out.plannedRuns = info.value("planned_runs", 0);
            out.cancelled = info.value("cancelled", false);
            out.durationS = info.value("duration_s", -1.0);
            if (info.contains("warnings") && info["warnings"].is_array()) {
                for (const auto& w : info["warnings"]) if (w.is_string()) out.warnings.push_back(w.get<std::string>());
            }
            haveInfo = true;
        } catch (const std::exception&) {
            haveInfo = false; // зіпсований файл довідки: беремо те, що є в інших файлах
        }
    }
    if (!haveInfo) {
        Experiment exp;
        std::string err;
        if (ExperimentFile::load(folder + "/experiment.json", exp, err)) {
            out.experimentName = exp.name;
            out.mapFile = exp.mapFile;
            out.drive = (exp.kind == ExperimentKind::Drive);
        } else {
            out.drive = (out.metricIndex("time_s") >= 0);
        }
        // попередження: рядки "- ..." після рядка "Warnings:" у summary.txt
        std::istringstream summary(readWholeFile(dir / "summary.txt"));
        std::string line;
        bool inWarnings = false;
        while (std::getline(summary, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line == "Warnings:") inWarnings = true;
            else if (inWarnings && line.rfind("- ", 0) == 0) out.warnings.push_back(line.substr(2));
        }
    }
    return true;
}

bool ExperimentResultsFile::remove(const std::string& root, const std::string& folderName, std::string& error) {
    std::error_code ec;
    if (folderName.empty() || folderName.find('/') != std::string::npos || folderName.find('\\') != std::string::npos
        || folderName == "." || folderName == "..") {
        error = "not a results folder name: " + folderName;
        return false;
    }
    const fs::path dir = fs::u8path(ConfigLoader::resolveDataPath(root)) / fs::u8path(folderName);
    if (!fs::is_directory(dir, ec) || !fs::exists(dir / "runs.csv", ec)) {
        error = "not a results folder: " + folderName;
        return false;
    }
    fs::remove_all(dir, ec);
    if (ec) {
        error = "cannot delete " + folderName + ": " + ec.message();
        return false;
    }
    return true;
}

bool ExperimentResultsFile::samePath(const std::string& a, const std::string& b) {
    if (a == b) return true;
    if (a.empty() || b.empty()) return false;
    std::error_code ec;
    const fs::path pa = fs::weakly_canonical(fs::u8path(ConfigLoader::resolveDataPath(a)), ec);
    if (ec) return false;
    const fs::path pb = fs::weakly_canonical(fs::u8path(ConfigLoader::resolveDataPath(b)), ec);
    return !ec && pa == pb;
}

std::string ExperimentResultsFile::writeText(const std::string& folder, const std::string& fileName, const std::string& text) {
    const fs::path path = fs::u8path(ConfigLoader::resolveDataPath(folder)) / fs::u8path(fileName);
    std::ofstream file(path, std::ios::binary);
    if (!file.is_open()) return {};
    file << text;
    return folder + "/" + fileName;
}

std::string ExperimentResultsFile::writeBytes(const std::string& folder, const std::string& fileName, const std::vector<unsigned char>& bytes) {
    const fs::path path = fs::u8path(ConfigLoader::resolveDataPath(folder)) / fs::u8path(fileName);
    std::ofstream file(path, std::ios::binary);
    if (!file.is_open()) return {};
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return file.good() ? folder + "/" + fileName : std::string();
}
