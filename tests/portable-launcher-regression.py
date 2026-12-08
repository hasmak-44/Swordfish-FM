#!/usr/bin/python3
import json
import os
from pathlib import Path
import stat
import shutil
import subprocess
import tempfile
import unittest


HOST_KEYS = (
    "PATH", "LD_LIBRARY_PATH", "XDG_CONFIG_HOME", "XDG_DATA_HOME",
    "XDG_CACHE_HOME", "XDG_STATE_HOME", "XDG_CONFIG_DIRS", "XDG_DATA_DIRS",
    "GIO_MODULE_DIR",
)

USER_CONTENT_DIRS = (
    "themes/colors", "textures", "patterns", "images", "custom-actions",
    "scripts", "icons/custom-actions", "addons",
)

PRIVATE_CONTENT_DIRS = (
    "config", "data", "cache", "state", "scripts", "themes", "themes/colors",
    "textures", "patterns", "images", "icons", "icons/custom-actions",
    "custom-actions", "addons",
)


class PortableLauncherTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="swordfish-launcher-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.bundle = self.root / "new bundle $test"
        binary = self.bundle / "usr/bin"
        binary.mkdir(parents=True)
        shutil.copyfile(
            Path(__file__).resolve().parents[1] / "portable/AppRun", self.bundle / "AppRun")
        (self.bundle / "AppRun").chmod(0o755)
        shutil.copyfile(
            Path(__file__).resolve().parents[1] / "swordfish-open", binary / "swordfish-open")
        (binary / "swordfish-open").chmod(0o755)
        (binary / "xdg-open").write_text(
            "#!/usr/bin/python3\nimport json, os, sys\n"
            "keys = ['PATH', 'LD_LIBRARY_PATH', 'GIO_MODULE_DIR', 'XDG_CONFIG_HOME', "
            "'XDG_DATA_HOME', 'XDG_CACHE_HOME', 'XDG_STATE_HOME', 'XDG_CONFIG_DIRS', "
            "'XDG_DATA_DIRS', 'SWORDFISH_PORTABLE', 'SWORDFISH_PORTABLE_DATA', "
            "'SWORDFISH_HOST_XDG_CONFIG_HOME', 'SWORDFISH_HOST_XDG_CACHE_HOME', "
            "'SWORDFISH_PREVIEW_PIXBUF_MODULEDIR']\n"
            "print(json.dumps({'environment': {key: os.environ.get(key) for key in keys}, "
            "'arguments': sys.argv[1:]}))\n")
        (binary / "xdg-open").chmod(0o755)
        keys = ["SWORDFISH_HOST_" + key for key in HOST_KEYS]
        keys += ["SWORDFISH_PORTABLE_DATA", "XDG_CONFIG_HOME", "XDG_CACHE_HOME",
                 "XDG_STATE_HOME", "GIO_MODULE_DIR", "GIO_USE_VFS", "SWORDFISH_STARTUP_T0",
                 "SWORDFISH_STARTUP_PIXBUF_START", "SWORDFISH_STARTUP_PIXBUF_END"]
        (binary / "swordfish").write_text(
            "#!/usr/bin/python3\nimport json, os, sys\n"
            f"keys = {keys!r}\n"
            "print(json.dumps({'environment': {key: os.environ.get(key) for key in keys}, "
            "'arguments': sys.argv[1:]}))\n")
        (binary / "swordfish").chmod(0o755)
        (binary / "swfw").symlink_to("swordfish")
        (self.bundle / "run-swfw").symlink_to("AppRun")
        (self.bundle / "usr/lib/swordfish/pixbuf-loaders").mkdir(parents=True)
        (binary / "gdk-pixbuf-query-loaders").write_text("#!/bin/sh\nprintf '# fixture loaders\\n'\n")
        (binary / "gdk-pixbuf-query-loaders").chmod(0o755)
        self.env = {"PATH": "/usr/bin:/bin", "HOME": str(self.root / "home"), "LC_ALL": "C"}
        self.expected = {
            "PATH": self.env["PATH"], "LD_LIBRARY_PATH": "",
            "XDG_CONFIG_HOME": self.env["HOME"] + "/.config",
            "XDG_DATA_HOME": self.env["HOME"] + "/.local/share",
            "XDG_CACHE_HOME": self.env["HOME"] + "/.cache",
            "XDG_STATE_HOME": self.env["HOME"] + "/.local/state",
            "XDG_CONFIG_DIRS": "/etc/xdg", "XDG_DATA_DIRS": "/usr/local/share:/usr/share",
            "GIO_MODULE_DIR": "",
        }

    def launch(self, env, program="AppRun", umask=None):
        options = {}
        if umask is not None:
            options["preexec_fn"] = lambda: os.umask(umask)
        result = subprocess.run(
            [str(self.bundle / program), "argument with spaces"],
            env=env, capture_output=True, text=True, check=True, timeout=10, **options)
        return json.loads(result.stdout)

    def check_host(self, result, expected):
        for key, value in expected.items():
            self.assertEqual(result["environment"]["SWORDFISH_HOST_" + key], value, key)
        self.assertEqual(result["arguments"], ["argument with spaces"])
        self.assertIsNone(result["environment"]["GIO_USE_VFS"])

    def check_empty_content_dirs(self, data_root):
        for directory in USER_CONTENT_DIRS:
            with self.subTest(directory=directory):
                path = data_root / directory
                self.assertTrue(path.is_dir())
                self.assertEqual(list(path.iterdir()), [])

    def check_private_content_dirs(self, data_root):
        for directory in ("", *PRIVATE_CONTENT_DIRS):
            with self.subTest(private_directory=directory or "."):
                path = data_root / directory
                self.assertTrue(path.is_dir())
                self.assertEqual(stat.S_IMODE(path.stat().st_mode), 0o700)

    def test_normal_launch_records_host_defaults(self):
        result = self.launch(self.env, umask=0)
        self.check_host(result, self.expected)
        self.assertEqual(
            result["environment"]["SWORDFISH_PORTABLE_DATA"], str(self.bundle / "portable-data"))
        self.check_empty_content_dirs(self.bundle / "portable-data")
        self.check_private_content_dirs(self.bundle / "portable-data")

    def test_launch_records_startup_timing(self):
        env = dict(self.env, SWORDFISH_STARTUP_T0="1", SWORDFISH_STARTUP_PIXBUF_START="2")
        times = [int(self.launch(env)["environment"][key]) for key in (
            "SWORDFISH_STARTUP_T0", "SWORDFISH_STARTUP_PIXBUF_START", "SWORDFISH_STARTUP_PIXBUF_END")]
        self.assertGreater(times[0], 10 ** 18)
        self.assertEqual(times, sorted(times))

    def test_launch_preserves_existing_content(self):
        texture = self.bundle / "portable-data/textures/category/keep.png"
        texture.parent.mkdir(parents=True)
        texture.parent.chmod(0o777)
        texture.write_bytes(b"existing content")
        (self.bundle / "portable-data/textures").chmod(0o777)
        (self.bundle / "portable-data").chmod(0o777)
        self.launch(self.env)
        self.assertEqual(texture.read_bytes(), b"existing content")
        self.assertEqual(stat.S_IMODE((self.bundle / "portable-data/textures").stat().st_mode), 0o700)
        self.assertTrue((self.bundle / "portable-data/patterns").is_dir())
        self.check_private_content_dirs(self.bundle / "portable-data")

    def test_symlinked_data_directory_permissions_are_not_changed(self):
        data_root = self.bundle / "portable-data"
        data_root.mkdir()
        shared_themes = self.root / "shared themes"
        shared_themes.mkdir()
        shared_themes.chmod(0o777)
        (data_root / "themes").symlink_to(shared_themes, target_is_directory=True)
        self.launch(self.env)
        self.assertEqual(stat.S_IMODE(shared_themes.stat().st_mode), 0o777)
        self.assertTrue((shared_themes / "colors").is_dir())

    def test_normal_launch_records_custom_host_environment(self):
        expected = dict(self.expected)
        for key in HOST_KEYS:
            if key != "PATH":
                expected[key] = str(self.root / ("host " + key))
        env = dict(self.env, **expected)
        self.check_host(self.launch(env), expected)

    def test_nested_launch_preserves_original_host_environment(self):
        expected = dict(self.expected)
        expected["LD_LIBRARY_PATH"] = str(self.root / "host libraries")
        expected["GIO_MODULE_DIR"] = str(self.root / "host gio modules")
        env = dict(self.env)
        for key, value in expected.items():
            env["SWORDFISH_HOST_" + key] = value
            env[key] = str(self.root / "old bundle" / key)
        env["PATH"] += ":/usr/bin:/bin"
        result = self.launch(env)
        self.check_host(result, expected)
        self.assertEqual(
            result["environment"]["XDG_CONFIG_HOME"], str(self.bundle / "portable-data/config"))
        self.assertEqual(
            result["environment"]["XDG_CACHE_HOME"], str(self.bundle / "portable-data/cache"))
        self.assertEqual(
            result["environment"]["XDG_STATE_HOME"], str(self.bundle / "portable-data/state"))
        self.assertEqual(
            result["environment"]["GIO_MODULE_DIR"], str(self.bundle / "usr/lib/swordfish/gio-modules"))

    def test_nested_launch_preserves_empty_host_library_and_gio_settings(self):
        env = dict(self.env)
        expected = dict(self.expected)
        expected["XDG_CACHE_HOME"] = ""
        expected["XDG_STATE_HOME"] = ""
        for key, value in expected.items():
            env["SWORDFISH_HOST_" + key] = value
        env["LD_LIBRARY_PATH"] = str(self.root / "old bundle/usr/lib")
        env["GIO_MODULE_DIR"] = str(self.root / "old bundle/usr/lib/swordfish/gio-modules")
        self.check_host(self.launch(env), expected)

    def test_swordfish_open_restores_host_xdg_and_removes_portable_markers(self):
        expected = dict(self.expected)
        expected.update({
            "PATH": str(self.bundle / "usr/bin") + ":/usr/bin:/bin",
            "XDG_CONFIG_HOME": str(self.root / "host config"),
            "XDG_DATA_HOME": str(self.root / "host data"),
            "XDG_CACHE_HOME": str(self.root / "host cache"),
            "XDG_STATE_HOME": str(self.root / "home/.local/state"),
            "XDG_CONFIG_DIRS": str(self.root / "host config dirs"),
            "XDG_DATA_DIRS": str(self.root / "host data dirs"),
        })
        env = dict(self.env)
        for key, value in expected.items():
            env["SWORDFISH_HOST_" + key] = value
        env["SWORDFISH_HOST_XDG_STATE_HOME"] = ""
        env.update({
            "SWORDFISH_PORTABLE": "1",
            "SWORDFISH_PORTABLE_DATA": str(self.bundle / "portable-data"),
            "SWORDFISH_PREVIEW_PIXBUF_MODULEDIR": str(self.bundle / "usr/lib/pixbuf"),
            "XDG_CONFIG_HOME": str(self.bundle / "portable-data/config"),
            "XDG_DATA_HOME": str(self.bundle / "portable-data/data"),
            "XDG_CACHE_HOME": str(self.bundle / "portable-data/cache"),
            "XDG_STATE_HOME": str(self.bundle / "portable-data/state"),
            "GIO_MODULE_DIR": str(self.bundle / "usr/lib/gio-modules"),
        })
        result = subprocess.run(
            [str(self.bundle / "usr/bin/swordfish-open"), "file with spaces"],
            env=env, capture_output=True, text=True, check=True, timeout=10)
        opened = json.loads(result.stdout)
        for key in ("PATH", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME",
                    "XDG_STATE_HOME", "XDG_CONFIG_DIRS", "XDG_DATA_DIRS"):
            self.assertEqual(opened["environment"][key], expected[key], key)
        for key in ("LD_LIBRARY_PATH", "GIO_MODULE_DIR", "SWORDFISH_PORTABLE",
                    "SWORDFISH_PORTABLE_DATA", "SWORDFISH_HOST_XDG_CONFIG_HOME",
                    "SWORDFISH_HOST_XDG_CACHE_HOME", "SWORDFISH_PREVIEW_PIXBUF_MODULEDIR"):
            self.assertIsNone(opened["environment"][key], key)
        self.assertEqual(opened["arguments"], ["file with spaces"])

    def test_two_portable_launchers_preserve_host_environment(self):
        outer = self.root / "outer bundle"
        binary = outer / "usr/bin"
        binary.mkdir(parents=True)
        shutil.copyfile(self.bundle / "AppRun", outer / "AppRun")
        (outer / "AppRun").chmod(0o755)
        (binary / "swordfish").write_text('#!/bin/sh\nexec "$NEXT_APP" "$@"\n')
        (binary / "swordfish").chmod(0o755)
        (outer / "usr/lib/swordfish/pixbuf-loaders").mkdir(parents=True)
        shutil.copyfile(
            self.bundle / "usr/bin/gdk-pixbuf-query-loaders", binary / "gdk-pixbuf-query-loaders")
        (binary / "gdk-pixbuf-query-loaders").chmod(0o755)
        env = dict(self.env, NEXT_APP=str(self.bundle / "AppRun"))
        result = subprocess.run(
            [str(outer / "AppRun"), "argument with spaces"],
            env=env, capture_output=True, text=True, check=True, timeout=10)
        self.check_host(json.loads(result.stdout), self.expected)

    def test_appimage_profile_and_companion_launcher(self):
        env = dict(self.env, APPDIR=str(self.bundle), APPIMAGE=str(self.root / "test.AppImage"))
        result = self.launch(env, "run-swfw")
        self.check_host(result, self.expected)
        self.assertEqual(
            result["environment"]["SWORDFISH_PORTABLE_DATA"], str(self.root / "test.AppImage.data"))
        self.assertTrue((self.root / "test.AppImage.data/cache/pixbuf-loaders.cache").is_file())
        self.check_empty_content_dirs(self.root / "test.AppImage.data")
        self.check_private_content_dirs(self.root / "test.AppImage.data")


if __name__ == "__main__":
    unittest.main()
