# ROADEF/EURO 2018 Cutting Optimization Solver

C++ heuristic solver for the **ROADEF/EURO 2018 Cutting Optimization Challenge** proposed by Saint-Gobain.

The solver constructs feasible guillotine cutting patterns for defective glass plates while respecting item order, defect, cutting, and waste constraints. The project contains several heuristic approaches for item selection, rotation, placement, and lookahead evaluation.

## Solver Architecture

The solver is structured into classes across the following files:

* **`cutter.h` / `cutter.cpp`** — Contain the cutting algorithms and define three classes:
  * `Cutter`: Implements the basic cutting algorithm.
  * `PlacementGenerator`: Generates the possible placements used by the placement lookahead algorithms.
  * `PLCutter`: Evaluates these placements and chooses one of them.
* **`cut_geometry.cpp`** — Contains the functions that check whether cuts and item placements satisfy the geometric constraints of the problem.
* **`platefiller.h` / `platefiller.cpp`** — Contain the `PlateFiller` class, which selects items, handles the different item orderings, and implements the basic, placement lookahead, and order lookahead filling methods.
* **`solve.h` / `solve.cpp`** — Contain the `Solver` class, which manages the plates, runs the different filling methods, and selects the best result.
* **`data.h`** — Contains the main data structures.
* **`parser.h` / `parser.cpp`** — Handle reading the input and writing the solution.
* **`statistics.h` / `statistics.cpp`** — Responsible for generating the statistics.
* **`fillertypes.h` / `fillertypes.cpp`** — Define the different filling methods and orderings.

## Building

Compile the solver (including the parallel C++20 implementation and `main.cpp`) from the project root:

```bash
g++ -std=c++20 *.cpp -ltbb -pthread -o a.out
```

---

## Expected Inputs & Output Directories

Before running `./a.out`, make sure the working directory contains:

* **Batch file:** `dataset_<TYPE>/<DATASET>_batch.csv` (where `<TYPE>` is the first character of `<dataset>`, e.g., `A`, `B`, or `X`).
* **Defects/bins file (for solver runs):** `dataset_<TYPE>/<DATASET>_defects.csv`.
* **Solution output directory:** `Solution/` (the program writes `Solution/<DATASET>_solution.csv`).
* **Statistics output path:** Any file path you pass for statistics output (create its parent directory first if it does not already exist).

---

## Running

### Standard solver run

```bash
./a.out <dataset> <solver_type> <ordering> <statistics_output_path>
```

* **`<dataset>`** — `A`, `B`, or `X` followed by an ID (e.g., `A1`).
* **`<solver_type>`** — One of:
  * `F` — No rotation (`FillMethod::NoRotation`)
  * `R` — Rotation (`FillMethod::Rotation`)
  * `PL` — Placement lookahead (`FillMethod::PlacementLookahead`)
  * `PL2` — Second placement lookahead (`FillMethod::PlacementLookahead2`)
  * `OL` — Order lookahead (`FillMethod::OrderLookahead`)
* **`<ordering>`** — One of:
  * `NO` — No ordering
  * `DA` — Area ordering
  * `WH` — Width-height ordering
  * `HW` — Height-width ordering
  * `ALL` — Runs `NO`, `DA`, `HW`, `WH`, plus `AreaOrder` with `OrderLookahead`
* **`<statistics_output_path>`** — Output path for the generated statistics file.

Example:

```bash
mkdir -p Solution stats
./a.out A1 PL2 ALL stats/A1_stats.csv
```

### Plates number lower bound (`PNLB`)

`PNLB` takes **3 arguments** (4 total with `<dataset>`), reads only `<DATASET>_batch.csv`, and skips `<DATASET>_defects.csv` and `Solution/<DATASET>_solution.csv`:

```bash
./a.out <dataset> PNLB <statistics_output_path>
```

Example:

```bash
mkdir -p stats
./a.out A1 PNLB stats/A1_pnlb.csv
```

