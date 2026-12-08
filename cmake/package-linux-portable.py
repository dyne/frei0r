#!/usr/bin/env python3
"""Build each musl bundle and assemble the four targets into a release archive."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tarfile
import tempfile


SOURCE = Path(__file__).resolve().parents[1]
TARGETS = {
    "x86_64": ("x86_64-linux-musl", ()),
    "arm_64": ("aarch64-linux-musl", ("qemu-aarch64",)),
    "arm_hf": ("arm-linux-musleabihf", ("qemu-arm",)),
    "riscv_64": ("riscv64-linux-musl", ("qemu-riscv64",)),
}
LIBRARY = "lib/libfrei0r-bundle-static.a"
PKG_CONFIG = "lib/pkgconfig/frei0r-bundle.pc"
HEADERS = ("include/frei0r.h", "include/frei0r/bundle.h")
EXCLUDED = {
    "OpenCV is unavailable in the SDK": ["facebl0r", "facedetect"],
    "GAVL is unavailable in the SDK": ["rgbparade", "scale0tilt", "vectorscope"],
    "Requires runtime OpenGL/EGL loading": ["shadert0y"],
}


def run(*command, **kwargs):
    subprocess.run(command, check=True, **kwargs)


def capture(*command, **kwargs):
    return subprocess.check_output(command, encoding="utf-8", **kwargs).strip()


def write_json(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def copy(source, dest):
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, dest)


def build(args):
    triple, emulator = TARGETS[args.arch]
    cc, cxx = (Path(os.environ[name]).resolve() for name in ("CC", "CXX"))
    sdk_version, sdk_sha256 = (os.environ[name] for name in ("MUSL_VERSION", "MUSL_SHA256"))
    if not re.fullmatch(r"[a-f0-9]{64}", sdk_sha256):
        raise ValueError("MUSL_SHA256 must be the verified SDK archive digest")
    if capture(cc, "-dumpmachine") != triple or capture(cxx, "-dumpmachine") != triple:
        raise ValueError(f"{args.arch} requires target {triple}")
    toolchain = cc.parents[1]
    target_prefix = toolchain.parent / triple
    build_dir = args.build_dir.resolve()
    run(
        "cmake", "-S", SOURCE, "-B", build_dir, "-G", "Ninja",
        f"-DCMAKE_TOOLCHAIN_FILE={toolchain / 'settings.cmake'}",
        f"-DARCH={triple}", f"-DTOOLCHAIN_PREFIX={toolchain}", f"-DTARGET_PREFIX={target_prefix}",
        f"-DCCACHE={'ON' if shutil.which('ccache') else 'OFF'}", "-DFORCE_STATIC=ON",
        f"-DFREI0R_VERSION={args.version}", "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_TESTING=ON",
        "-DFREI0R_BUILD_BUNDLE=ON", "-DFREI0R_BUNDLE_PROFILE=all", "-DFREI0R_BUNDLE_PLUGINS=",
        "-DWITHOUT_CAIRO=OFF", "-DWITHOUT_OPENCV=ON", "-DWITHOUT_GAVL=ON", "-DWITHOUT_OPENGL=ON",
    )
    run("cmake", "--build", build_dir, "--parallel", str(args.jobs), "--target", "frei0r-bundle")
    run("ctest", "--test-dir", build_dir, "--output-on-failure", "--no-tests=error",
        "-R", "^frei0r-bundle-symbol-collisions$")

    with tempfile.TemporaryDirectory(prefix="portable-", dir=build_dir) as work:
        work = Path(work)
        package = work / "package"
        for header in HEADERS:
            copy(SOURCE / header, package / header)
        copy(build_dir / Path(LIBRARY).name, package / LIBRARY)
        metadata_source = package / "tools/frei0r-bundle-metadata.c"
        copy(SOURCE / "cmake/linux-portable-metadata.c", metadata_source)
        pc = package / PKG_CONFIG
        pc.parent.mkdir(parents=True)
        pc.write_text(
            "prefix=${pcfiledir}/../..\n\n"
            "Name: frei0r-bundle\nDescription: Static frei0r plugin bundle for Linux musl\n"
            f"Version: {args.version}\nRequires.private: cairo\n"
            "Libs: -L${prefix}/lib -lfrei0r-bundle-static\n"
            "Libs.private: -lstdc++ -pthread -lm\n"
            "Cflags: -I${prefix}/include\n", encoding="utf-8",
        )
        env = dict(os.environ, PKG_CONFIG_PATH="", PKG_CONFIG_SYSROOT_DIR="",
                   PKG_CONFIG_LIBDIR=os.pathsep.join(map(str, (
                       pc.parent, target_prefix / "lib/pkgconfig", target_prefix / "share/pkgconfig"
                   ))))
        cflags = shlex.split(capture("pkg-config", "--static", "--cflags", "frei0r-bundle", env=env))
        libs = shlex.split(capture("pkg-config", "--static", "--libs", "frei0r-bundle", env=env))

        def link(source, name):
            obj, executable = work / (name + ".o"), work / name
            run(cc, *cflags, "-c", source, "-o", obj)
            run(cxx, "-static", obj, *libs, "-o", executable)
            elf = capture("readelf", "-W", "-l", "-d", executable)
            if re.search(r"\b(INTERP|NEEDED)\b", elf):
                raise ValueError(f"{name} has a dynamic loader or shared-library dependency")
            return executable

        run(*emulator, link(SOURCE / "test/bundle-registry-contract.c", "registry-contract"))
        catalog = json.loads(capture(*emulator, link(metadata_source, "bundle-metadata")))
        ids = validate_catalog(catalog)
        cache = (build_dir / "CMakeCache.txt").read_text(encoding="utf-8")
        selected = re.search(r"^FREI0R_BUNDLE_RESOLVED_TARGETS:INTERNAL=(.+)$", cache, re.M)
        if not selected or ids != set(selected[1].split(";")):
            raise ValueError("Metadata registry disagrees with the configured plugin list")
        if any(ids.intersection(plugins) for plugins in EXCLUDED.values()):
            raise ValueError("The bundle includes a plugin listed as excluded")
        write_json(package / "plugins.json", catalog)
        write_json(package / "manifest.json", {
            "schema_version": 1, "version": args.version, "target": triple, "architecture": args.arch,
            "sdk_sha256": sdk_sha256, "sdk_version": sdk_version, "library": LIBRARY,
            "pkg_config": PKG_CONFIG, "headers": HEADERS, "catalog": "plugins.json",
            "metadata_extractor": "tools/frei0r-bundle-metadata.c", "plugin_count": len(ids),
        })
        shutil.copytree(package, args.output_dir)
    print(f"{triple}: linked and ran the static registry contract and catalog for {len(ids)} plugins")


def validate_catalog(catalog):
    if catalog["schema_version"] != 1 or not catalog["plugins"]:
        raise ValueError("Missing version 1 plugin catalog")
    enums = {name: set(values.values()) for name, values in catalog["enum_values"].items()}
    ids = set()
    for index, plugin in enumerate(catalog["plugins"]):
        parameters = plugin["parameters"]
        if (plugin["index"] != index or not plugin["id"] or plugin["id"] in ids
                or plugin["plugin_type"] not in enums["plugin_type"]
                or plugin["color_model"] not in enums["color_model"]
                or plugin["num_params"] != len(parameters)
                or any(param["index"] != i or param["type"] not in enums["parameter_type"]
                       for i, param in enumerate(parameters))):
            raise ValueError(f"Invalid catalog entry for {plugin['id']}")
        ids.add(plugin["id"])
    return ids


def pack(args):
    name = f"frei0r-{args.version}_linux-portable"
    args.output_dir.mkdir(parents=True, exist_ok=True)
    archive = args.output_dir / (name + ".tar.gz")
    with tempfile.TemporaryDirectory(dir=args.output_dir) as temp:
        root = Path(temp) / name
        manifests = {}
        registries = []
        for arch, (triple, _) in TARGETS.items():
            src = args.artifacts / f"release-linux-portable-{arch}"
            manifest = json.loads((src / "manifest.json").read_text(encoding="utf-8"))
            if (manifest["architecture"], manifest["target"], manifest["version"]) != (arch, triple, args.version):
                raise ValueError(f"Mismatched target manifest in {src}")
            catalog = json.loads((src / "plugins.json").read_text(encoding="utf-8"))
            ids = validate_catalog(catalog)
            if manifest["plugin_count"] != len(ids):
                raise ValueError(f"Mismatched plugin count in {src}")
            registries.append(ids)
            for path in (LIBRARY, PKG_CONFIG, *HEADERS, "tools/frei0r-bundle-metadata.c",
                         "manifest.json", "plugins.json"):
                copy(src / path, root / arch / path)
            manifests[arch] = f"{arch}/manifest.json"
        if any(ids != registries[0] for ids in registries[1:]):
            raise ValueError("Architecture plugin inventories differ")
        copy(SOURCE / "COPYING", root / "LICENSE.txt")
        copy(SOURCE / "cmake/linux-portable.md", root / "README.md")
        write_json(root / "manifest.json", {
            "schema_version": 1, "version": args.version, "platform": "linux-portable",
            "bundle_profile": "all", "sdk": "dyne/musl", "targets": manifests, "excluded": EXCLUDED,
        })
        with (root / "SHA256SUMS.txt").open("w", encoding="utf-8") as sums:
            for path in sorted(root.rglob("*")):
                if path.is_file() and path.name != "SHA256SUMS.txt":
                    digest = hashlib.sha256(path.read_bytes()).hexdigest()
                    print(f"{digest}  {path.relative_to(root)}", file=sums)
        pending = Path(temp) / archive.name
        with tarfile.open(pending, "w:gz") as tar:
            tar.add(root, arcname=name)
        pending.replace(archive)
    print(archive)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    build_parser = commands.add_parser("build")
    build_parser.add_argument("version")
    build_parser.add_argument("arch", choices=TARGETS)
    build_parser.add_argument("build_dir", type=Path)
    build_parser.add_argument("output_dir", type=Path)
    build_parser.add_argument("--jobs", default=4, type=int)
    pack_parser = commands.add_parser("pack")
    pack_parser.add_argument("version")
    pack_parser.add_argument("artifacts", type=Path)
    pack_parser.add_argument("output_dir", type=Path)
    args = parser.parse_args()
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", args.version):
        parser.error("version must be SemVer without a leading v")
    if args.command == "build":
        build(args)
    else:
        pack(args)


if __name__ == "__main__":
    main()
