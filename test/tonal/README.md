# Tonal compatibility contracts

The main CTest suite includes `tonal-*`. The same tests can be built without
optional graphics libraries or a dynamic loader:

```sh
cmake -S test/tonal -B build-tonal -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-tonal --parallel 4
ctest --test-dir build-tonal --output-on-failure --no-tests=error
```

On an MSVC developer command prompt, use `-G "NMake Makefiles"`. The Windows
workflow builds and runs this project after its ordinary module build.

The tests cover constructor defaults, identity settings, changes and restoration
of parameters, RGB quantization, alpha, unchanged input and in-place updates.
Short and odd lengths exercise SIMD tails. Levels additionally covers every
channel, histogram on/off, equal input endpoints and zero gamma; Tint0r uses
typed color parameters and intermediate tint amounts. Histogram overlays keep
their historical in-place behavior, which is covered by differential captures.
`--dump PATH` writes all named outputs for complete byte comparisons. The
standalone `TONAL_PLUGIN_SOURCE` option can select an immutable source snapshot
while retaining the same test driver.

## Optimization provenance and disposition

The baseline is upstream `72dabf9034afa956cd7403cc8aca3bb9fcab7e11`.
Levels comes from [PR #337](https://github.com/dyne/frei0r/pull/337), pinned at
`9f39de30553b312cc32df1672d84b3a8d6d5b4ac`. Gamma, Brightness, Contrast0r,
Invert0r, bw0r and Tint0r come from
[PR #340](https://github.com/dyne/frei0r/pull/340), pinned at
`78626840ae6b1a6f5b743bee3a83b977bd02568f`.

| Effect | Disposition |
|---|---|
| Gamma | Retain packed LUTs, constructing their words and alpha mask from ordered bytes. |
| Levels | Retain LUT invalidation and channel-specialized loops only with the histogram disabled; preserve the upstream histogram path and remove `restrict` to preserve in-place calls. |
| Saturat0r | Keep the upstream byte-wise path. Reject #337's fixed-point conversion: the product-only check does not preserve fused multiply-add rounding at integer boundaries on s390x. |
| Brightness | Retain identity copy and guarded SSE2 paths, with the original LUT fallback. |
| Contrast0r | Retain identity copy and guarded SSE2 paths, with the original LUT fallback and parameter quantization. |
| Invert0r | Retain guarded SSE2 and native-word XOR using an ordered-byte mask. |
| bw0r | Retain guarded SSE2 and write the fallback as bytes. The upstream fallback also misplaced alpha on big-endian machines; its RGBA descriptor and the independent byte reference determine the corrected output. |
| Tint0r | Retain the float lookup and guarded SSE2 path with the original scalar precision and truncation. |

Each retained effect has byte comparisons against its upstream baseline on
x86-64 and s390x, and enabled-versus-scalar comparisons. Saturat0r and Tint0r
already have some target-dependent floating-point rounding in the baseline;
the changes preserve each target's baseline output. No cross-target identity
is claimed for those pre-existing cases.

Matched Release timings use 720p and 1080p, constructor defaults and named
active presets, nine alternating process pairs, eight warmups and 64 measured
updates per sample. Two candidate repetitions follow an equal-source control;
all raw samples, medians, spreads, construction/setup costs and provenance are
retained with the private task evidence. Observed frame-time median reductions
range from about 23% for Gamma to 92–95% for Invert0r. Brightness, Contrast0r,
bw0r, Levels and Tint0r have measured active-preset benefits. The original
full Levels proposal had an uncertain default-1080p gain against a 29.38%
control outlier, so its histogram optimization was restored to upstream.
No outliers are discarded or confidence intervals inferred.

Local Windows-target coverage compiles and links all eight contracts as x86-64
PE executables with MinGW GCC. MSVC/NMake and Windows execution require the
Windows runner and remain separate verification gates.
