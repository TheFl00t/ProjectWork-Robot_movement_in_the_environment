#pragma once

#include <cctype>
#include <string>

// Природний порядок: цифри в тексті порівнюються як числа, "pair 2" < "pair 10"
// літери без урахування регістру, рівні рядки вирішує звичайне порівняння
inline bool naturalTextLess(const std::string& a, const std::string& b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[j]);
        if (std::isdigit(ca) && std::isdigit(cb)) {
            // нулі попереду пропускаємо, довша група цифр = більше число
            // однакової довжини - цифра за цифрою
            while (i < a.size() && a[i] == '0') ++i;
            while (j < b.size() && b[j] == '0') ++j;
            size_t ia = i, jb = j;
            while (ia < a.size() && std::isdigit(static_cast<unsigned char>(a[ia]))) ++ia;
            while (jb < b.size() && std::isdigit(static_cast<unsigned char>(b[jb]))) ++jb;
            const size_t lenA = ia - i, lenB = jb - j;
            if (lenA != lenB) return lenA < lenB;
            for (size_t k = 0; k < lenA; ++k) {
                if (a[i + k] != b[j + k]) return a[i + k] < b[j + k];
            }
            i = ia;
            j = jb;
            continue;
        }
        const int la = std::tolower(ca), lb = std::tolower(cb);
        if (la != lb) return la < lb;
        ++i;
        ++j;
    }
    if ((a.size() - i) != (b.size() - j)) return (a.size() - i) < (b.size() - j); // коротший рядок перший
    return a < b;
}
