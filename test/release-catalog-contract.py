#!/usr/bin/env python3
"""Exercise extraction and reuse in native, Wasm, and portable release archives."""

import argparse
import copy
import hashlib
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch

SOURCE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SOURCE / "cmake"))
import release_catalog as catalog

spec = importlib.util.spec_from_file_location("portable", SOURCE / "cmake/package-linux-portable.py")
portable = importlib.util.module_from_spec(spec)
spec.loader.exec_module(portable)
VERSION = "9.8.7"


class ReleaseCatalogContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.work = tempfile.TemporaryDirectory(prefix="release-catalog-test-")
        cls.root = Path(cls.work.name)
        cls.plugin = cls.root / "fixture.so"
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(SOURCE / "include"),
                        str(SOURCE / "test/release-catalog-fixture.c"),
                        "-o", str(cls.plugin)], check=True)
        shutil.copyfile(cls.plugin, cls.root / "optional.so")
        inventory = cls.root / "inventory.tsv"
        inventory.write_text(f"fixture\t{cls.plugin}\noptional\t{cls.root / 'optional.so'}\n")
        cls.shared = cls.root / "plugins.json"
        catalog.generate(inventory, cls.shared, VERSION)
        cls.data = catalog.read_catalog(cls.shared, VERSION)

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(dir=self.root)
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name)

    def test_extract_complete_metadata_and_escape_json(self):
        self.assertEqual([p["id"] for p in self.data["plugins"]], ["fixture", "optional"])
        plugin = self.data["plugins"][0]
        self.assertEqual(plugin["name"], 'Quoted "plugin"')
        self.assertEqual(plugin["author"], "Auteur é")
        self.assertEqual(plugin["explanation"], "line 1\nline 2\\path\tcontrol")
        self.assertEqual((plugin["major_version"], plugin["minor_version"]), (3, 7))
        self.assertEqual(plugin["num_params"], 2)
        self.assertEqual(plugin["parameters"][0]["explanation"], 'a "quoted" value')
        self.assertIsNone(plugin["parameters"][1]["explanation"])
        self.assertTrue(plugin["update"])
        self.assertFalse(plugin["update2"])

    def test_native_packages_reuse_identical_catalog_without_loading_binaries(self):
        for extension in (".dll", ".so", ".dylib"):
            package = self.path / extension[1:]
            binaries = package / "filter"
            binaries.mkdir(parents=True)
            (binaries / ("fixture" + extension)).write_bytes(b"not executable")
            with patch.object(catalog, "extract_plugin", side_effect=AssertionError("re-extraction")):
                ids = catalog.install_catalog(self.shared, package, VERSION, modules=package)
            self.assertEqual(ids, ["fixture"])
            self.assertEqual((package / "plugins.json").read_bytes(), self.shared.read_bytes())
            inventory = json.loads((package / "plugin-inventory.json").read_text())
            self.assertEqual(inventory["plugins"], [{"id": "fixture", "path": "filter/fixture" + extension}])
            self.assertEqual(len(json.loads((package / "plugins.json").read_text())["plugins"]), 2)

    def test_bundle_registry_order_is_separate_from_complete_catalog(self):
        cache = self.path / "CMakeCache.txt"
        cache.write_text("FREI0R_BUNDLE_RESOLVED_TARGETS:INTERNAL=optional;fixture\n")
        catalog.install_catalog(self.shared, self.path, VERSION, ids=catalog.bundle_ids(cache))
        inventory = json.loads((self.path / "plugin-inventory.json").read_text())
        self.assertEqual(inventory["plugins"], [{"id": "optional", "index": 0}, {"id": "fixture", "index": 1}])
        self.assertEqual((self.path / "plugins.json").read_bytes(), self.shared.read_bytes())

    def test_reject_invalid_catalogs(self):
        mutations = (
            lambda d: d.update(version="1.2.3"),
            lambda d: d["plugins"].append(d["plugins"][0]),
            lambda d: d["plugins"][0].update(num_params=9),
            lambda d: d["plugins"][0]["parameters"][0].update(type=1000),
            lambda d: d["plugins"][0].pop("author"),
        )
        for mutate in mutations:
            data = copy.deepcopy(self.data)
            mutate(data)
            with self.assertRaises((ValueError, KeyError)):
                catalog.validate_catalog(data, VERSION)

    def test_reject_missing_duplicate_and_unknown_package_plugins(self):
        for ids in ([], ["fixture", "fixture"], ["absent"]):
            with self.assertRaises(ValueError):
                catalog.install_catalog(self.shared, self.path, VERSION, ids=ids)
        (self.path / "absent.dll").write_bytes(b"not a DLL")
        with self.assertRaises((ValueError, KeyError)):
            catalog.install_catalog(self.shared, self.path, VERSION, modules=self.path)

    def test_reject_missing_configured_module(self):
        inventory = self.path / "inventory.tsv"
        inventory.write_text(f"fixture\t{self.plugin}\nmissing\t{self.path / 'missing.so'}\n")
        output = self.path / "plugins.json"
        with self.assertRaises(ValueError):
            catalog.generate(inventory, output, VERSION)
        self.assertFalse(output.exists())

    def test_reject_native_extraction_failure(self):
        bad = self.path / "bad.so"
        subprocess.run(["cc", "-shared", "-fPIC", "-DINVALID_METADATA",
                        "-I", str(SOURCE / "include"), str(SOURCE / "test/release-catalog-fixture.c"),
                        "-o", str(bad)], check=True)
        inventory = self.path / "inventory.tsv"
        inventory.write_text(f"bad\t{bad}\n")
        with self.assertRaises(subprocess.CalledProcessError):
            catalog.generate(inventory, self.path / "plugins.json", VERSION)

    def check_archive(self, archive, name):
        with tarfile.open(archive) as tar:
            self.assertEqual(tar.extractfile(name + "/plugins.json").read(), self.shared.read_bytes())
            sums = tar.extractfile(name + "/SHA256SUMS.txt").read().decode()
            for line in sums.splitlines():
                digest, filename = line.split(maxsplit=1)
                data = tar.extractfile(name + "/" + filename.removeprefix("./")).read()
                self.assertEqual(hashlib.sha256(data).hexdigest(), digest)

    def test_wasi_and_emscripten_archives_include_shared_catalog_in_checksums(self):
        for platform, extensions in (("wasi", ("wasm",)), ("emscripten", ("js", "wasm"))):
            build = self.path / platform
            (build / "test").mkdir(parents=True)
            (build / "libfrei0r-bundle-static.a").write_bytes(b"archive")
            (build / "CMakeCache.txt").write_text("FREI0R_BUNDLE_RESOLVED_TARGETS:INTERNAL=fixture\n")
            for target in ("bundle-registry-", "bundle-"):
                suffix = platform if "registry" in target else platform + "-consumer"
                for extension in extensions:
                    (build / "test" / (target + suffix + "." + extension)).write_bytes(b"contract")
            output = self.path / (platform + "-dist")
            subprocess.run([str(SOURCE / "cmake/package-wasm-release.sh"), platform, VERSION,
                            "test-sdk", str(build), str(output), str(self.shared)], check=True)
            name = f"frei0r-{VERSION}_{platform}"
            self.check_archive(output / (name + ".tar.gz"), name)

    def portable_artifacts(self):
        artifacts = self.path / "artifacts"
        for arch, (triple, _) in portable.TARGETS.items():
            package = artifacts / ("release-linux-portable-" + arch)
            package.mkdir(parents=True)
            for filename in (portable.LIBRARY, portable.PKG_CONFIG, *portable.HEADERS,
                             "tools/frei0r-bundle-metadata.c"):
                path = package / filename
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"fixture")
            catalog.install_catalog(self.shared, package, VERSION, ids=["fixture"])
            catalog.write_json(package / "manifest.json", {
                "version": VERSION, "target": triple, "architecture": arch, "plugin_count": 1,
            })
        return artifacts

    def test_all_portable_architectures_reuse_identical_complete_catalog(self):
        artifacts = self.portable_artifacts()
        output = self.path / "dist"
        portable.pack(argparse.Namespace(version=VERSION, artifacts=artifacts, output_dir=output))
        name = f"frei0r-{VERSION}_linux-portable"
        self.check_archive(output / (name + ".tar.gz"), name)
        with tarfile.open(output / (name + ".tar.gz")) as tar:
            for arch in portable.TARGETS:
                self.assertEqual(tar.extractfile(f"{name}/{arch}/plugins.json").read(), self.shared.read_bytes())

    def test_portable_pack_rejects_different_catalogs(self):
        artifacts = self.portable_artifacts()
        data = copy.deepcopy(self.data)
        data["plugins"][0]["author"] = "unexpected modification"
        catalog.write_json(artifacts / "release-linux-portable-arm_hf/plugins.json", data)
        with self.assertRaisesRegex(ValueError, "catalogs differ"):
            portable.pack(argparse.Namespace(version=VERSION, artifacts=artifacts, output_dir=self.path / "dist"))


if __name__ == "__main__":
    unittest.main()
