# Glass Cutting Optimization — Hamza
## Complete C++17 source project for Visual Studio Code (Windows)

This is the consolidated project for the four methods and original ROADEF/EURO
2018 dataset inputs. It contains the same solver algorithms and 275 official-checker-approved
cutting patterns as the prior packages. The solver files have been reformatted
with concise comments explaining the cutting rules and important search decisions.
Executable C++ tokens are unchanged; the official checker is unmodified.

### 1. Install once
- Visual Studio Code (recommended C/C++ extension).
- MinGW-w64 GCC (g++ with C++17 support), e.g. MSYS2 UCRT64; add the compiler's
  bin directory to the Windows PATH and restart VS Code.
- Python 3.8 or newer; add Python to PATH. No additional Python packages are needed.

Open a Windows PowerShell or VS Code terminal and check:
    g++ --version
    python --version

Extract the entire ZIP into a folder, e.g. C:\Glass_Cutting_Hamza. Do not execute
the project directly from inside a compressed ZIP.

### 2. Run the project
This source-only package excludes Windows batch scripts and precompiled
executables. In VS Code, choose File > Open Folder and select the extracted
Glass_Cutting_Hamza folder. Open Terminal > New Terminal. Run these commands
from the project root (where project.py is located):

    python project.py build
    python project.py verify
    python project.py list

Build compiles all 15 independent C++ solver files plus the official checker.
Verify checks all 275 saved cutting patterns using the original official
checker and compares their plate counts and residuals with the saved statistics.
It does not rerun or overwrite the archived optimization outputs.

For the interactive menu, use:

    python project.py menu

Alternatively, use Terminal > Run Task in VS Code and select one of the
Glass Cutting tasks. If Windows uses the Python launcher instead of python,
replace python with py -3 in the terminal commands.

### 3. Run a new optimization

Basic greedy solver for A1:

    python project.py run --stage m1-a-basic --instance A1

Full multi-start solver for Dataset A (all 20 instances; 200 attempts each):

    python project.py run --stage m1-a-multistart --instance all

A short test of the multi-item solver for A1 (5 attempts rather than the
recorded full 200):

    python project.py run --stage m2-a-multi-item --instance A1 --attempts 5

GRASP on B1 (the archived correct warm start is loaded automatically):

    python project.py run --stage m3-b-grasp --instance B1

Adaptive simulated annealing on all Dataset B instances:

    python project.py run --stage m4-b-annealing --instance all

Beam search reproductions (the recorded seeds, widths and attempt counts):

    python project.py run --stage m4-a-beam --instance A13
    python project.py run --stage m4-x-beam --instance X8

Each run creates a new timestamped folder under runs/, including the candidate
cutting trees, selected checker-valid solution CSVs, official checker logs and
results.csv. Where a previous baseline was used, the launcher selects the
checker-valid solution with fewer plates, then larger residual width. If a
candidate is rejected but a valid baseline exists, the selected_source field
explicitly records that the baseline was retained. The official checker verifies
feasibility, not global optimality.

Running a new optimization is time-consuming on larger instances. Start with one
instance and a small attempt count. The recorded defaults use the attempt counts
from the historical experiment. Different compilers, versions or settings can
produce different results; the archived output/ folder preserves the exact
previously checked solutions. New results must be checked and compared, not
assumed to match simply because the source compiles.

### 4. Experiment IDs

| ID | Dataset | Method | Recorded attempts | Archived plates |
|---|---|---|---:|---:|
| m1-a-basic | A | Basic greedy | 1 | 134 |
| m1-a-multistart | A | Randomized multi-start | 200 | 111 |
| m1-b-initial | B | Initial multi-start | 200 | 288 |
| m1-b-defect | B | Defect-aware multi-start | 200 | 275 |
| m2-a-multi-item | A | Equal-height multi-item | 200 | 104 |
| m2-b-equal-height | B | Equal-height multi-item | 200 | 275 |
| m2-b-hybrid | B | Hybrid fourth-stage | 80 | 274 |
| m3-b-reconstruct | B | Suffix reconstruction | 100 | 272 |
| m3-b-density | B | Density reconstruction | 30 | 267 |
| m3-b-grasp | B | GRASP (final phase) | 40 | 265 |
| m3-x-density | X | Density cold start | 30 | 214 |
| m3-x-grasp | X | GRASP warm start | 40 | 213 |
| m4-b-lookahead | B | Two-strip lookahead (final phase) | 60 | 265 |
| m4-b-annealing | B | Simulated annealing (final phase) | 60 | 263 |
| m4-x-annealing | X | Simulated annealing | 60 | 213 |
| m4-a-beam | A | Reconstructed beam search, target A13 | 10 | 103 |
| m4-x-beam | X | Reconstructed beam search, target X8 | 20 | 212 |

Earlier C++ phases are included and runnable as:
m3-b-grasp-phase1 (30 attempts), m4-b-lookahead-phase1 (12 attempts),
m4-b-lookahead-phase2 (40 attempts), m4-b-annealing-phase1 (30 attempts).
The final-phase commands use the actual available archived preceding phase
portfolios. To replay phase 2 of lookahead, first run phase 1 and pass its
selected folder to phase 2, because the exact earlier phase-1 cutting files
were not retained:

    python project.py run --stage m4-b-lookahead-phase1 --instance all
    python project.py run --stage m4-b-lookahead-phase2 --instance all --warm-start "runs/<phase1-run-folder>/selected"

Replace the placeholder with the actual selected folder printed by the first
run. The final lookahead phase has its required original archived phase-2
baseline ready to run directly. For a single instance, run both earlier phases
with the same instance and pass the first run's selected folder.

For the reconstructed beam search, only the previously improved target instance
(A13 or X8) is reoptimized; when --instance all is used, the other instances
are retained from the preceding warm-start portfolio and checked. This mirrors
the reproduction used to reach the reported final totals. The original beam
source and original A13/X8 cutting geometries were not recoverable; the included
reconstructed C++ generated valid solutions with the same reported counts.

### 5. Folder structure

    Glass_Cutting_Hamza/
      methods/       # 15 C++17 solver files grouped by method
      input/         # Dataset_A, Dataset_B, Dataset_X, batch + defects + global_param
      warm_start/    # prior cutting patterns for warm start / baseline selection
      output/        # 275 archived checker-valid solution CSVs (do not overwrite)
      checker/       # original official checker C++ source and headers
      statistics/    # archived summaries and checker logs
      experiments.json
      project.py     # compile/run/check launcher
      .vscode/       # VS Code tasks (optional)
      build/         # created when compiling, not shipped as executables
      runs/          # created when running/checking, never writes to output/

Each method folder inside output/ has Dataset_A, Dataset_B or Dataset_X and a
stage folder containing the real checker-format *_solution.csv files.
The final archives are:
- output/04_Lookahead_Adaptive_Beam/Dataset_A/Beam_recreated/
- output/04_Lookahead_Adaptive_Beam/Dataset_B/Simulated_annealing/
- output/04_Lookahead_Adaptive_Beam/Dataset_X/Beam_recreated/

All inputs are the original files from the previous archive, including the
shared global parameters for Dataset X. Inputs and warm starts are supplied
automatically by project.py according to experiments.json.

### 6. Final archived results

| Dataset | Instances | Lower bound | Plates | Official checker |
|---|---:|---:|---:|---:|
| A | 20 | 92 | 103 | 20/20 |
| B | 15 | 230 | 263 | 15/15 |
| X | 15 | 186 | 212 | 15/15 |
| Total | 50 | 508 | 578 | 50/50 |

The archived results match the report's counts. The lower bound is area-based,
not a proof of optimality. The official checker and project were tested with GCC
on Linux; Windows execution uses the same cross-platform Python launcher,
but has not been independently tested on Windows.

### 7. Source cleanup checks

All 15 formatted solver files compiled successfully. The official checker
accepted all 275 archived solutions again, with unchanged plate counts and
residual widths. The 22 replay tests matched the preceding results and selected
cutting CSVs. See statistics/source_cleanup.csv and cleanup_smoke_tests.csv.
