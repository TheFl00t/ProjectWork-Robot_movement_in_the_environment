#!/usr/bin/env bash
# Усі експерименти з RESEARCH.md. Запуск з кореня репозиторію (Git Bash):
#   bash tools/run_research.sh [шлях до robotsim.exe]
# Типово береться оптимізована збірка build_release, бо час пошуку міряємо на ній:
#   cmake -S . -B build_release -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build_release -j
# Результати: results/*.csv і results/*_summary.txt, зведені таблиці будує tools/make_summary.py.
# Усі числа, крім часу пошуку (мс), повторюються точно: пари старт - ціль залежать лише від карти та seed.
set -e

EXE="${1:-build_release/robotsim.exe}"
if [ ! -f "$EXE" ]; then
    echo "Executable not found: $EXE" >&2
    exit 1
fi
# якщо програма не запускається, зупиняємось одразу, а не після кожного експерименту
start_code=0
"$EXE" --help > /dev/null 2>&1 || start_code=$?
if [ "$start_code" -ne 0 ]; then
    echo "Cannot start $EXE (exit code $start_code)." >&2
    exit 1
fi
OUT=results
SEED=42
mkdir -p "$OUT"

MAPS="maps/open maps/cluttered maps/maze"

echo "== Experiment 1: path search, 5 algorithms, 200 pairs per map, cell 20 px =="
for m in $MAPS; do
    name=$(basename "$m")
    "$EXE" --benchmark "$m.json" "$OUT/bench_$name.csv" pairs=200 seed=$SEED cell=20 repeats=5 > /dev/null
done

echo "== Experiment 2: cell size 10 / 15 / 20 / 30 px (map cluttered, 200 pairs) =="
for cell in 10 15 20 30; do
    "$EXE" --benchmark maps/cluttered.json "$OUT/bench_cell_$cell.csv" pairs=200 seed=$SEED cell=$cell repeats=5 > /dev/null
done

echo "== Experiment 3: the robot drives the paths of every algorithm (100 pairs per map) =="
for m in $MAPS; do
    name=$(basename "$m")
    "$EXE" --drive-benchmark "$m.json" "$OUT/drive_$name.csv" pairs=100 seed=$SEED lookahead=40 > /dev/null
done

echo "== Experiment 4: Theta* line of sight without / with the one-cell margin (200 pairs per map) =="
for m in $MAPS; do
    name=$(basename "$m")
    for los in 0 1; do
        "$EXE" --drive-benchmark "$m.json" "$OUT/drive_los${los}_$name.csv" pairs=200 seed=$SEED lookahead=40 \
            los_margin=$los algo=AStarEuclid algo=ThetaStar > /dev/null
    done
done

echo "== Experiment 5: look-ahead distance of the autopilot 20 ... 100 px (A* Euclidean, 100 pairs, maps cluttered and maze) =="
for m in maps/cluttered maps/maze; do
    name=$(basename "$m")
    for L in 20 40 60 80 100; do
        "$EXE" --drive-benchmark "$m.json" "$OUT/drive_lookahead_${name}_L$L.csv" pairs=100 seed=$SEED lookahead=$L \
            algo=AStarEuclid > /dev/null
    done
done

echo "Done. Summaries: $OUT/*_summary.txt"
