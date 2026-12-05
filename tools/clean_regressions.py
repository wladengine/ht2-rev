"""Archive resources from explicitly selected, reviewed regression game copies."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

from run_assets import plain, retire_runs

ROOT = Path(__file__).resolve().parents[1]
REGRESSIONS = ROOT / '.local' / 'regressions'
STORE = ROOT / '.local' / 'asset-store' / 'steam81'


def selected_runs(paths, regression_root):
    root = plain(Path(os.path.abspath(regression_root)))
    selected = []
    for value in paths:
        folder = plain(Path(os.path.abspath(value)))
        if folder == root or not folder.is_relative_to(root):
            raise ValueError(f'Run must be inside {root}: {folder}')
        if not (folder / 'king.exe').is_file() and not (folder / 'ENV/mod_ad.sch').is_file():
            raise ValueError(f'Expected a staged game directory: {folder}')
        if folder in selected:
            raise ValueError(f'Duplicate run: {folder}')
        selected.append(folder)
    if any(a != b and a.is_relative_to(b) for a in selected for b in selected):
        raise ValueError('Selected runs must not contain one another')
    return selected


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--run', action='append', required=True, type=Path,
                   help='Staged game directory under .local/regressions; repeat for each copy')
    p.add_argument('--donor', required=True, type=Path, help='Complete game resource donor')
    p.add_argument('--store', type=Path, default=STORE)
    p.add_argument('--apply', action='store_true', help='Archive after successful check or review')
    gate = p.add_mutually_exclusive_group()
    gate.add_argument('--resolved', metavar='REASON', help='Explain why the selected results no longer need investigation')
    gate.add_argument('--check', nargs=argparse.REMAINDER, help='Command to run; cleanup requires exit code zero; place last')
    args = p.parse_args(argv)
    try:
        runs = selected_runs(args.run, REGRESSIONS)
        donor = plain(Path(os.path.abspath(args.donor)))
        store = Path(os.path.abspath(args.store))
        if args.resolved is not None and not args.resolved.strip():
            raise ValueError('Give a nonempty reason for resolving the results')
        if args.check is not None and not args.check:
            raise ValueError('Provide a command after --check')
        print('Selected game copies:', flush=True)
        for run in runs:
            print(f'  {run}', flush=True)
        print(f'Donor: {donor}\nStore: {store}', flush=True)
        if not args.apply:
            print('Preview only; nothing archived. Add --apply and a check or resolved reason.')
            return 0
        if args.check is None and args.resolved is None:
            raise ValueError('Use --check COMMAND or --resolved REASON with --apply')
        if args.check is not None:
            print('Running check:', args.check, flush=True)
            result = subprocess.run(args.check, cwd=ROOT, check=False)
            if result.returncode != 0:
                print(f'Check exited {result.returncode}; all selected resources retained.', file=sys.stderr)
                return 1
        else:
            print(f'Reviewed as resolved: {args.resolved}', flush=True)
        for folder, count, size in retire_runs(donor, runs, store):
            print(f'Archived {count} files ({size} bytes) in {folder}')
        return 0
    except (OSError, ValueError) as error:
        print(f'Cleanup stopped: {error}', file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
