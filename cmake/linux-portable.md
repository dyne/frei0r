# frei0r Linux portable static bundle

Choose the directory that matches the target of your musl compiler.

| Directory | Compiler target |
| --- | --- |
| `x86_64` | `x86_64-linux-musl` |
| `arm_64` | `aarch64-linux-musl` |
| `arm_hf` | `arm-linux-musleabihf` |
| `riscv_64` | `riscv64-linux-musl` |

Use the [Dyne musl SDK](https://github.com/dyne/musl/releases) version recorded
in the target directory's `manifest.json`. The SDK supplies the static Cairo
libraries, their transitive dependencies, and the target C and C++ runtimes.
The portable archive supplies the frei0r library, headers, and metadata.

## Linking a host

For example, from the extracted archive root, set `target` to an absolute path
to the chosen directory and `sdk_target` to the corresponding SDK library
prefix, such as `/path/to/dyne/aarch64-linux-musl`. Set `CC` and `CXX` to the
matching compilers in the SDK's `gcc-musl/bin` directory.

```sh
export PKG_CONFIG_PATH= PKG_CONFIG_SYSROOT_DIR=
export PKG_CONFIG_LIBDIR="$target/lib/pkgconfig:$sdk_target/lib/pkgconfig:$sdk_target/share/pkgconfig"
"$CC" $(pkg-config --static --cflags frei0r-bundle) -c host.c -o host.o
"$CXX" -static host.o $(pkg-config --static --libs frei0r-bundle) -o host
```

Use SDK and package directories without spaces for these shell examples.
For automated builds, pass the target pkg-config flags through your build
system. The C++ driver links the C++ runtime used by some plugins. Run the
result on the matching Linux target.

## Machine-readable metadata

The root `manifest.json` indexes the per-target manifests and records omitted
plugins and the reason for each omission. Each target manifest identifies the
library, headers, pkg-config file, SDK hash, catalog, and extractor source.
Paths in a target manifest are relative to that target's directory.

`plugins.json` is the complete, shared release catalog (schema version 2),
generated once before packaging and copied unchanged into every release
archive. It has ABI `enum_values` and a `plugins` array sorted by canonical ID.
Entries supply names, authors, explanations, frei0r and plugin versions,
plugin kinds, pixel formats, available frame callbacks, and all parameter
indices, types, names, and explanations. Integer enum values match
`include/frei0r.h`.

The catalog also describes optional plugins absent from a portable bundle.
Each target's `plugin-inventory.json` lists the IDs included in that bundle
and their registry indices. Descriptor sizes are target-specific and must be
queried from the linked bundle. The archive root also contains the complete
shared `plugins.json` for applications that only need to search metadata.

## Querying a linked bundle

Include `<frei0r/bundle.h>`. Enumerate descriptors with
`f0r_bundle_plugin_count()` and `f0r_bundle_plugin_by_index()`, or select a
specific ID with `f0r_bundle_plugin_by_id()`. Check the descriptor size and
version and call `init()` before querying `get_plugin_info()` and
`get_param_info()`. The packaged `tools/frei0r-bundle-metadata.c` is a
complete C example. Compile it in place of `host.c` to inspect the live
bundle's metadata and target-specific descriptors; releases reuse the shared
catalog instead of regenerating metadata for each architecture.

To obtain a parameter's default at the dimensions used by the host, call
`construct(width, height)` and then `get_param_value()` before setting any
parameters. To get its current value, query the live instance with the same
callback. Use the storage type from `frei0r.h` for the parameter's enum and
copy borrowed string values when retaining them. Call `destruct()` on every
instance before `deinit()`. The ABI describes normalized parameter storage.
Consult the explanation strings for plugin-specific units, choices, and
mappings.
