/* Moving the picture by a part of a pixel mixes neighbouring pixels, so no
 * output byte may leave the range of the input, whatever the direction is. */
#include <frei0r.h>
#include <stdio.h>
#include <string.h>

enum { width = 32, height = 24, pixels = width * height };

int main(void)
{
  static uint32_t input[pixels], output[pixels];
  const unsigned char *bytes = (const unsigned char *)output;
  double move = 0.09; /* always less than one pixel */
  f0r_instance_t instance;
  int i, frame;

  for (i = 0; i < pixels; ++i)
    memset(&input[i], (i / width + i % width) % 2 ? 192 : 64, 4);
  if (!f0r_init() || !(instance = f0r_construct(width, height))) return 2;
  f0r_set_param_value(instance, &move, 1);
  f0r_set_param_value(instance, &move, 2);
  for (frame = 0; frame < 50; ++frame) {
    memset(output, 0, sizeof(output));
    f0r_update(instance, frame / 25.0, input, output);
    for (i = 0; i < pixels * 4; ++i)
      if (bytes[i] < 63 || bytes[i] > 192) { /* 63: the result is truncated */
        fprintf(stderr, "gateweave frame %d pixel %d,%d is %d\n",
                frame, i / 4 % width, i / 4 / width, bytes[i]);
        return 1;
      }
  }
  f0r_destruct(instance);
  f0r_deinit();
  return 0;
}
