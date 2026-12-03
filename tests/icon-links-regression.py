#!/usr/bin/python3
from pathlib import Path
import subprocess
import tempfile
import unittest


class IconLinksTests(unittest.TestCase):
    def test_installs_fallback_icons_without_legacy_theme_folders(self):
        with tempfile.TemporaryDirectory(prefix="swordfish-icon-links-") as directory:
            root = Path(directory)
            source = root / "source"
            destination = root / "installed"
            for name in ("default-theme", "apps/48x48/apps"):
                (source / "icons" / name).mkdir(parents=True)
            (source / "icons/default-theme/file.png").write_bytes(b"default")
            (source / "icons/apps/48x48/apps/swordfish.png").write_bytes(b"application")
            fallback = destination / "icons/default-theme"
            fallback.mkdir(parents=True)
            (fallback / "kept.png").write_bytes(b"installed")
            command = [
                "bash", str(Path(__file__).resolve().parents[1] / "iconlinks.sh"),
                str(source), str(destination),
            ]
            for _ in range(2):
                subprocess.run(command, check=True, capture_output=True, text=True)
                self.assertEqual((fallback / "file.png").read_bytes(), b"default")
                self.assertEqual((fallback / "swordfish.png").read_bytes(), b"application")
                self.assertEqual((fallback / "kept.png").read_bytes(), b"installed")
                self.assertEqual(sorted(p.name for p in (destination / "icons").iterdir()),
                                 ["default-theme"])
                self.assertFalse(any(p.is_symlink() for p in destination.rglob("*")))


if __name__ == "__main__":
    unittest.main()
