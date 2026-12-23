# -*- coding: utf-8 -*-
"""Зведені таблиці дослідження: results/*.csv -> results/summary.md.

Запуск з кореня репозиторію:  python tools/make_summary.py
Потрібен лише стандартний Python (без сторонніх бібліотек).
CSV створює tools/run_research.sh (ключі --benchmark і --drive-benchmark програми).
Кожне число таблиці це середнє, медіана або крайнє значення стовпця CSV.
"""
import csv
import os
import statistics
import sys

RESULTS = "results"
ALGORITHMS = ["AStarEuclid", "AStarOctile", "Dijkstra", "GreedyBestFirst", "ThetaStar"]
MAPS = ["open", "cluttered", "maze"]


def read_csv(name):
    path = os.path.join(RESULTS, name)
    if not os.path.exists(path):
        return None
    with open(path, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def mean(values):
    return statistics.fmean(values) if values else 0.0


def table(header, rows):
    """Таблиця Markdown: перший стовпець ліворуч, решта праворуч."""
    lines = ["| " + " | ".join(header) + " |",
             "|" + "|".join([":---"] + ["---:"] * (len(header) - 1)) + "|"]
    for row in rows:
        lines.append("| " + " | ".join(str(c) for c in row) + " |")
    return "\n".join(lines) + "\n"


def search_rows(rows):
    """--benchmark: по рядку на алгоритм (середні по парах, де шлях знайдено)."""
    pairs = sorted({r["pair"] for r in rows}, key=int)
    best = {}  # найкоротший шлях пари серед усіх алгоритмів
    for r in rows:
        if r["found"] == "1":
            length = float(r["length_px"])
            best[r["pair"]] = min(best.get(r["pair"], length), length)
    out = []
    for algo in ALGORITHMS:
        mine = [r for r in rows if r["algorithm"] == algo and r["found"] == "1"]
        if not mine and not any(r["algorithm"] == algo for r in rows):
            continue
        times = [float(r["time_ms"]) for r in mine]
        out.append([
            algo,
            "%d/%d" % (len(mine), len(pairs)),
            "%.4f" % mean(times),
            "%.4f" % (statistics.median(times) if times else 0.0),
            "%.1f" % mean([float(r["expanded"]) for r in mine]),
            "%.1f" % mean([float(r["length_px"]) for r in mine]),
            "%.2f" % mean([100.0 * float(r["length_px"]) / best[r["pair"]] for r in mine]),
            "%.1f" % mean([float(r["points"]) for r in mine]),
            "%.1f" % mean([float(r["turn_deg"]) for r in mine]),
        ])
    return out, len(pairs)


SEARCH_HEADER = ["Алгоритм", "Знайдено", "Час, мс (середній)", "Час, мс (медіана)", "Розкрито клітинок",
                 "Довжина, px", "До найкоротшого, %", "Точок", "Повороти, °"]


def drive_rows(rows, label_of=lambda algo: algo):
    """--drive-benchmark: по рядку на алгоритм. Середні — по парах, які доїхали всі алгоритми файлу."""
    algos = [a for a in ALGORITHMS if any(r["algorithm"] == a for r in rows)]
    pairs = sorted({r["pair"] for r in rows}, key=int)
    arrived_all = {p for p in pairs
                   if all(r["arrived"] == "1" for r in rows if r["pair"] == p)}
    out = []
    for algo in algos:
        mine = [r for r in rows if r["algorithm"] == algo]
        common = [r for r in mine if r["pair"] in arrived_all]
        out.append([
            label_of(algo),
            "%d/%d" % (sum(r["arrived"] == "1" for r in mine), len(mine)),
            sum(int(r["contacts"]) for r in mine),
            sum(int(r["contacts"]) > 0 for r in mine),
            "%.2f" % mean([float(r["time_s"]) for r in common]),
            "%.1f" % mean([float(r["driven_px"]) for r in common]),
            "%.1f" % mean([float(r["planned_px"]) for r in common]),
            "%.1f" % mean([float(r["avg_speed"]) for r in common]),
            "%.2f" % mean([float(r["cte_rms_px"]) for r in common]),
            "%.2f" % max([float(r["cte_max_px"]) for r in mine], default=0.0),
            "%.2f" % min([float(r["min_clearance_px"]) for r in mine], default=0.0),
        ])
    return out, len(pairs), len(arrived_all)


DRIVE_HEADER = ["Доїхав", "Дотиків", "Проїздів із дотиком", "Час, с", "Проїхано, px", "Заплановано, px",
                "Швидкість, px/с", "Відхилення RMS, px", "Відхилення max, px", "Мін. зазор, px"]


def main():
    out = []
    out.append("# Зведені результати експериментів\n")
    out.append("Файл створено скриптом `tools/make_summary.py` з CSV у цій папці. "
               "CSV створює `tools/run_research.sh`. Опис експериментів і висновки — у `RESEARCH.md`.\n\n")
    out.append("Час пошуку (мс) залежить від комп'ютера і збірки; решта чисел відтворюється точно "
               "(однакові карта і seed дають однакові пари «старт — ціль»).\n\n")

    # ---------- Експеримент 1 ----------
    out.append("\n## Експеримент 1. Пошук шляху: п'ять алгоритмів на однакових парах\n")
    out.append("Клітинка 20 px, запас безпеки 4 px, 200 випадкових пар на карту, seed 42. "
               "Час — медіана з 5 повторів кожного пошуку. Файли: `bench_<карта>.csv`.\n\n")
    for name in MAPS:
        rows = read_csv("bench_%s.csv" % name)
        if rows is None:
            continue
        body, pairs = search_rows(rows)
        out.append("\n**Карта `%s`** (%d пар)\n\n" % (name, pairs))
        out.append(table(SEARCH_HEADER, body))

    # ---------- Експеримент 2 ----------
    out.append("\n## Експеримент 2. Розмір клітинки сітки\n")
    out.append("Карта `cluttered`, 200 пар, seed 42. Файли: `bench_cell_<розмір>.csv`. "
               "Пари для кожного розміру клітинки свої (вільні клітинки різні), тому порівнюються середні.\n\n")
    for algo in ALGORITHMS:
        body = []
        for cell in [10, 15, 20, 30]:
            rows = read_csv("bench_cell_%d.csv" % cell)
            if rows is None:
                continue
            alg_rows, pairs = search_rows(rows)
            for r in alg_rows:
                if r[0] == algo:
                    body.append(["%d px" % cell] + r[1:])
        if body:
            out.append("\n**%s**\n\n" % algo)
            out.append(table(["Клітинка"] + SEARCH_HEADER[1:], body))

    # ---------- Експеримент 3 ----------
    out.append("\n## Експеримент 3. Проїзд шляхів кожного алгоритму роботом\n")
    out.append("Фізика + автопілот (look-ahead 40 px, решта — типовий профіль), 100 пар на карту, seed 42, клітинка 20 px, "
               "запас 4 px. Файли: `drive_<карта>.csv`. Середні (час, шлях, швидкість, відхилення RMS) — по парах, "
               "які доїхали всі алгоритми; дотики, найбільше відхилення і найменший зазор — по всіх проїздах.\n\n")
    for name in MAPS:
        rows = read_csv("drive_%s.csv" % name)
        if rows is None:
            continue
        body, pairs, common = drive_rows(rows)
        out.append("\n**Карта `%s`** (%d пар, з них %d доїхали всі алгоритми)\n\n" % (name, pairs, common))
        out.append(table(["Алгоритм"] + DRIVE_HEADER, body))

    # ---------- Експеримент 4 ----------
    out.append("\n## Експеримент 4. Theta*: пряма видимість без запасу і з запасом в одну клітинку\n")
    out.append("200 пар на карту, seed 42, look-ahead 40 px. Файли: `drive_los0_<карта>.csv` (класичний Theta*: "
               "вільні лише клітинки самого відрізка) і `drive_los1_<карта>.csv` (вільні ще й сусіди — типове значення). "
               "Для порівняння в тих самих файлах є A* (Euclidean): на нього запас не впливає.\n\n")
    body = []
    for name in MAPS:
        for los in [0, 1]:
            rows = read_csv("drive_los%d_%s.csv" % (los, name))
            if rows is None:
                continue
            label = lambda algo, n=name, l=los: "%s / %s%s" % (n, algo, "" if algo != "ThetaStar" else " (запас %d)" % l)
            part, pairs, common = drive_rows(rows, label)
            for r in part:
                # A* однаковий в обох файлах: показуємо його один раз
                if "AStarEuclid" in r[0] and los == 1:
                    continue
                body.append(r)
    if body:
        out.append("\n" + table(["Карта / алгоритм"] + DRIVE_HEADER, body))

    # ---------- Експеримент 5 ----------
    out.append("\n## Експеримент 5. Відстань look-ahead автопілота\n")
    out.append("A* (Euclidean), 100 пар, seed 42. Файли: `drive_lookahead_<карта>_L<відстань>.csv`. "
               "Тут в одному файлі один алгоритм, тому середні — по всіх проїздах, що дійшли до цілі.\n\n")
    for name in ["cluttered", "maze"]:
        body = []
        for look in [20, 40, 60, 80, 100]:
            rows = read_csv("drive_lookahead_%s_L%d.csv" % (name, look))
            if rows is None:
                continue
            part, pairs, common = drive_rows(rows, lambda algo, l=look: "%d px" % l)
            body.extend(part)
        if body:
            out.append("\n**Карта `%s`**\n\n" % name)
            out.append(table(["Look-ahead"] + DRIVE_HEADER, body))

    path = os.path.join(RESULTS, "summary.md")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("".join(out))
    print("written", path)


if __name__ == "__main__":
    sys.exit(main())
