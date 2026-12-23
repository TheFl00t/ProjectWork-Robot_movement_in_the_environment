#pragma once

#include "../model/Experiment.h"

#include <string>
#include <vector>

// Файл експерименту: experiments/*.json
// блоки: meta, map, type, time_limit, search_repeats, robot, routes, start, jitter, sweep
namespace ExperimentFile {

constexpr int FORMAT_VERSION = 1;

// однакові експерименти дають однаковий текст
std::string toText(const Experiment& exp);

// контрольну суму карти заповнює той, хто зберігає
bool save(const std::string& fileName, const Experiment& exp, std::string* outError = nullptr);

// невідомий параметр перебору або зіпсований JSON = помилка
bool load(const std::string& fileName, Experiment& out, std::string& outError);

// контрольна сума карти без '\r' (CRLF і LF дають одне й те саме)
// порожній рядок, якщо файл не читається
std::string mapChecksum(const std::string& mapFile);

// назви файлів без .json
std::vector<std::string> list();

} // namespace ExperimentFile
