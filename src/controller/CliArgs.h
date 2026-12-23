#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// Розбір аргументів консольних режимів (simulate, benchmark, experiment...)
// Ключ пишеться трьома способами: --cell 20, --cell=20, cell=20
// У назві регістр і _ / - не розрізняються (los_margin = --los-margin)
namespace CliArgs {

enum class ValueKind {
    Flag,     // без значення: --lidar
    Number,   // дробове число в межах min..max
    Integer,  // ціле число в межах min..max
    Pair,     // два числа через кому: x,y
    Triple,   // три числа через кому: v,omega,seconds
    Choice,   // одна з назв списку (або її номер)
    Text      // будь-який текст: назва файлу
};

struct OptionSpec {
    std::string name;       // назва без дефісів: "cell", "max-speed"
    ValueKind kind = ValueKind::Flag;
    std::string valueName;  // як значення назване в довідці: "px", "x,y", "file"
    std::string help;       // одне речення для довідки
    double min = 1.0;       // межі для Number / Integer, min > max - меж немає
    double max = 0.0;
    std::vector<std::string> choices; // для Choice
};

// Короткі конструктори для таблиці ключів режиму
inline OptionSpec flag(const std::string& name, const std::string& help) {
    OptionSpec o; o.name = name; o.kind = ValueKind::Flag; o.help = help; return o;
}
inline OptionSpec number(const std::string& name, const std::string& valueName, double min, double max, const std::string& help) {
    OptionSpec o; o.name = name; o.kind = ValueKind::Number; o.valueName = valueName; o.min = min; o.max = max; o.help = help; return o;
}
inline OptionSpec integer(const std::string& name, const std::string& valueName, double min, double max, const std::string& help) {
    OptionSpec o = number(name, valueName, min, max, help); o.kind = ValueKind::Integer; return o;
}
inline OptionSpec pair(const std::string& name, const std::string& valueName, const std::string& help) {
    OptionSpec o; o.name = name; o.kind = ValueKind::Pair; o.valueName = valueName; o.help = help; return o;
}
inline OptionSpec triple(const std::string& name, const std::string& valueName, const std::string& help) {
    OptionSpec o; o.name = name; o.kind = ValueKind::Triple; o.valueName = valueName; o.help = help; return o;
}
inline OptionSpec choice(const std::string& name, const std::string& valueName, const std::vector<std::string>& choices, const std::string& help) {
    OptionSpec o; o.name = name; o.kind = ValueKind::Choice; o.valueName = valueName; o.choices = choices; o.help = help; return o;
}
inline OptionSpec text(const std::string& name, const std::string& valueName, const std::string& help) {
    OptionSpec o; o.name = name; o.kind = ValueKind::Text; o.valueName = valueName; o.help = help; return o;
}

struct OptionGroup {
    std::string title;               // заголовок групи в довідці: "Planner"
    std::vector<OptionSpec> options;
};

struct ModeSpec {
    std::string name;                     // "simulate" (можна і "--simulate")
    std::string summary;                  // один рядок: що робить режим
    std::vector<std::string> positionals; // ключі, які можна писати без назви, у цьому порядку
    size_t required = 0;                  // скільки перших позиційних ключів обов'язкові
    std::vector<OptionGroup> groups;
    std::vector<std::string> examples;    // готові команди, у довідці йдуть першими
    std::vector<std::string> notes;       // рядки внизу довідки

    const OptionSpec* find(const std::string& optionName) const {
        for (const OptionGroup& g : groups) {
            for (const OptionSpec& o : g.options) {
                if (o.name == optionName) return &o;
            }
        }
        return nullptr;
    }
    std::vector<std::string> optionNames() const {
        std::vector<std::string> names;
        for (const OptionGroup& g : groups) {
            for (const OptionSpec& o : g.options) names.push_back(o.name);
        }
        return names;
    }
};

// ---------- текст ----------

inline std::string lowerText(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Назва в одному вигляді: без дефісів на початку, малі літери, _ як -
inline std::string normalizeName(const std::string& raw) {
    size_t start = 0;
    while (start < raw.size() && start < 2 && raw[start] == '-') ++start;
    std::string s = lowerText(raw.substr(start));
    std::replace(s.begin(), s.end(), '_', '-');
    return s;
}

// Відстань Левенштейна: скільки замін, вставок чи видалень між словами
// prev - попередній рядок таблиці, cur - поточний
inline int editDistance(const std::string& a, const std::string& b) {
    std::vector<int> prev(b.size() + 1), cur(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) prev[j] = static_cast<int>(j);
    for (size_t i = 1; i <= a.size(); ++i) {
        cur[0] = static_cast<int>(i);
        for (size_t j = 1; j <= b.size(); ++j) {
            const int change = prev[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1);
            cur[j] = std::min({ prev[j] + 1, cur[j - 1] + 1, change });
        }
        prev.swap(cur);
    }
    return prev[b.size()];
}

// Найближча за написанням назва зі списку (порожньо, якщо схожої немає)
// Дозволено 1 помилку в коротких словах, 2 від 5 літер, 3 від 9 літер
inline std::string closestName(const std::string& word, const std::vector<std::string>& candidates) {
    const std::string w = lowerText(word);
    std::string best;
    int bestDistance = 1000;
    for (const std::string& candidate : candidates) {
        const int d = editDistance(w, lowerText(candidate));
        if (d < bestDistance) {
            bestDistance = d;
            best = candidate;
        }
    }
    const int allowed = (w.size() >= 9) ? 3 : (w.size() >= 5 ? 2 : 1);
    return (bestDistance <= allowed) ? best : std::string();
}

inline std::string joinNames(const std::vector<std::string>& names, const std::string& separator = ", ") {
    std::string out;
    for (const std::string& n : names) out += (out.empty() ? "" : separator) + n;
    return out;
}

// ---------- числа ----------

// Число без зайвого: "20", "-3.5", "1e3". "abc", "20px", nan, inf - не число
inline bool parseNumber(const std::string& textValue, double& out) {
    if (textValue.empty() || std::isspace(static_cast<unsigned char>(textValue[0]))) return false;
    char* end = nullptr;
    const double v = std::strtod(textValue.c_str(), &end);
    if (end != textValue.c_str() + textValue.size()) return false; // після числа лишився текст
    if (!std::isfinite(v)) return false;
    out = v;
    return true;
}

// Ціле число: лише знак і цифри ("42", "-1"), "4.0" і "1e3" не цілі
inline bool parseInteger(const std::string& textValue, double& out) {
    if (textValue.empty()) return false;
    size_t i = (textValue[0] == '-' || textValue[0] == '+') ? 1 : 0;
    if (i >= textValue.size()) return false;
    for (size_t k = i; k < textValue.size(); ++k) {
        if (!std::isdigit(static_cast<unsigned char>(textValue[k]))) return false;
    }
    return parseNumber(textValue, out);
}

// Кілька чисел через кому: "600,400" -> {600, 400}. Рівно count чисел
inline bool parseNumberList(const std::string& textValue, size_t count, std::vector<double>& out) {
    out.clear();
    size_t start = 0;
    while (true) {
        const size_t comma = textValue.find(',', start);
        const std::string part = textValue.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        double v = 0.0;
        if (!parseNumber(part, v)) return false;
        out.push_back(v);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return out.size() == count;
}

// Число для повідомлення без зайвих нулів: 20, 0.5, 4294967295
inline std::string numberText(double v) {
    char buf[48];
    if (std::fabs(v - std::round(v)) < 1e-9 && std::fabs(v) < 1e15) std::snprintf(buf, sizeof(buf), "%.0f", v);
    else std::snprintf(buf, sizeof(buf), "%g", v);
    return buf;
}

inline bool hasRange(const OptionSpec& o) { return o.min <= o.max; }
inline std::string rangeText(const OptionSpec& o) { return numberText(o.min) + " to " + numberText(o.max); }

// ---------- результат розбору ----------

struct Arg {
    std::string name; // назва ключа з опису режиму
    std::string text; // перевірене значення (для Choice - назва зі списку), для Flag порожнє
};

struct Parsed {
    std::string error;      // порожній - усе гаразд, інакше одне речення, що не так
    bool helpAsked = false; // серед аргументів був --help / -h / help
    bool missingRequired = false; // не вказано обов'язковий аргумент (показують коротку довідку)
    std::vector<Arg> args;  // у порядку командного рядка (для simulate порядок важливий)

    bool ok() const { return error.empty(); }
    bool has(const std::string& name) const {
        for (const Arg& a : args) if (a.name == name) return true;
        return false;
    }
    // Значення ключа (якщо написано кілька разів - останнє)
    std::string text(const std::string& name, const std::string& fallback = "") const {
        std::string out = fallback;
        for (const Arg& a : args) if (a.name == name) out = a.text;
        return out;
    }
    double number(const std::string& name, double fallback) const {
        double v = fallback;
        for (const Arg& a : args) if (a.name == name) parseNumber(a.text, v);
        return v;
    }
};

// Перевірка одного значення за описом ключа
// true - value в охайному вигляді (для Choice назва зі списку), false - є error
inline bool checkValue(const OptionSpec& o, std::string& value, std::string& error) {
    const std::string key = "--" + o.name;
    const std::string expected = o.valueName.empty() ? std::string() : " (" + o.valueName + ")";
    switch (o.kind) {
        case ValueKind::Flag:
            return true;
        case ValueKind::Number:
        case ValueKind::Integer: {
            double v = 0.0;
            const bool isNumber = (o.kind == ValueKind::Integer) ? parseInteger(value, v) : parseNumber(value, v);
            if (!isNumber) {
                error = key + ": '" + value + "' is not " + (o.kind == ValueKind::Integer ? "a whole number" : "a number") + expected;
                return false;
            }
            if (hasRange(o) && (v < o.min || v > o.max)) {
                error = key + ": " + value + " is outside the allowed range " + rangeText(o) + expected;
                return false;
            }
            return true;
        }
        case ValueKind::Pair:
        case ValueKind::Triple: {
            std::vector<double> parts;
            const size_t count = (o.kind == ValueKind::Pair) ? 2 : 3;
            if (!parseNumberList(value, count, parts)) {
                error = key + ": '" + value + "' must be " + (count == 2 ? "two" : "three") + " numbers with commas and no spaces" + expected;
                return false;
            }
            return true;
        }
        case ValueKind::Choice: {
            const std::string wanted = lowerText(value);
            for (const std::string& c : o.choices) {
                if (lowerText(c) == wanted) { value = c; return true; }
            }
            double index = 0.0; // номер у списку, з нуля: --algo 4
            if (parseInteger(value, index) && index >= 0.0 && index < static_cast<double>(o.choices.size())) {
                value = o.choices[static_cast<size_t>(index)];
                return true;
            }
            error = key + ": unknown value '" + value + "'.";
            const std::string near = closestName(value, o.choices);
            if (!near.empty()) error += " Did you mean " + near + "?";
            error += " Allowed: " + joinNames(o.choices) + ".";
            return false;
        }
        case ValueKind::Text:
            if (value.empty()) {
                error = key + " needs a value" + expected;
                return false;
            }
            return true;
    }
    return true;
}

inline bool isHelpWord(const std::string& token) {
    return token == "--help" || token == "-h" || token == "help" || token == "/?" || token == "-?";
}

// Розбір аргументів одного режиму (tokens - усе після назви режиму)
inline Parsed parse(const ModeSpec& mode, const std::vector<std::string>& tokens) {
    Parsed result;
    size_t nextPositional = 0;

    auto unknownOption = [&](const std::string& written, const std::string& name) {
        result.error = "Unknown option " + written + " for " + mode.name + ".";
        const std::string near = closestName(name, mode.optionNames());
        if (!near.empty()) result.error += " Did you mean --" + near + "?";
    };

    for (size_t i = 0; i < tokens.size() && result.ok(); ++i) {
        const std::string& token = tokens[i];
        if (isHelpWord(token)) {
            result.helpAsked = true;
            continue;
        }

        const OptionSpec* spec = nullptr;
        std::string value;
        bool hasValue = false;
        const size_t eq = token.find('=');

        if (token.rfind("--", 0) == 0) {
            // --name, --name value, --name=value
            const std::string name = normalizeName(token.substr(0, eq));
            spec = mode.find(name);
            if (!spec) {
                unknownOption(token.substr(0, eq), name);
                break;
            }
            if (eq != std::string::npos) {
                value = token.substr(eq + 1);
                hasValue = true;
            }
        } else if (eq != std::string::npos && eq > 0 && mode.find(normalizeName(token.substr(0, eq)))) {
            // name=value, лише якщо name - ключ режиму (інакше це може бути файл з = у назві)
            spec = mode.find(normalizeName(token.substr(0, eq)));
            value = token.substr(eq + 1);
            hasValue = true;
        } else {
            double asNumber = 0.0;
            if (token.size() > 1 && token[0] == '-' && !parseNumber(token, asNumber)) {
                unknownOption(token, normalizeName(token)); // "-x": схоже на ключ, але таких немає
                break;
            }
            // значення без назви: наступний вільний позиційний ключ
            while (nextPositional < mode.positionals.size() && result.has(mode.positionals[nextPositional])) ++nextPositional;
            if (nextPositional >= mode.positionals.size()) {
                result.error = "Unexpected argument '" + token + "'.";
                const std::string name = normalizeName(token);
                const std::string near = mode.find(name) ? name : closestName(name, mode.optionNames());
                if (!near.empty()) result.error += " Did you mean --" + near + "?";
                break;
            }
            spec = mode.find(mode.positionals[nextPositional]);
            value = token;
            hasValue = true;
        }
        if (!spec) break; // опис режиму неповний (позиційний ключ без рядка в таблиці)

        if (spec->kind == ValueKind::Flag) {
            if (hasValue) {
                // lidar=1 / lidar=0: прапорець можна вимкнути явно
                const std::string v = lowerText(value);
                if (v == "0" || v == "false" || v == "no" || v == "off") continue;
                if (!(v == "1" || v == "true" || v == "yes" || v == "on")) {
                    result.error = "--" + spec->name + " is a switch and takes no value.";
                    break;
                }
            }
            result.args.push_back({ spec->name, "" });
            continue;
        }

        if (!hasValue) {
            // значення - наступний аргумент, від'ємне число ("-90") теж значення, інший ключ - ні
            const bool nextIsOption = (i + 1 < tokens.size()) && tokens[i + 1].rfind("--", 0) == 0;
            if (i + 1 >= tokens.size() || nextIsOption) {
                result.error = "--" + spec->name + " needs a value" + (spec->valueName.empty() ? "" : " (" + spec->valueName + ")") + ".";
                break;
            }
            value = tokens[++i];
        }
        if (!checkValue(*spec, value, result.error)) break;
        result.args.push_back({ spec->name, value });
    }

    // обов'язкові ключі (для довідки їх не вимагаємо)
    if (result.ok() && !result.helpAsked) {
        for (size_t k = 0; k < mode.required && k < mode.positionals.size(); ++k) {
            if (result.has(mode.positionals[k])) continue;
            const OptionSpec* spec = mode.find(mode.positionals[k]);
            result.error = mode.name + " needs <" + mode.positionals[k] + ">" + (spec ? ": " + spec->help : std::string());
            result.missingRequired = true;
            break;
        }
    }
    return result;
}

// ---------- довідка ----------

// Ліва колонка рядка довідки: "--cell <px>", "--lidar"
inline std::string optionSignature(const OptionSpec& o) {
    std::string s = "--" + o.name;
    if (o.kind != ValueKind::Flag) s += " <" + (o.valueName.empty() ? std::string("value") : o.valueName) + ">";
    return s;
}

// Рядок Usage: "RobotSimulation.exe benchmark <map> [<out>] [options]"
inline std::string usageLine(const ModeSpec& mode, const std::string& exe) {
    std::string line = exe + " " + mode.name;
    for (size_t i = 0; i < mode.positionals.size(); ++i) {
        line += (i < mode.required) ? " <" + mode.positionals[i] + ">" : " [<" + mode.positionals[i] + ">]";
    }
    return line + " [options]";
}

// Довідка режиму: приклади, Usage, ключі за групами
// full = false - коротка форма (приклади й Usage) для повідомлення про помилку
inline std::string modeHelp(const ModeSpec& mode, const std::string& exe, bool full = true) {
    std::string out = mode.name + " - " + mode.summary + "\n";
    if (!mode.examples.empty()) {
        out += "\nExamples:\n";
        for (const std::string& e : mode.examples) out += "  " + exe + " " + e + "\n";
    }
    out += "\nUsage:\n  " + usageLine(mode, exe) + "\n";
    if (!full) {
        out += "\nAll options: " + exe + " help " + mode.name + "\n";
        return out;
    }

    size_t width = 0; // ширина лівої колонки за найдовшим ключем
    for (const OptionGroup& g : mode.groups) {
        for (const OptionSpec& o : g.options) width = std::max(width, optionSignature(o).size());
    }
    for (const OptionGroup& g : mode.groups) {
        out += "\n" + g.title + ":\n";
        for (const OptionSpec& o : g.options) {
            const std::string sig = optionSignature(o);
            out += "  " + sig + std::string(width - sig.size() + 2, ' ') + o.help;
            if ((o.kind == ValueKind::Number || o.kind == ValueKind::Integer) && hasRange(o)) out += " [" + rangeText(o) + "]";
            out += "\n";
            if (o.kind == ValueKind::Choice) {
                out += "  " + std::string(width + 2, ' ') + "one of: " + joinNames(o.choices) + "\n";
            }
        }
    }
    out += "\nAn option may be written as --name value, --name=value or name=value.\n";
    for (const std::string& n : mode.notes) out += n + "\n";
    return out;
}

// ---------- файли за короткою назвою ----------

// Де шукати файл по черзі: як написано, з ".json", у теці режиму, там само з ".json"
// "open" знаходить maps/open.json
inline std::vector<std::string> fileCandidates(const std::string& written, const std::string& folder) {
    std::vector<std::string> list{ written };
    const bool hasJson = written.size() > 5 && lowerText(written.substr(written.size() - 5)) == ".json";
    if (!hasJson) list.push_back(written + ".json");
    if (!folder.empty()) {
        list.push_back(folder + "/" + written);
        if (!hasJson) list.push_back(folder + "/" + written + ".json");
    }
    return list;
}

// Повідомлення про незнайдений файл: схожа назва і список теки (stems - назви без .json)
inline std::string missingFileMessage(const std::string& what, const std::string& written, const std::string& folder,
                                      const std::vector<std::string>& stems) {
    std::string msg = what + " '" + written + "' not found.";
    std::string stem = written; // для порівняння: назва без теки і без .json
    const size_t slash = stem.find_last_of("/\\");
    if (slash != std::string::npos) stem = stem.substr(slash + 1);
    if (stem.size() > 5 && lowerText(stem.substr(stem.size() - 5)) == ".json") stem = stem.substr(0, stem.size() - 5);
    const std::string near = closestName(stem, stems);
    if (!near.empty()) msg += " Did you mean " + near + "?";
    if (stems.empty()) msg += " The folder " + folder + "/ has no .json files.";
    else msg += " Found in " + folder + "/: " + joinNames(stems) + ".";
    return msg;
}

} // namespace CliArgs
