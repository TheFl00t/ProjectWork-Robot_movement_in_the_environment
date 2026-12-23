#pragma once

#include "../model/ExperimentResults.h"

#include <string>
#include <vector>

// Папки результатів: results/experiments/<назва>_<дата_час>/
namespace ExperimentResultsFile {

struct FolderInfo {
    std::string name;   // назва папки: <назва експерименту>_<РРРРММДД>_<ГГХХСС>
    std::string path;   // шлях для ConfigLoader::resolveDataPath
};

// Папки з runs.csv у root, найновіші зверху
std::vector<FolderInfo> list(const std::string& root);

// runs.csv і run_info.json. У старих папках довідки немає:
// тоді назва, карта і тип з experiment.json, попередження з summary.txt
bool load(const std::string& folder, ResultSet& out, std::string& error);

// відмовляє, якщо це не папка запуску всередині root (немає runs.csv або шлях деінде)
bool remove(const std::string& root, const std::string& folderName, std::string& error);

// та сама папка, хоч шлях записано по-різному
bool samePath(const std::string& a, const std::string& b);

// повертає шлях файлу або порожній рядок
std::string writeText(const std::string& folder, const std::string& fileName, const std::string& text);
// Те саме для двійкового файла (картинка графіка)
std::string writeBytes(const std::string& folder, const std::string& fileName, const std::vector<unsigned char>& bytes);

} // namespace ExperimentResultsFile
