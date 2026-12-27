# Release plugin catalog

The release workflow extracts metadata once from the complete native Linux
build, including optional OpenCV, Cairo, GAVL, and OpenGL plugins. All binary
archives reuse the resulting `plugins.json` unchanged. The other build jobs
wait for the Linux build and catalog artifact before preparing packages.

`plugins.json` uses schema version 2. It contains the release `version`, ABI
`enum_values`, and a `plugins` array sorted by canonical ID. Each entry has
`id`, `module_name` (without a platform suffix), `name`, `author`, `explanation`,
`plugin_type`, `color_model`, `frei0r_version`, `major_version`, `minor_version`,
`update`, `update2`, `num_params`, and `parameters`. Each parameter has `index`,
`name`, `type`, and `explanation`. Strings are UTF-8; optional explanations may
be null. Numeric type values match `include/frei0r.h`.

The complete catalog includes optional plugins absent from some packages.
Read `plugin-inventory.json` to determine which IDs the package actually
contains. Native inventory entries supply a relative binary `path`; bundle
entries supply their registry `index`. The portable Linux archive has a
complete catalog at its root and a catalog and inventory in each architecture
directory. A package fails validation if any included plugin is missing from
the shared catalog, or if its catalog comes from another release version.

The catalog deliberately omits architecture-specific descriptor sizes and
registry indices. These must be queried from the linked bundle or read from
the package inventory. This differs from the original portable-only version 1
catalog, which described one particular bundle and mixed ABI layout with
searchable metadata. The packaged C metadata example still demonstrates how
to query a live bundle's descriptor information.

For parameters, the frei0r ABI exposes names, types, and explanations. Defaults
and current values depend on an instance; applications can query those with
`construct()` and `get_param_value()` at their chosen frame dimensions.

To reproduce extraction on a complete native build:

```sh
python3 cmake/release_catalog.py generate \
  build/frei0r-plugin-inventory.tsv release-catalog/plugins.json 3.9.3
```

Packaging uses the `install` subcommand, which copies the catalog and records
the package inventory without loading or initializing any plugins.
