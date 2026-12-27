#!/usr/bin/env python3
"""Extract a release catalog once, then reuse it without loading target plugins."""

import argparse
import ctypes
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys


# Layouts and enum values from include/frei0r.h, not C++ host wrapper classes.
class PluginInfo(ctypes.Structure):
    _fields_ = [(name, ctypes.c_char_p) for name in ("name", "author")] + [
        (name, ctypes.c_int) for name in (
            "plugin_type", "color_model", "frei0r_version", "major_version",
            "minor_version", "num_params")
    ] + [("explanation", ctypes.c_char_p)]


class ParamInfo(ctypes.Structure):
    _fields_ = [("name", ctypes.c_char_p), ("type", ctypes.c_int),
                ("explanation", ctypes.c_char_p)]


ENUMS = {
    "plugin_type": dict(zip(("F0R_PLUGIN_TYPE_FILTER", "F0R_PLUGIN_TYPE_SOURCE",
                            "F0R_PLUGIN_TYPE_MIXER2", "F0R_PLUGIN_TYPE_MIXER3"), range(4))),
    "color_model": dict(zip(("F0R_COLOR_MODEL_BGRA8888", "F0R_COLOR_MODEL_RGBA8888",
                            "F0R_COLOR_MODEL_PACKED32"), range(3))),
    "parameter_type": dict(zip(("F0R_PARAM_BOOL", "F0R_PARAM_DOUBLE", "F0R_PARAM_COLOR",
                               "F0R_PARAM_POSITION", "F0R_PARAM_STRING"), range(5))),
}


def write_json(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def extract_plugin(path, plugin_id):
    plugin = ctypes.CDLL(str(path.resolve()), mode=os.RTLD_LOCAL | os.RTLD_NOW)
    plugin.f0r_init.argtypes = []
    plugin.f0r_init.restype = ctypes.c_int
    plugin.f0r_deinit.argtypes = []
    plugin.f0r_deinit.restype = None
    plugin.f0r_get_plugin_info.argtypes = [ctypes.POINTER(PluginInfo)]
    plugin.f0r_get_plugin_info.restype = None
    plugin.f0r_get_param_info.argtypes = [ctypes.POINTER(ParamInfo), ctypes.c_int]
    plugin.f0r_get_param_info.restype = None
    # Match the existing registry contract: some legacy no-op init functions
    # return zero. Query metadata only; no effect instance or graphics is needed.
    plugin.f0r_init()
    try:
        info = PluginInfo()
        plugin.f0r_get_plugin_info(ctypes.byref(info))
        if not 0 <= info.num_params <= 10000:
            raise ValueError(f"Invalid parameter count for {plugin_id}")
        result = {}
        for field in ("name", "author", "explanation"):
            value = getattr(info, field)
            result[field] = value.decode("utf-8") if value is not None else None
        result.update({field: getattr(info, field) for field, kind in PluginInfo._fields_
                       if kind is ctypes.c_int})
        result.update(id=plugin_id, module_name=path.stem,
                      update=hasattr(plugin, "f0r_update"),
                      update2=hasattr(plugin, "f0r_update2"), parameters=[])
        for index in range(info.num_params):
            param = ParamInfo()
            plugin.f0r_get_param_info(ctypes.byref(param), index)
            result["parameters"].append({
                "index": index, "type": param.type,
                "name": param.name.decode("utf-8") if param.name is not None else None,
                "explanation": param.explanation.decode("utf-8")
                if param.explanation is not None else None,
            })
        return result
    finally:
        plugin.f0r_deinit()


def validate_catalog(catalog, version):
    if (catalog["schema_version"] != 2 or catalog["version"] != version
            or catalog["enum_values"] != ENUMS or not catalog["plugins"]):
        raise ValueError("Missing or mismatched release catalog")
    ids, modules = set(), set()
    for plugin in catalog["plugins"]:
        params = plugin["parameters"]
        if (not plugin["id"] or plugin["id"] in ids
                or not plugin["module_name"] or plugin["module_name"] in modules
                or not isinstance(plugin["name"], str) or not plugin["name"]
                or plugin["plugin_type"] not in ENUMS["plugin_type"].values()
                or plugin["color_model"] not in ENUMS["color_model"].values()
                or plugin["num_params"] != len(params)
                or any(param["index"] != i or not isinstance(param["name"], str)
                       or param["type"] not in ENUMS["parameter_type"].values()
                       for i, param in enumerate(params))):
            raise ValueError(f"Invalid catalog entry: {plugin['id']}")
        # Require all metadata, even nullable optional strings, to survive reuse.
        for field in ("author", "explanation", "frei0r_version", "major_version",
                      "minor_version", "update", "update2"):
            plugin[field]
        for param in params:
            param["explanation"]
        ids.add(plugin["id"])
        modules.add(plugin["module_name"])
    return ids


def read_catalog(path, version):
    catalog = json.loads(path.read_text(encoding="utf-8"))
    validate_catalog(catalog, version)
    return catalog


def generate(inventory, output, version):
    rows = [line.split("\t") for line in inventory.read_text(encoding="utf-8").splitlines()]
    if not rows or any(len(row) != 2 or not row[0] or not Path(row[1]).is_file() for row in rows):
        raise ValueError("The configured plugin inventory is empty, incomplete, or not built")
    if len({row[0] for row in rows}) != len(rows):
        raise ValueError("Duplicate ID in the configured plugin inventory")
    plugins = []
    for plugin_id, filename in sorted(rows):
        # Isolate plugin initialization and native globals; a crash, missing DLL,
        # timeout, or malformed result fails generation before packaging starts.
        run = subprocess.run([sys.executable, __file__, "extract", filename, plugin_id],
                             check=True, capture_output=True, encoding="utf-8", timeout=60)
        records = [line.removeprefix("FREI0R_METADATA:") for line in run.stdout.splitlines()
                   if line.startswith("FREI0R_METADATA:")]
        if len(records) != 1:
            raise ValueError(f"Missing metadata for {plugin_id}")
        plugins.append(json.loads(records[0]))
    catalog = {"schema_version": 2, "version": version,
               "enum_values": ENUMS, "plugins": plugins}
    validate_catalog(catalog, version)
    output.parent.mkdir(parents=True, exist_ok=True)
    write_json(output, catalog)
    print(f"Generated the shared release catalog for {len(plugins)} plugins")


def bundle_ids(cache):
    match = re.search(r"^FREI0R_BUNDLE_RESOLVED_TARGETS:INTERNAL=(.+)$",
                      cache.read_text(encoding="utf-8"), re.M)
    if not match:
        raise ValueError("Missing configured bundle inventory")
    return match[1].split(";")


def install_catalog(source, destination, version, *, modules=None, ids=None):
    catalog = read_catalog(source, version)
    known = {plugin["id"] for plugin in catalog["plugins"]}
    if modules is not None:
        by_module = {plugin["module_name"]: plugin["id"] for plugin in catalog["plugins"]}
        binaries = sorted(path for path in modules.rglob("*")
                          if path.is_file() and path.suffix in (".so", ".dll", ".dylib"))
        missing = [path.name for path in binaries if path.stem not in by_module]
        if missing:
            raise ValueError(f"Package binaries absent from shared catalog: {missing}")
        ids = [by_module[path.stem] for path in binaries]
        entries = [{"id": plugin_id, "path": path.relative_to(modules).as_posix()}
                   for plugin_id, path in zip(ids, binaries)]
    else:
        entries = [{"id": plugin_id, "index": index} for index, plugin_id in enumerate(ids)]
    if not ids or len(ids) != len(set(ids)) or not set(ids) <= known:
        raise ValueError("Package plugins are empty, duplicated, or absent from the shared catalog")
    destination.mkdir(parents=True, exist_ok=True)
    target = destination / "plugins.json"
    if source.resolve() != target.resolve():
        shutil.copyfile(source, target)
    write_json(destination / "plugin-inventory.json", {
        "schema_version": 1, "version": version, "catalog": "plugins.json", "plugins": entries,
    })
    return ids


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    gen = commands.add_parser("generate")
    gen.add_argument("inventory", type=Path)
    gen.add_argument("output", type=Path)
    gen.add_argument("version")
    extract = commands.add_parser("extract")
    extract.add_argument("plugin", type=Path)
    extract.add_argument("id")
    install = commands.add_parser("install")
    install.add_argument("catalog", type=Path)
    install.add_argument("destination", type=Path)
    install.add_argument("version")
    selection = install.add_mutually_exclusive_group(required=True)
    selection.add_argument("--modules", type=Path)
    selection.add_argument("--bundle-cache", type=Path)
    args = parser.parse_args()
    if args.command == "extract":
        print("FREI0R_METADATA:" + json.dumps(extract_plugin(args.plugin, args.id)))
    elif not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", args.version):
        parser.error("version must be SemVer without a leading v")
    elif args.command == "generate":
        generate(args.inventory, args.output, args.version)
    else:
        ids = bundle_ids(args.bundle_cache) if args.bundle_cache else None
        installed = install_catalog(args.catalog, args.destination, args.version,
                                    modules=args.modules, ids=ids)
        print(f"Reused shared catalog; inventoried {len(installed)} package plugins")


if __name__ == "__main__":
    main()
