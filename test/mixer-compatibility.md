# Two-input blend compatibility

The eight RGBA8888 mixers in [PR #338](https://github.com/dyne/frei0r/pull/338)
have no adjustable parameters. The reference is upstream
`72dabf9034afa956cd7403cc8aca3bb9fcab7e11`. The proposals for block
processing and reciprocal tables came from
`4be796fdd385093d897e2f1fa623b72d7c1979f4`, followed by the qualifier
change in `ba016a627cecdb0c24dd76cdba96224b323ef7eb`.

Run the eight module tests from a native build with

```sh
ctest --test-dir "$build" --output-on-failure --no-tests=error \
  -R '^pixel-compatibility-(alphaover|difference|divide|hardlight|multiply|overlay|screen|softlight)$'
```

The fixture compares all four output bytes with an independent scalar
reference, checks that a separate output preserves the inputs, and compares
both exact output aliases with the separate result. Four phases at 8×8,
32×24, and 320×240 exercise transparent, translucent, and opaque inputs.
Four more phases at 256×256 cover every pair of byte values in each channel,
including every pair of alphas. The six channel blend modes and divide use
the lesser input alpha. Alphaover uses its historical rounded alpha formula
and integer division for the reference colors.

The ABI specifies positive dimensions divisible by eight and a 16-byte
frame alignment. The smallest supported frame already contains sixteen
four-pixel blocks. As a supplemental comparison, the implementations also
matched the baseline at 1×1, 5×1, 6×1, 7×1, and 17×1. Aligned forward and
backward overlaps at offsets of 4 and 16 pixels were compared with the
baseline's forward traversal on 8×8 and 24×16 frames. The two exact alias
directions matched a separate output for all eight modes.

The divide table reproduces integer division for all 65,536 ordered byte
pairs before clamping. For alphaover, the numerator is at most 65,025. The
reciprocal was compared with integer division at every numerator from zero
through that bound and every nonzero byte divisor. Zero output alpha yields
black. These arithmetic checks complement calls through the plugin ABI on
x86-64, a forced scalar build, and big-endian s390x under QEMU.

## Frame timing

The table gives the reduction in median paired frame time for the retained
implementations. Each range spans two independent runs at 1280×720 and
1920×1080 on an AMD Ryzen 7 PRO 8700GE using GCC Release builds. Each run
used nine alternating baseline/candidate process pairs, eight warm-up frames
and 64 timed frames per process. Aliased inputs were restored before each
timed call. Separate equal-revision pairs measured the noise for each
combination of mixer, frame size and buffer mode.

| Mixer | Separate output | Output equals input 1 | Output equals input 2 |
|---|---:|---:|---:|
| alphaover | 15.3–15.7% | 14.6–15.4% | 14.9–15.5% |
| difference | 82.7–90.2% | 64.7–80.0% | 54.0–79.8% |
| divide | 53.4–56.9% | 52.7–57.2% | 52.3–57.2% |
| hardlight | 78.0–80.9% | 42.6–54.5% | 43.8–50.4% |
| multiply | 78.2–84.9% | 65.6–76.0% | 64.3–76.2% |
| overlay | 29.8–30.1% | 11.6% | 11.8% |
| screen | 72.8–85.6% | 72.8–80.9% | 75.8–81.0% |
| softlight | 59.4–62.8% | 79.3–80.3% | 79.9–81.0% |

Every measured pair favored the retained implementation, and both median gains
exceeded the corresponding control's central spread. Overlay and alphaover were
confirmed on dedicated cores after other builds and tests had finished because
the initial controls or candidate pairs were affected by timing variation.

## Compositor and blend modes from PR #343

The 15 modules in [PR #343](https://github.com/dyne/frei0r/pull/343) were
compared with the same upstream reference. The proposed series ends at
`c2ca426cce7b987d89cc53a60b1628616ca694ab`. The saturated byte kernels came
from `22d42fd71da0`, blend and composition arithmetic from `c9adf4f4f587`,
burn and dodge tables from `3a921d0b5bcc`, and the four Porter–Duff kernels
from `c2ca426cce7b`.

Alphaatop, alphain, alphaout and alphaxor now store red, green, blue and
alpha in byte order on the scalar path. The guarded x86 SSE2 path loads the
input block before writing the destination. The same scalar byte-reference
fixture covers native SSE2, forced scalar, and big-endian s390x. It exercises
every pair of input alphas and every pair of values in each color lane.
Blend and xfade0r also exercise parameter changes, endpoints and restoration
of their defaults. Xfade0r retains its BGRA8888 descriptor and divides all
four interpolated bytes by 256. Blend uses 255.

The 24-bit reciprocal matched direct division for 16,581,630 numerator and
divisor combinations, and the 26-bit reciprocal matched for 33,163,005.
Burn uses a 1 KiB reciprocal table. Its proposed 64 KiB table produced a
slower separate-buffer sample at 720p. Dodge retained its 64 KiB table
after the exhaustive byte-pair check and matched timings.

These are percentage reductions in paired frame time from the two
resolutions, two timing runs, and, for blend and xfade0r, the default
and 0.3125 parameter settings. The xfade0r row records the proposed SSE2
loop. Ten of its twelve workloads had overlapping timings or gains within
control noise, so the existing `std::transform` implementation was restored.

| Mixer | Separate output | Output equals input 1 | Output equals input 2 | Disposition |
|---|---:|---:|---:|---|
| addition | 79.6–92.3% | 76.1–89.8% | 82.3–88.9% | Retained |
| addition_alpha | 73.3–81.8% | 76.9–81.8% | 77.8–82.1% | Retained |
| alphaatop | 62.2–63.9% | 63.0–64.3% | 63.3–64.1% | Retained |
| alphain | 40.8–41.2% | 40.3–41.5% | 38.9–42.0% | Retained |
| alphaout | 39.3–40.7% | 39.8–40.8% | 37.7–40.7% | Retained |
| alphaxor | 65.1–66.2% | 65.3–66.2% | 65.3–66.2% | Retained |
| blend | 77.4–83.6% | 83.4–87.9% | 85.2–88.2% | Retained |
| burn | 38.2–39.3% | 52.9–54.7% | 51.7–54.5% | Retained |
| composition | 86.3–87.7% | 74.8–75.7% | 75.0–75.4% | Retained |
| dodge | 23.4–49.4% | 60.3–62.6% | 61.8–63.2% | Retained |
| grain_extract | 83.9–92.9% | 85.8–91.0% | 86.5–91.2% | Retained |
| grain_merge | 81.2–92.9% | 84.7–91.5% | 86.6–91.1% | Retained |
| lighten | 81.8–91.3% | 81.0–86.7% | 76.3–87.0% | Retained |
| subtract | 83.6–94.9% | 77.8–87.0% | 79.9–86.7% | Retained |
| xfade0r | 0.1–11.6% | -1.5–11.7% | 1.5–10.9% | Upstream restored |
