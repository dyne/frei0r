# Partik0l paths

Set the optional text parameter `path` to two expressions separated by
`;`. The first gives the horizontal position and the second gives the vertical
position. Each coordinate uses −1 to 1, with 0 at the center. Positive y
moves down. Values outside that range are clipped to the edge of the frame.

- `a` is the particle's angle in radians, distributed evenly from 0 to 2π.
- `t` is the host time in seconds.
- Use decimal numbers, `pi`, parentheses, unary signs, and `+`, `-`, `*`,
  or `/` with standard arithmetic precedence.
- `sin()` and `cos()` use radians. `abs()` and `sqrt()` take one argument.

An ellipse with particles flowing around it

```text
0.8*cos(a+t); 0.6*sin(a+t)
```

A figure that changes shape over time

```text
0.75*sin(3*a+t); 0.65*cos(2*a-t)
```

Clear `path` to return to the built-in blossom. Invalid or overlong expressions
also use the blossom. If a valid expression has no finite result for a particle
at a given frame, for example because of division by zero, that particle is
skipped for the frame. The plugin evaluates only the supported math operations.
