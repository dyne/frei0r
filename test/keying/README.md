The keying contracts use the ordered RGBA8888 bytes defined in `frei0r.h`.
Premultiply deliberately retains the original division by 256, including for
opaque alpha. Unpremultiply preserves RGB at alpha 0 and 255; at other alpha
values it divides `color * 256` by alpha, truncates, and clamps to 255.
The 256x256 frame enumerates all 65,536 color/alpha pairs in each RGB channel.
Mode switches, separate and identical buffers, and allocation guards are checked.

Bluescreen uses squared RGB distance, the original inner and outer threshold
comparisons, the original integer transition band, and alpha inversion. Its
historical packed-word implementation preserved RGB and alpha in separate
buffers on little endian, but interpreted bytes differently on big endian.
It also overwrote input before calculating distance and alpha for identical
buffers. The normal oracle checks the declared RGBA layout and identical-buffer
results; `--word-reference` exists only to identify the historical discrepancy.

The first three sizes are valid frei0r dimensions. The 321x241 case is an
additional implementation probe for vector tails, outside the API's promised
multiples-of-eight dimensions. It does not expand the public dimension contract.

These tests support native and s390x standalone builds, for example:

```
cmake -S test/keying -B build-keying -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-keying
ctest --test-dir build-keying --output-on-failure --no-tests=error
```

Set `KEYING_PLUGIN_SOURCE` to an immutable comparison tree to run this same
fixture against another source revision. `--dump FILE` writes named raw frames
for comparisons; keep captures outside the source tree. The retained SIMD and
reciprocal algorithms originate in Quantum-Quasar's PR #344, pinned at
`aaac14c455b6157604076faee60ec99386cfe1b5`:
https://github.com/dyne/frei0r/pull/344.

`modes.c` covers the five plugins from PR #342, pinned at
`48e5ef0c4d523a870e53a5355ad3388d4b276a50`:
https://github.com/dyne/frei0r/pull/342. It uses typed color and string parameters,
compares reused instances with freshly configured instances, checks repeated
updates and unchanged inputs, and retains separate and identical-buffer frames.
The dimensions 32x24, 72x40 and 136x72 cover complete and partial 256-pixel
selection tiles, row borders, and alpha discontinuities across tiles and rows.
All three dimensions meet the API's multiples-of-eight requirement.

The mode sets include all selection subspaces, shapes, edge modes, alpha
operations and inversion; all four spill masks, pairs of RGB operations, mask
preview and mask-to-alpha flags; all alpha operations and preview modes with
input/output alpha; all four spot shapes and five composition operations; and
all five gradient composition operations. Several coordinated presets exercise
position, tilt, transition, threshold and repeated neighborhood iterations.
Gradient also runs at 1280x720 to detect a changed intermediate rounding order
that small-frame comparisons missed; its coordinate expression retains the
original ordering before conversion to an alpha byte.
Scratch comparisons use exact named frames against immutable upstream sources
on native and s390x targets, plus forced scalar and enabled SIMD builds.

The old alpha0ps input-alpha preview has different identical-buffer results
because its input alpha has already been replaced. The fixture records those
288 cases instead of asserting alias equivalence; differential captures check
that their historical output is preserved. Ordinary image/alpha modes and
output-alpha previews retain the usual alias comparison. The old alphagrad
uses the native word's high byte for alpha on s390x; its corrected byte layout
is compared with the portable RGBA result, with that discrepancy retained in
the comparison evidence.

On Linux with GNU or Clang, test-only linker wrappers count successful plugin
allocation requests and requested bytes. `--allocations FILE` records first
and repeated updates for every case. Counts exclude libc internals and do not
measure allocator overhead or resident pages. Alpha0ps and spill cache their
neighborhood scratch after first use; selection uses a fixed 1 KiB stack mask;
the gradient cache stores one byte per pixel instead of four. The wrappers
and their accounting do not enter plugin modules or bundles.

Spill retains its original multipass numerical path with cached frame and mask
buffers. The proposed fused path changed one green byte in an outward-edge,
desaturation-plus-luma case on s390x. Its allocation and arithmetic changes are
evaluated separately so buffer reuse does not require that output change.
