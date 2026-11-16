"""Exercise the real Pool archive installer without touching installed assets.

python tools/test_pool_install.py --archive path/to/fy_pool_day_60bca.rar
Add --game-dir to also verify the unchanged original-sky conversion path.
Tests use a private temporary directory beneath --work-dir and never publish
third-party assets or replace the repository's existing map.
"""
import argparse
import contextlib
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import import_pool
from verify_pool_import import verify


OPTIONS = None


class PoolInstallTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        OPTIONS.work_dir.mkdir(parents=True, exist_ok=True)
        cls.temp = tempfile.TemporaryDirectory(prefix='import-regression-', dir=OPTIONS.work_dir)
        cls.root = Path(cls.temp.name)
        cls.output = cls.root / 'installed'
        cls.sky = import_pool.ROOT / 'assets/maps/dust2/sky.png'
        # Real CLI, real Windows tar/UnRAR and the pinned archive. The environment
        # has no Counter-Strike path and supplies no --game-dir argument.
        result = subprocess.run([sys.executable, str(import_pool.ROOT / 'tools/import_pool.py'),
                                 '--archive', str(OPTIONS.archive.resolve()), '--output', str(cls.output), '--quiet'],
                                capture_output=True, text=True, timeout=180)
        (OPTIONS.work_dir / 'import-regression-cli.log').write_text(result.stdout + result.stderr, encoding='utf-8')
        if result.returncode:
            raise RuntimeError('Real no-CS installation failed: ' + result.stdout + result.stderr)
        cls.cli_output = result.stdout
        cls.bsp = cls.output / 'source/maps/fy_pool_day.bsp'
        cls.baseline = cls.hashes()

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    @classmethod
    def hashes(cls):
        return {path.relative_to(cls.output).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
                for path in cls.output.rglob('*') if path.is_file()}

    def tearDown(self):
        self.assertEqual(self.hashes(), self.baseline, 'Existing complete installation was modified')
        self.assertFalse(list(self.root.glob('.installed-install-*')), 'Staging or rollback directory leaked')

    def fake_valid_conversion(self, game, output, **kwargs):
        shutil.copytree(self.output, output, dirs_exist_ok=True)

    def quiet_install(self, **kwargs):
        with contextlib.redirect_stdout(io.StringIO()):
            return import_pool.install(None, self.output, **kwargs)

    def test_complete_original_geometry_without_counter_strike(self):
        report = verify(self.bsp, self.output, sky_atlas=self.sky)
        self.assertEqual(report['result'], 'PASS')
        self.assertEqual(report['exact_float32_positions'], 9103)
        self.assertEqual(report['triangles'], 5187)
        self.assertEqual(report['original_sky_faces'], 0)
        self.assertTrue(report['compatible_sky_atlas_fallback'])
        (OPTIONS.work_dir / 'import-regression-geometry.json').write_text(json.dumps(report, indent=2), encoding='utf-8')

    def test_all_runtime_hashes_and_explicit_sky_provenance(self):
        metadata = json.loads((self.output / 'provenance.json').read_text())
        self.assertEqual(metadata['runtime_sha256'], import_pool.validate_runtime(self.output))
        self.assertEqual(set(metadata['runtime_sha256']), set(import_pool.RUNTIME_FILES))
        self.assertEqual(metadata['sky_mode'], 'compatible_atlas_fallback')
        self.assertIn('not the original Pool sky', (self.output / 'LOCAL-IMPORT.txt').read_text())
        self.assertEqual((self.output / 'sky.png').read_bytes(), self.sky.read_bytes())

    def test_quiet_cli_retains_status_without_conversion_dump(self):
        self.assertIn('Installed Pool Day locally', self.cli_output)
        self.assertIn('Pool geometry and textures are unchanged', self.cli_output)
        self.assertNotIn('"original_brush_entities"', self.cli_output)
        self.assertLess(len(self.cli_output), 400)

    def test_unrelated_output_directory_is_preserved(self):
        unrelated = self.root / 'unrelated'
        unrelated.mkdir()
        sentinel = unrelated / 'my-work.txt'
        sentinel.write_bytes(b'irreplaceable user content')
        with patch.object(import_pool, 'convert') as converter:
            with self.assertRaisesRegex(ValueError, 'unrelated content'):
                import_pool.install(None, unrelated, bsp=self.bsp)
            converter.assert_not_called()
        self.assertEqual(sentinel.read_bytes(), b'irreplaceable user content')
        self.assertEqual(list(unrelated.iterdir()), [sentinel])
        self.assertFalse(list(self.root.glob('.unrelated-install-*')))

    def test_unrelated_nested_source_content_is_preserved(self):
        unrelated = self.root / 'source-collision'
        sentinel = unrelated / 'source' / 'project.cpp'
        sentinel.parent.mkdir(parents=True)
        sentinel.write_bytes(b'important source code')
        with self.assertRaisesRegex(ValueError, 'unrelated source content'):
            import_pool.install(None, unrelated, bsp=self.bsp)
        self.assertEqual(sentinel.read_bytes(), b'important source code')

    def test_junction_output_or_ancestor_is_rejected(self):
        if os.name != 'nt':
            self.skipTest('Windows junction case')
        link = self.root / 'junction-output'
        made = subprocess.run(['cmd', '/c', 'mklink', '/J', str(link), str(self.output)],
                              capture_output=True, text=True)
        self.assertEqual(made.returncode, 0, made.stdout + made.stderr)
        try:
            for target in (link, link / 'nested'):
                with self.assertRaisesRegex(ValueError, 'symbolic links or junctions'):
                    import_pool.install(None, target, bsp=self.bsp)
        finally:
            # Remove only the junction itself; never recursively traverse it.
            link.rmdir()

    def test_original_sky_path_is_preserved(self):
        if OPTIONS.game_dir is None:
            self.skipTest('Pass --game-dir to exercise original sky conversion')
        original_output = self.root / 'original-sky'
        with contextlib.redirect_stdout(io.StringIO()):
            import_pool.install(OPTIONS.game_dir, original_output, bsp=self.bsp)
        report = verify(self.bsp, original_output, OPTIONS.game_dir)
        self.assertEqual(report['original_sky_faces'], 6)
        self.assertFalse(report['compatible_sky_atlas_fallback'])
        for name in ('world.bin', 'surfaces.bin', 'atlas0.png', 'atlas1.png'):
            self.assertEqual((original_output / name).read_bytes(), (self.output / name).read_bytes())
        self.assertNotEqual((original_output / 'sky.png').read_bytes(), (self.output / 'sky.png').read_bytes())

    def test_corrupt_archive_never_reaches_an_extractor(self):
        bad = self.root / 'bad.rar'
        bad.write_bytes(b'not the original archive')
        with patch.object(import_pool, 'extract_archive') as extractor:
            with self.assertRaisesRegex(ValueError, 'checksum mismatch'):
                self.quiet_install(archive=bad)
            extractor.assert_not_called()

    def test_wrong_bsp_never_converts(self):
        bad = self.root / 'bad.bsp'
        bad.write_bytes(b'not the original BSP')
        with patch.object(import_pool, 'convert') as converter:
            with self.assertRaisesRegex(ValueError, 'verified original'):
                self.quiet_install(bsp=bad)
            converter.assert_not_called()

    def test_missing_sky_leaves_existing_map_intact(self):
        with self.assertRaisesRegex(ValueError, 'Missing compatible sky'):
            self.quiet_install(bsp=self.bsp, sky_atlas=self.root / 'missing.png')

    def test_no_extractor_leaves_existing_map_intact(self):
        with patch.object(import_pool, 'archive_tools', return_value=iter(())):
            with self.assertRaisesRegex(RuntimeError, 'No working RAR extractor'):
                self.quiet_install(archive=OPTIONS.archive)

    def test_unexpected_archive_members_are_rejected(self):
        valid = '\n'.join(import_pool.MEMBERS)
        import_pool.checked_members(valid)
        for unexpected in ('../escape.bsp', 'maps/run.exe', '/absolute.bsp', 'C:\\escape.bsp'):
            with self.subTest(unexpected=unexpected):
                with self.assertRaisesRegex(ValueError, 'unexpected or missing'):
                    import_pool.checked_members(valid + '\n' + unexpected)

    def test_interrupted_conversion_preserves_existing_map(self):
        def interrupted(game, output, **kwargs):
            (output / 'world.bin').write_bytes(b'partial')
            raise RuntimeError('interrupted conversion')
        with patch.object(import_pool, 'convert', side_effect=interrupted):
            with self.assertRaisesRegex(RuntimeError, 'interrupted conversion'):
                self.quiet_install(bsp=self.bsp)

    def test_incomplete_output_is_not_published(self):
        with patch.object(import_pool, 'convert', return_value=None):
            with self.assertRaises(OSError):
                self.quiet_install(bsp=self.bsp)

    def test_publish_failure_restores_previous_complete_directory(self):
        original_rename = Path.rename
        def blocked_publish(path, target):
            if path.name == 'ready' and Path(target) == self.output:
                raise PermissionError('simulated destination lock')
            return original_rename(path, target)
        with patch.object(import_pool, 'convert', side_effect=self.fake_valid_conversion), patch.object(Path, 'rename', blocked_publish):
            with self.assertRaisesRegex(PermissionError, 'destination lock'):
                self.quiet_install(bsp=self.bsp)

    def test_failed_rollback_keeps_recoverable_backup(self):
        original_rename = Path.rename
        def blocked_publish_and_rollback(path, target):
            if Path(target) == self.output:
                raise PermissionError('simulated destination lock')
            return original_rename(path, target)
        with patch.object(import_pool, 'convert', side_effect=self.fake_valid_conversion), patch.object(Path, 'rename', blocked_publish_and_rollback):
            with self.assertRaisesRegex(RuntimeError, 'previous map is preserved at'):
                self.quiet_install(bsp=self.bsp)
        backups = list(self.root.glob('.installed-install-*-previous'))
        self.assertEqual(len(backups), 1)
        self.assertFalse(self.output.exists())
        backups[0].rename(self.output)
        self.assertEqual(self.hashes(), self.baseline)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', required=True, type=Path)
    parser.add_argument('--game-dir', type=Path)
    parser.add_argument('--work-dir', type=Path, default=import_pool.ROOT / 'build_pool_setup_validation')
    OPTIONS = parser.parse_args()
    if not OPTIONS.archive.is_file():
        parser.error('Supply the cached verified Pool Day RAR archive.')
    unittest.main(argv=[sys.argv[0]], verbosity=2)
