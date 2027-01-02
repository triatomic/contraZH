import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import install_contra_release as updater

class ReleaseTransactionTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.game = self.root / "game"
        self.game.mkdir()
        (self.game / "old.big").write_bytes(b"base")
        (self.game / "user.txt").write_bytes(b"keep")
        self.source = self.root / "source"
        self.source.mkdir()
        (self.source / "__ContraUpdater").mkdir()
        self.publish({"old.big": b"modified", "new.big": b"added"})

    def publish(self, files):
        rows = []
        for name, value in files.items():
            (self.source / name).write_bytes(value)
            rows.append(dict(Path=name, Size=len(value), Hash=hashlib.sha256(value).hexdigest()))
        (self.source / "__ContraUpdater/merser-release.json").write_text(json.dumps(dict(Format=1, Channel="Merser", Files=rows)))

    def test_switch_and_restore(self):
        updater.install(self.game, self.source)
        self.assertEqual(updater.install(self.game, self.source), 0)
        self.publish({"old.big": b"next"})
        updater.install(self.game, self.source)
        self.assertFalse((self.game / "new.big").exists())
        updater.install(self.game)
        self.assertEqual((self.game / "old.big").read_bytes(), b"base")
        self.assertEqual((self.game / "user.txt").read_bytes(), b"keep")

    def test_damaged_source(self):
        (self.source / "old.big").write_bytes(b"corrupt!")
        with self.assertRaises(OSError):
            updater.install(self.game, self.source)
        self.assertEqual((self.game / "old.big").read_bytes(), b"base")
        self.assertFalse((self.game / "new.big").exists())

    def test_interrupted_process(self):
        child = "import os,sys,install_contra_release as u;u.install(sys.argv[1],sys.argv[2],lambda i:os._exit(73))"
        result = subprocess.run([sys.executable, "-c", child, str(self.game), str(self.source)], cwd=Path(__file__).parent)
        self.assertEqual(result.returncode, 73)
        updater.install(self.game)
        self.assertFalse((self.game / "new.big").exists())
        self.assertEqual((self.game / "old.big").read_bytes(), b"base")

    def test_user_change(self):
        updater.install(self.game, self.source)
        (self.game / "new.big").write_bytes(b"user edit")
        with self.assertRaises(OSError):
            updater.install(self.game)
        self.assertEqual((self.game / "new.big").read_bytes(), b"user edit")

if __name__ == "__main__":
    unittest.main()
