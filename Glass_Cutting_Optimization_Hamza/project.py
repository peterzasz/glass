"""Glass Cutting Project: compile, run and verify the archived C++17 experiments.
Requires Python 3.8+ and a C++17 g++ compiler. The original C++ solvers and
archived output trees are not modified by this launcher.
"""
import argparse
import collections
import concurrent.futures
import csv
import datetime
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
EXPERIMENTS = json.loads((ROOT / 'experiments.json').read_text(encoding='utf-8'))
EXE = '.exe' if os.name == 'nt' else ''
BUILD = ROOT / 'build'
RUNS = ROOT / 'runs'
CXX = os.environ.get('CXX', 'g++')


def require_compiler():
    if not shutil.which(CXX):
        raise RuntimeError(f'{CXX} is not on PATH. Install MinGW-w64 GCC and add it to PATH (see README.md).')


def write_rows(path, rows):
    path.parent.mkdir(parents=True, exist_ok=True)
    if rows:
        with path.open('w', newline='', encoding='utf-8') as f:
            w = csv.DictWriter(f, fieldnames=list(rows[0]))
            w.writeheader()
            w.writerows(rows)


def session(label):
    RUNS.mkdir(exist_ok=True)
    return Path(tempfile.mkdtemp(prefix=datetime.datetime.now().strftime('%Y%m%d_%H%M%S_') + label + '_', dir=RUNS))


def compile_solver(source, optimization, force=False):
    require_compiler()
    source = ROOT / source
    relative = source.relative_to(ROOT / 'methods')
    exe = (BUILD / 'methods' / relative).with_suffix(EXE) if EXE else (BUILD / 'methods' / relative).with_suffix('')
    exe.parent.mkdir(parents=True, exist_ok=True)
    if force or not exe.is_file() or source.stat().st_mtime > exe.stat().st_mtime:
        subprocess.run([CXX, '-std=c++17', optimization, str(source), '-o', str(exe)], check=True)
    return exe


def compile_checker(force=False):
    require_compiler()
    src = ROOT / 'checker'
    files = sorted((src / 'src').glob('*.cpp'))
    deps = files + sorted((src / 'include').glob('*.h'))
    exe = BUILD / ('checker' + EXE)
    BUILD.mkdir(exist_ok=True)
    if force or not exe.is_file() or any(p.stat().st_mtime > exe.stat().st_mtime for p in deps):
        subprocess.run([CXX, '-std=c++17', '-O2', '-I' + str(src / 'include'), *map(str, files), '-o', str(exe)], check=True)
    return exe


def build_all(force=False):
    sources = {}
    for exp in EXPERIMENTS.values():
        sources[exp['source']] = exp['optimization']
    assert len(sources) == 15
    with concurrent.futures.ThreadPoolExecutor(max_workers=min(4, os.cpu_count() or 1)) as workers:
        jobs = {workers.submit(compile_solver, src, opt, force): src for src, opt in sources.items()}
        for job in concurrent.futures.as_completed(jobs):
            job.result()
            print('Compiled:', jobs[job], flush=True)
    print('Official checker:', compile_checker(force), flush=True)


def check_solution(checker, ds, instance, sol, logdir):
    """Run the actual supplied checker in an isolated work directory."""
    logdir.mkdir(parents=True, exist_ok=True)
    inp = ROOT / 'input' / ('Dataset_' + ds)
    if not sol.is_file():
        return dict(valid=False, plates=None, residual=None, error=f'Missing {sol.name}')
    with tempfile.TemporaryDirectory(prefix='checker_') as t:
        temp = Path(t)
        ins = temp / 'instances_checker'
        logs = temp / 'logs'
        ins.mkdir(); logs.mkdir()
        for filename in ['global_param.csv', instance + '_batch.csv', instance + '_defects.csv']:
            shutil.copyfile(inp / filename, ins / filename)
        shutil.copyfile(sol, ins / (instance + '_solution.csv'))
        proc = subprocess.run([str(checker), instance, '0'], cwd=temp, capture_output=True, text=True, errors='replace')
        (logdir / 'checker_console.txt').write_text(proc.stdout + '\n' + proc.stderr, encoding='utf-8')
        for p in logs.iterdir():
            if p.is_file():
                shutil.copyfile(p, logdir / p.name)
        stats = logs / (instance + '_statistics.csv')
        if proc.returncode != 0 or not stats.exists():
            return dict(valid=False, plates=None, residual=None, error=f'Checker exited {proc.returncode}; see {logdir}')
        try:
            with stats.open(newline='', encoding='utf-8-sig') as f:
                r = next(csv.DictReader(f, delimiter=';'))
            valid = r['validSolution'] == '1'
            plates = int(r['nPlates']); residual = int(r['widthResidual'])
            return dict(valid=valid, plates=plates, residual=residual, error='' if valid else 'Official checker rejected solution')
        except (ValueError, KeyError, StopIteration) as exc:
            return dict(valid=False, plates=None, residual=None, error=f'Cannot read checker statistics: {exc}')


def archive_expectations():
    with (ROOT / 'statistics' / 'expected_results.csv').open(newline='', encoding='utf-8') as f:
        return list(csv.DictReader(f))


def verify_archive(only=None):
    checker = compile_checker()
    dest = session('verify')
    rows = []
    summary = collections.defaultdict(lambda: [0, 0, 0])
    for row in archive_expectations():
        key = row['experiment']
        if only and key != only:
            continue
        exp = EXPERIMENTS[key]
        instance, ds = row['instance'], row['dataset']
        sol = ROOT / exp['output'] / (instance + '_solution.csv')
        stats = check_solution(checker, ds, instance, sol, dest / 'logs' / key / instance)
        match = stats['valid'] and stats['plates'] == int(row['plates']) and stats['residual'] == int(row['residual_width_mm'])
        if not match:
            print('FAIL', key, instance, stats, flush=True)
        summary[key][0] += int(match)
        summary[key][1] += 1
        summary[key][2] += stats['plates'] or 0
        rows.append(dict(experiment=key, instance=instance, valid=int(stats['valid']), plates=stats['plates'], residual_width_mm=stats['residual'], matches_archive=int(match)))
    if not rows:
        raise RuntimeError('No archived outputs for that optional phase.')
    write_rows(dest / 'verification.csv', rows)
    for k, (ok, n, plates) in summary.items():
        print(f'{k}: {ok}/{n} matching checker-valid solutions, {plates} plates', flush=True)
    print(f'Verified {sum(r["matches_archive"] for r in rows)}/{len(rows)} solutions; logs: {dest}', flush=True)
    if any(not r['matches_archive'] for r in rows):
        raise RuntimeError('Archived checker verification failed.')
    return dest


def instance_names(ds, request):
    names = [f'{ds}{i}' for i in range(1, 21 if ds == 'A' else 16)]
    if request.lower() == 'all':
        return names
    inst = request.upper()
    if inst not in names:
        raise RuntimeError(f'Select an instance from {names[0]} to {names[-1]}, or all.')
    return [inst]


def score(stats):
    return stats['plates'], -stats['residual']


def run_experiment(key, request, attempts=None, warm_start=None):
    exp = EXPERIMENTS[key]
    ds = exp['dataset']
    instances = instance_names(ds, request)
    n = exp['attempts'] if attempts is None else attempts
    if n < 1:
        raise RuntimeError('Attempts must be a positive integer.')
    if warm_start and not exp['solver_warm_start']:
        raise RuntimeError('This cold-start solver does not accept a warm-start override.')
    if exp.get('requires_override') and not warm_start:
        raise RuntimeError('First run m4-b-lookahead-phase1, then supply its selected folder with --warm-start.')
    previous = Path(warm_start).resolve() if warm_start else (ROOT / exp['baseline'] if exp.get('baseline') else None)
    if previous:
        for i in instances:
            if not (previous / (i + '_solution.csv')).is_file():
                raise RuntimeError(f'Missing required baseline solution: {previous / (i + "_solution.csv")}')
    solver = compile_solver(exp['source'], exp['optimization'])
    checker = compile_checker()
    inp = ROOT / 'input' / ('Dataset_' + ds)
    dest = session(key)
    candidates, selected = dest/'candidates', dest/'selected'
    candidates.mkdir(); selected.mkdir()
    rows=[]
    for instance in instances:
        file = instance + '_solution.csv'
        base = previous / file if previous else None
        base_stats = check_solution(checker, ds, instance, base, dest/'logs'/instance/'baseline') if base else None
        if base_stats is not None and not base_stats['valid']:
            raise RuntimeError(f'Required baseline failed checker: {base}. See {dest}')
        # The historical beam reproduction only reoptimizes A13 and X8; other
        # instances are retained from the preceding checker-valid portfolio.
        if exp.get('target_instance') and instance != exp['target_instance']:
            if not base:
                raise RuntimeError('Missing retained baseline for non-target beam instance.')
            shutil.copyfile(base, selected/file)
            chosen_stats = check_solution(checker, ds, instance, selected/file, dest/'logs'/instance/'selected')
            origin = 'retained_baseline_non_target'
            candidate_stats = None
        else:
            args = [str(solver), str(inp/(instance+'_batch.csv')), str(inp/(instance+'_defects.csv')), str(inp/'global_param.csv'),
                    str(candidates/file), str(n), *exp['flags']]
            if exp['solver_warm_start']:
                if not base:
                    raise RuntimeError('Warm-start solver requires a validated baseline.')
                args.append(str(base))
            args.extend(exp.get('extra', []))
            print(f'Running {key} {instance}: {n} attempts...', flush=True)
            log = dest/'logs'/instance/'solver_console.txt'
            log.parent.mkdir(parents=True, exist_ok=True)
            with log.open('w', encoding='utf-8') as f:
                f.write(json.dumps(args)+'\n');f.flush()
                proc = subprocess.run(args, stdout=f, stderr=subprocess.STDOUT)
            if proc.returncode:
                raise RuntimeError(f'Solver failed with exit code {proc.returncode}. See {log}')
            candidate_stats = check_solution(checker, ds, instance, candidates/file, dest/'logs'/instance/'candidate')
            if candidate_stats['valid'] and (not base_stats or score(candidate_stats) < score(base_stats)):
                chosen, origin = candidates/file, 'new_candidate'
            elif base_stats and base_stats['valid']:
                chosen, origin = base, 'retained_baseline' if candidate_stats['valid'] else 'retained_baseline_candidate_rejected'
            else:
                raise RuntimeError(f'No checker-valid solution for {instance}. See {dest}')
            shutil.copyfile(chosen, selected/file)
            chosen_stats = check_solution(checker, ds, instance, selected/file, dest/'logs'/instance/'selected')
        if not chosen_stats['valid']:
            raise RuntimeError('Selected solution failed official checker; see '+str(dest))
        row = dict(experiment=key, instance=instance, attempts=n, candidate_valid='' if candidate_stats is None else int(candidate_stats['valid']),
                   candidate_plates='' if not candidate_stats else candidate_stats['plates'],
                   selected_source=origin, plates=chosen_stats['plates'], residual_width_mm=chosen_stats['residual'],
                   official_checker_valid=1)
        rows.append(row)
        write_rows(dest/'results.csv', rows)
        print(f'{instance}: {chosen_stats["plates"]} plates, residual {chosen_stats["residual"]} mm, checker PASS ({origin})', flush=True)
    print(f'Selected {len(rows)} checker-valid solutions: {sum(r["plates"] for r in rows)} plates.')
    print('Selected cutting CSVs:', selected)
    print('Run summary and checker logs:', dest)
    return dest


def show_list():
    for key, exp in EXPERIMENTS.items():
        note = ' [optional earlier phase]' if not exp['output'] else ''
        print(f'{key:<27} {exp["dataset"]}  {exp["stage"]:<26} {exp["attempts"]:>3} attempts{note}')


def menu():
    while True:
        print('\nGlass Cutting — C++17\n1. Compile all solvers and checker\n2. Verify all archived cutting solutions\n3. Run a solver\n4. List experiments\n0. Exit')
        choice = input('Choose: ').strip()
        try:
            if choice == '0':return
            if choice == '1':build_all()
            elif choice == '2':verify_archive()
            elif choice == '3':
                show_list()
                key=input('Experiment ID: ').strip()
                if key not in EXPERIMENTS:raise RuntimeError('Unknown experiment.')
                inst=input('Instance (e.g. A1, B1, X1 or all): ').strip()
                a=input('Attempts (blank = recorded default): ').strip()
                override=None
                if EXPERIMENTS[key].get('requires_override'):
                    override=input('Path to selected folder from phase 1: ').strip()
                run_experiment(key,inst,int(a) if a else None,override)
            elif choice == '4':show_list()
        except (RuntimeError, ValueError, subprocess.CalledProcessError) as exc:
            print('ERROR:',exc,file=sys.stderr)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(dest='command',required=True)
    sub.add_parser('list',help='show experiment IDs')
    sub.add_parser('menu',help='interactive menu')
    b=sub.add_parser('build',help='compile all solvers and checker');b.add_argument('--force',action='store_true')
    v=sub.add_parser('verify',help='verify archived solutions and statistics');v.add_argument('--stage',choices=EXPERIMENTS)
    r=sub.add_parser('run',help='run a new optimization, check and select outputs')
    r.add_argument('--stage',required=True,choices=EXPERIMENTS);r.add_argument('--instance',required=True,help='A1, B1, X1, etc., or all')
    r.add_argument('--attempts',type=int,help='override recorded attempt count')
    r.add_argument('--warm-start',help='optional folder of validated incumbent solution CSVs')
    args=parser.parse_args()
    if args.command=='list':show_list()
    elif args.command=='menu':menu()
    elif args.command=='build':build_all(args.force)
    elif args.command=='verify':verify_archive(args.stage)
    else:run_experiment(args.stage,args.instance,args.attempts,args.warm_start)


if __name__=='__main__':
    try:main()
    except (RuntimeError, ValueError, OSError, subprocess.CalledProcessError) as exc:
        print('ERROR:',exc,file=sys.stderr);sys.exit(1)
