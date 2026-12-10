# Partik0l

## Appearance

- `color` tints the core and aura. The default is white.
- `core size` sets the radius of the bright center. The default is 0.2.
- `aura size` sets how far the glow fades beyond the core. The default is 0.8.

Both sizes range from 0 to 1 and pulse with the particles. Set the aura to
zero for a hard edge or the core to zero for a soft spot. The generator
clears the background to transparent on every frame. It outputs straight
alpha, so the tint stays consistent as the glow fades over another layer.

## Paths

Set the optional text parameter `path` to two expressions separated by
`;`. The first gives the horizontal position and the second gives the vertical
position. Each coordinate uses −1 to 1, with 0 at the center. Positive y
moves down. Values outside that range are clipped to the edge of the frame.

- `a` is the particle's angle in radians, distributed evenly from 0 to 2π.
- `t` is the host time in seconds.
- Use decimal numbers, `pi`, `tau` (one full turn), parentheses, unary signs,
  and `+`, `-`, `*`, or `/` with standard arithmetic precedence.
- `sin(x)`, `cos(x)`, and `tan(x)` take radians. `atan2(y,x)` returns a
  direction in radians.
- `floor(x)` rounds down and `fract(x)` wraps into a phase from 0 up to 1.
  `abs(x)`, `sqrt(x)`, and `pow(base,exponent)` shape curves.
- `min(a,b)`, `max(a,b)`, and `clamp(x,lo,hi)` limit values. Put the lower
  bound first when clamping.
- `mix(from,to,weight)` interpolates linearly. Weights outside 0–1
  extrapolate. `smoothstep(lo,hi,x)` eases from 0 at `lo` to 1 at `hi`
  and requires `lo < hi`.

An ellipse with particles flowing around it

```text
0.8*cos(a+t); 0.6*sin(a+t)
```

A figure that changes shape over time

```text
0.75*sin(3*a+t); 0.65*cos(2*a-t)
```

Particles traverse a wave and wrap around after four seconds

```text
2*fract(a/tau+t/4)-1; 0.5*sin(tau*fract(a/tau+t/4))
```

An ellipse whose width changes smoothly in alternating one-second beats

```text
mix(0.3,0.85,smoothstep(0,1,1-abs(2*fract(t/2)-1)))*cos(a); 0.55*sin(a)
```

Clear `path` to return to the built-in blossom. Invalid or overlong expressions
also use the blossom. If a valid expression has no finite result for a particle
at a given frame, for example because of division by zero, that particle is
skipped for the frame. The plugin evaluates only the supported math operations.
