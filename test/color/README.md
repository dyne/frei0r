# Color compatibility contracts

Run the six contracts through the main CTest project, or independently:

```sh
cmake -S test/color -B build-color -DCMAKE_BUILD_TYPE=Release
cmake --build build-color
ctest --test-dir build-color --output-on-failure --no-tests=error
```

`COLOR_PLUGIN_SOURCE` selects an immutable source tree for reference comparisons.
`COLOR_PLUGINS` can select individual modules. `color-NAME --dump PATH` saves
each complete output frame with its dimensions, scenario, frame number and
buffer mode. Compare these files byte for byte within the same architecture;
floating point contraction in an existing portable path can differ across CPUs.

The fixture uses 1x1, 3x1, 7x1, 32x24 and 321x240 frames. These cover scalar
tails, vector loops and ordinary images. Every frame checks input preservation,
alpha bytes including zero and 255, and exact in-place output against a separate
persistent instance. Stateless cases compare changed parameters with a fresh
instance, including restoration of constructor settings. Independent ordered-byte
references check Colordistance's distance arithmetic, Luminance's integer
weights and Equaliz0r's channel histograms and cumulative mapping.

Colorize cases exercise zero/full saturation, hue boundaries, lightness changes
and defaults. Colortap visits all eight tables, the unknown-name fallback and
repeated table changes. Normaliz0r uses channel-specific extrema and flat frames,
inverted output ranges, zero/intermediate/full strength and independence changes.
Its unsmoothed cases support fresh-instance comparisons. Its temporal cases use
160 varying frames on small images, crossing the 128-frame ring boundary, then
change the window to eight frames and change strength/independence. A larger
image runs 20 temporal frames. The original history behavior on window changes
is retained and compared against the immutable upstream implementation.

The candidate originates in PR #344, pinned at
`aaac14c455b6157604076faee60ec99386cfe1b5`, against upstream
`72dabf9034afa956cd7403cc8aca3bb9fcab7e11`. Colordistance and Luminance use
guarded SSE2 with ordered-byte scalar tails. Colorize keeps the original byte
arithmetic as its portable fallback and uses the guarded x86 kernel. Colortap,
Equaliz0r and Normaliz0r retain the upstream implementation: their repaired
proposals passed byte comparisons, but measured gains did not exceed the
corresponding worst observed control noise in all workloads. Those repaired
source snapshots, passing captures and uncertain timings remain in the task
evidence. No alias-specific qualifiers are required.

Native and s390x reference captures, historical failures from the pinned proposal
and matched throughput measurements belong to the task evidence manifest. The
normalization timing preset repeats one fixed frame through its history; the
varying-history contract establishes correctness independently. Timing gains
apply to the recorded workload, compiler and host. Windows-target compilation
uses the task-local MinGW C/C++ toolchain; MSVC/NMake and execution on Windows
remain separate, pending checks. The Windows workflow registers the standalone
project for that later runner.
