#include "ExperimentFile.h"
#include "ConfigLoader.h"
#include "../model/TextOrder.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace ExperimentFile {

namespace {

using ojson = nlohmann::ordered_json;

// алгоритм і джерело карти пишемо назвою, решту числом
ojson valueToJson(SweepParam p, float v) {
    if (sweepParamIsNamed(p)) return sweepValueText(p, v);
    return v;
}

bool valueFromJson(SweepParam p, const json& j, float& out) {
    if (j.is_number()) {
        out = j.get<float>();
        return true;
    }
    if (j.is_string()) return sweepValueFromText(p, j.get<std::string>(), out);
    return false;
}

} // namespace

// за цим текстом вкладка Experiments бачить незбережені зміни
std::string toText(const Experiment& exp) {
    ojson data;
    data["meta"]["type"] = "experiment";
    data["meta"]["format"] = FORMAT_VERSION;
    data["meta"]["name"] = exp.name;
    data["map"]["file"] = exp.mapFile;
    data["map"]["checksum"] = exp.mapChecksum;
    data["type"] = (exp.kind == ExperimentKind::Search) ? "search" : "drive";
    data["time_limit"] = exp.timeLimit;
    data["search_repeats"] = exp.searchRepeats;

    // знімок параметрів робота: ключі як у профілі, без кольорів
    json robot = ConfigLoader::robotProfileToJson(exp.robot);
    if (robot.contains("body")) {
        robot["body"].erase("style");
        robot["body"].erase("heading_color");
    }
    data["robot"] = ojson::parse(robot.dump());

    if (exp.routes.random) {
        data["routes"]["source"] = "random";
        data["routes"]["count"] = exp.routes.count;
        data["routes"]["seed"] = exp.routes.seed;
        data["routes"]["min_distance"] = exp.routes.minDistance;
    } else {
        data["routes"]["source"] = "files";
        data["routes"]["files"] = exp.routes.files;
    }

    if (exp.start.useSpawn) {
        data["start"]["source"] = "spawn";
    } else {
        data["start"]["source"] = "position";
        data["start"]["position"] = { exp.start.position.x, exp.start.position.y };
        data["start"]["heading_deg"] = exp.start.headingDeg;
    }

    data["jitter"]["position_px"] = exp.jitter.positionPx;
    data["jitter"]["heading_deg"] = exp.jitter.headingDeg;
    data["jitter"]["repeats"] = exp.jitter.repeats;
    data["jitter"]["seed"] = exp.jitter.seed;

    data["sweep"]["mode"] = (exp.sweepMode == SweepMode::OneAtATime) ? "one_at_a_time" : "all_combinations";
    data["sweep"]["parameters"] = ojson::array();
    for (const SweepAxis& axis : exp.axes) {
        ojson a;
        a["name"] = sweepParamInfo(axis.param).key;
        if (axis.isRange) {
            a["from"] = axis.from;
            a["to"] = axis.to;
            a["step"] = axis.step;
        } else {
            a["values"] = ojson::array();
            for (float v : axis.values) a["values"].push_back(valueToJson(axis.param, v));
        }
        data["sweep"]["parameters"].push_back(a);
    }
    return data.dump(2) + "\n";
}

bool save(const std::string& fileName, const Experiment& exp, std::string* outError) {
    std::error_code ec;
    const fs::path p = fs::u8path(ConfigLoader::resolveDataPath(fileName));
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream file(p);
    if (!file.is_open()) {
        if (outError) *outError = "Failed to open experiment file for writing: " + fileName;
        return false;
    }
    file << toText(exp);
    return static_cast<bool>(file);
}

bool load(const std::string& fileName, Experiment& out, std::string& outError) {
    std::ifstream file(fs::u8path(ConfigLoader::resolveDataPath(fileName)));
    if (!file.is_open()) {
        outError = "file not found";
        return false;
    }
    try {
        const json data = json::parse(file);
        if (!data.is_object() || !data.contains("meta") || !data["meta"].is_object()
            || data["meta"].value("type", std::string()) != "experiment") {
            outError = "not an experiment file (no meta.type = \"experiment\")";
            return false;
        }
        if (data["meta"].value("format", 1) > FORMAT_VERSION) {
            outError = "the experiment file was made by a newer version of the program";
            return false;
        }
        Experiment exp;
        exp.name = data["meta"].value("name", exp.name);
        if (data.contains("map") && data["map"].is_object()) {
            exp.mapFile = data["map"].value("file", std::string());
            exp.mapChecksum = data["map"].value("checksum", std::string());
        }
        const std::string type = data.value("type", std::string("drive"));
        if (type != "drive" && type != "search") {
            outError = "unknown type '" + type + "' (expected drive or search)";
            return false;
        }
        exp.kind = (type == "search") ? ExperimentKind::Search : ExperimentKind::Drive;
        exp.timeLimit = data.value("time_limit", exp.timeLimit);
        exp.searchRepeats = std::clamp(data.value("search_repeats", exp.searchRepeats), 1, 101);

        // чого у файлі немає, лишається типовим
        if (data.contains("robot") && data["robot"].is_object()) {
            ConfigLoader::robotProfileFromJson(data["robot"], exp.robot);
        }
        exp.robot.name = exp.name;

        if (data.contains("routes") && data["routes"].is_object()) {
            const json& r = data["routes"];
            exp.routes.random = (r.value("source", std::string("files")) == "random");
            if (r.contains("files") && r["files"].is_array()) {
                for (const auto& f : r["files"]) exp.routes.files.push_back(f.get<std::string>());
            }
            exp.routes.count = r.value("count", exp.routes.count);
            exp.routes.seed = r.value("seed", exp.routes.seed);
            exp.routes.minDistance = r.value("min_distance", exp.routes.minDistance);
        }
        if (data.contains("start") && data["start"].is_object()) {
            const json& s = data["start"];
            exp.start.useSpawn = (s.value("source", std::string("spawn")) != "position");
            if (s.contains("position") && s["position"].is_array() && s["position"].size() >= 2) {
                exp.start.position = glm::vec2(s["position"][0].get<float>(), s["position"][1].get<float>());
            }
            exp.start.headingDeg = s.value("heading_deg", 0.0f);
        }
        if (data.contains("jitter") && data["jitter"].is_object()) {
            const json& j = data["jitter"];
            exp.jitter.positionPx = j.value("position_px", 0.0f);
            exp.jitter.headingDeg = j.value("heading_deg", 0.0f);
            exp.jitter.repeats = j.value("repeats", 1);
            exp.jitter.seed = j.value("seed", exp.jitter.seed);
        }
        if (data.contains("sweep") && data["sweep"].is_object()) {
            const json& s = data["sweep"];
            const std::string mode = s.value("mode", std::string("all_combinations"));
            if (mode != "all_combinations" && mode != "one_at_a_time") {
                outError = "unknown sweep mode '" + mode + "'";
                return false;
            }
            exp.sweepMode = (mode == "one_at_a_time") ? SweepMode::OneAtATime : SweepMode::AllCombinations;
            if (s.contains("parameters") && s["parameters"].is_array()) {
                for (const auto& a : s["parameters"]) {
                    SweepAxis axis;
                    const std::string name = a.value("name", std::string());
                    if (!sweepParamFromKey(name, axis.param)) {
                        outError = "unknown sweep parameter '" + name + "'";
                        return false;
                    }
                    if (a.contains("from") || a.contains("to") || a.contains("step")) {
                        axis.isRange = true;
                        axis.from = a.value("from", 0.0f);
                        axis.to = a.value("to", axis.from);
                        axis.step = a.value("step", 1.0f);
                    } else if (a.contains("values") && a["values"].is_array()) {
                        for (const auto& v : a["values"]) {
                            float value = 0.0f;
                            if (!valueFromJson(axis.param, v, value)) {
                                outError = "parameter '" + name + "': unknown value " + v.dump();
                                return false;
                            }
                            axis.values.push_back(value);
                        }
                    }
                    exp.axes.push_back(axis);
                }
            }
        }
        out = exp;
        return true;
    } catch (const std::exception& e) {
        outError = std::string("bad JSON: ") + e.what();
        return false;
    }
}

std::string mapChecksum(const std::string& mapFile) {
    std::ifstream file(fs::u8path(ConfigLoader::resolveDataPath(mapFile)), std::ios::binary);
    if (!file.is_open()) return "";
    std::stringstream ss;
    ss << file.rdbuf();
    std::string bytes = ss.str();
    bytes.erase(std::remove(bytes.begin(), bytes.end(), '\r'), bytes.end());
    return fnv1a64Hex(bytes);
}

std::vector<std::string> list() {
    std::vector<std::string> names;
    std::error_code ec;
    const fs::path dir = ConfigLoader::getBaseDir() / "experiments";
    if (fs::exists(dir, ec) && fs::is_directory(dir, ec)) {
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".json") names.push_back(entry.path().stem().u8string());
        }
    }
    std::sort(names.begin(), names.end(), naturalTextLess);
    return names;
}

} // namespace ExperimentFile
