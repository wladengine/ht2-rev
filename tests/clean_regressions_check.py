"""Exercise the cleanup gate using synthetic staged games and no game assets."""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import clean_regressions as cleanup
from run_assets import restore


def main():
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        regression_root = base / 'regressions'
        run = regression_root / 'case' / 'game'
        donor = base / 'donor'
        store = base / 'store'
        for path in (run, donor):
            (path / 'ENV').mkdir(parents=True)
            (path / 'ENV/mod_ad.sch').write_bytes(b'scenario')
            (path / 'ENV/world.res').write_bytes(b'A' * 40000)
        (run / 'saved.pl1').write_bytes(b'profile')
        common = ['--run', str(run), '--donor', str(donor), '--store', str(store)]
        asset = run / 'ENV/world.res'
        with patch.object(cleanup, 'ROOT', base), patch.object(cleanup, 'REGRESSIONS', regression_root):
            assert cleanup.main(common) == 0 and asset.exists() and not store.exists()
            assert cleanup.main(common + ['--apply']) == 1 and asset.exists()
            assert cleanup.main(common + ['--apply', '--check', sys.executable, '-c', 'raise SystemExit(1)']) == 1
            assert asset.exists() and not store.exists()
            assert cleanup.main(common + ['--apply', '--check', sys.executable, '-c', 'pass']) == 0
            assert not asset.exists() and (run / 'saved.pl1').read_bytes() == b'profile'
            assert restore(run) == 1 and asset.read_bytes() == b'A' * 40000
            assert cleanup.main(common + ['--apply', '--resolved', 'investigation complete']) == 0
            assert not asset.exists()
            assert cleanup.main(['--run', str(donor), '--donor', str(donor), '--apply', '--resolved', 'done']) == 1
    print('PASS regression cleanup gating, isolation and restore')


if __name__ == '__main__':
    main()
