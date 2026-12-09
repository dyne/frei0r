# Grading compatibility contracts

The main CTest suite registers `grading-*`. A standalone build needs no optional
graphics libraries or dynamic loader:

```sh
cmake -S test/grading -B build-grading -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-grading --parallel 4
ctest --test-dir build-grading --output-on-failure --no-tests=error
```

Use `-G "NMake Makefiles"` in an MSVC developer command prompt. The Windows
workflow also builds and runs this project. Windows-target cross compilation
is separate from Windows execution and MSVC/NMake verification.

The fixtures use typed parameters, constructor defaults, successive changes,
fresh-instance comparisons, unchanged inputs, alpha and in-place output.
Frames are 32×24 and 321×240; the odd width exercises tails and split previews.
Curves covers all channels, both luma formulas, two through five control points,
graph on/off transitions, graph positions, and ordinary/Bézier splines.
`grading-curves-lifetime` repeats those transitions. Leak instrumentation can be
enabled on its translation units without changing production build flags:

```sh
cmake -S test/grading -B build-grading-asan -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS="-fsanitize=address -fno-omit-frame-pointer" \
  -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address
cmake --build build-grading-asan --target grading-curves
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
  build-grading-asan/grading-curves --lifetime
```

`--dump PATH` retains complete frame bytes in the fixture's declared
size/phase/separate/in-place order. `GRADING_PLUGIN_SOURCE` selects an immutable
source snapshot while retaining the same driver. `GRADING_PLUGINS` can restrict
the selected effects.

## Provenance and disposition

The portable baseline is upstream `72dabf9034afa956cd7403cc8aca3bb9fcab7e11`.
Curves, Balanc0r and coloradj_RGB were reviewed from
[PR #339](https://github.com/dyne/frei0r/pull/339), pinned at
`65d363d0e5881021fc3045d5931e75207d339a80`. The other five effects were reviewed
from [PR #341](https://github.com/dyne/frei0r/pull/341), pinned at
`b33e0c9d085cd2389036b20ffb32bde376d11b3d`.

| Effect | Disposition |
|---|---|
| Curves | Isolate the temporary-point lifetime repair: use at most ten stack values only when drawing the graph. Keep the upstream color-transform kernels; the broader performance rewrite lacks established portable parity. |
| Balanc0r | Retain channel LUTs with byte-aware input/output, preserving constructor behavior and setter refresh. |
| coloradj_RGB | Retain constant hoisting, saved input words and guarded SSE2 alpha blending. Use byte-aware portable loops and exact division by 255. |
| ColorEnhance | Keep upstream. The proposal's portable output differs; no approximate OkLab kernel is retained. |
| Hueshift0r | Retain guarded SSE2; preserve upstream byte-wise matrix arithmetic on portable targets. |
| SOP/Sat | Retain LUT invalidation and guarded SSE2; preserve upstream byte-wise saturation arithmetic on portable targets. |
| Sigmoidaltransfer | Keep upstream: the proposed packed-channel path does not preserve portable output, and a repaired measured gain is unproven. |
| Three-point balance | Retain cached LUTs, stack coefficient calculation and row spans, with byte-aware channel access. |

The original coloradj_RGB packed-word implementation also misinterprets RGBA
bytes on big-endian targets and overwrites input channels during in-place
updates. The repaired contract preserves byte 3 as alpha and makes in-place
output equal separate-buffer output. An independent byte-addition/alpha oracle
checks this. For complete big-endian LUT comparisons, `--word-reference --dump
PATH` reverses input/output bytes around the unchanged upstream word kernel;
its historical alias failures are retained separately.

ColorEnhance's upstream initializer returns zero without allocating resources.
The fixture explicitly exercises its existing renderer; no initializer or
optimization change is included for that effect.

All retained paths have complete native/scalar/s390x frame comparisons. Private
task evidence retains immutable source pins, sanitizer failures and passes,
paired Release measurements, constructor/setup costs, noise and per-effect
decisions. No QEMU timing is treated as native hardware performance evidence.
