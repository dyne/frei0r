/* Byte-wise oracles for the independently selectable tonal optimizations.
 * No dynamic loader or target-native word packing: also runnable on Windows. */
#include <frei0r.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned int checks, failures;

static unsigned char clamp_byte(int value)
{
  return (unsigned char)(value < 0 ? 0 : value > 255 ? 255 : value);
}

static void reference(const unsigned char *src, unsigned char *dst,
                      unsigned int pixels, double parameter)
{
  unsigned int i, channel;
  for (i = 0; i < pixels; ++i, src += 4, dst += 4) {
    double saturation = parameter * 8.0;
    int grey = 0;
    if (!strcmp(TONAL_PLUGIN, "saturat0r")) {
      int weights[3] = { (int)(7471.0*(1.0-saturation)),
                        (int)(38470.0*(1.0-saturation)),
                        (int)(19595.0*(1.0-saturation)) };
      grey = (int)floor((src[0]*weights[0]+src[1]*weights[1]+
                        src[2]*weights[2])/65536.0);
    }
    for (channel = 0; channel < 3; ++channel) {
      int value = src[channel];
      if (!strcmp(TONAL_PLUGIN, "gamma")) {
        value = value ? (int)(255.0*pow(value/255.0, 1.0/(4.0*parameter))+0.5) : 0;
      } else if (!strcmp(TONAL_PLUGIN, "saturat0r")) {
        value = (int)(grey + value*saturation);
      } else if (!strcmp(TONAL_PLUGIN, "brightness")) {
        int b = (int)((parameter-0.5)*512.0);
        value = b < 0 ? (int)floor(value*(256+b)/256.0) :
          value+(int)floor((256-value)*b/256.0);
      } else if (!strcmp(TONAL_PLUGIN, "contrast0r")) {
        int c = (int)((parameter-0.5)*512.0);
        value = value < 128 ? value-(int)floor((128-value)*c/256.0) :
          value+(int)floor((value-128)*c/256.0);
      } else if (!strcmp(TONAL_PLUGIN, "invert0r")) {
        value = 255-value;
      } else if (!strcmp(TONAL_PLUGIN, "bw0r")) {
        value = (src[0]+src[1]+src[2])/3;
      }
      dst[channel] = clamp_byte(value);
    }
    dst[3] = src[3];
  }
}

static void compare(const char *mode, unsigned int pixels, unsigned int phase,
                    const void *expected, const void *actual)
{
  const unsigned char *a = expected, *b = actual;
  size_t offset, bytes = (size_t)pixels*4;
  ++checks;
  for (offset = 0; offset < bytes; ++offset) {
    if (a[offset] != b[offset]) {
      if (failures++ < 10)
        fprintf(stderr, "%s pixels=%u phase=%u %s pixel=%zu channel=%c expected=%u actual=%u\n",
                TONAL_PLUGIN, pixels, phase, mode, offset/4, "RGBA"[offset%4], a[offset], b[offset]);
      return;
    }
  }
}

static int exercise(unsigned int pixels, FILE *dump)
{
  static const double values[] = { 0.0, 1.0, 0.25, 0.5, 0.125, 0.1, 0.3,
    0.75, 0.0000001, 0.9999999, 0.3333333333333333, 0.12499999999999999,
    0.12500000000000003, 0.998046875, 0.001953125, 0.05, 0.875 };
  f0r_plugin_info_t info;
  f0r_instance_t instance = f0r_construct(pixels, 1);
  size_t bytes = (size_t)pixels*4;
  uint32_t *input = malloc(bytes), *output = malloc(bytes), *alias = malloc(bytes);
  uint32_t *expected = malloc(bytes), *fresh_output = malloc(bytes);
  unsigned int i, phase;
  int status = 0;
  if (!instance || !input || !output || !alias || !expected || !fresh_output) {
    status = 2;
    goto cleanup;
  }
  f0r_get_plugin_info(&info);
  for (phase = 0; phase <= sizeof(values)/sizeof(values[0])+1; ++phase) {
    f0r_instance_t fresh = f0r_construct(pixels, 1);
    double value = 0, actual;
    unsigned char *src = (unsigned char *)input;
    if (!fresh) { status = 2; break; }
    if (info.num_params) {
      if (phase == 0) f0r_get_param_value(instance, &value, 0);
      else {
        /* Final phase restores the constructor parameter after many changes. */
        if (phase == sizeof(values)/sizeof(values[0])+1)
          f0r_get_param_value(fresh, &value, 0);
        else value = values[phase-1];
        f0r_set_param_value(instance, &value, 0);
        f0r_set_param_value(fresh, &value, 0);
      }
      f0r_get_param_value(instance, &actual, 0);
      value = actual; /* Match each public parameter's integer quantization. */
    }
    for (i = 0; i < pixels; ++i, src += 4) {
      src[0] = (unsigned char)(i+phase*13);
      src[1] = (unsigned char)(i/256+i*7+phase*73);
      src[2] = (unsigned char)(i/17+i*19+phase*199);
      src[3] = (unsigned char)(i*127+phase);
    }
    memcpy(alias, input, bytes);
    reference((unsigned char *)input, (unsigned char *)expected, pixels, value);
    f0r_update(instance, phase/25.0, input, output);
    compare("input-unchanged", pixels, phase, alias, input);
    compare("byte-reference", pixels, phase, expected, output);
    f0r_update(fresh, phase/25.0, input, fresh_output);
    compare("parameter-refresh", pixels, phase, output, fresh_output);
    f0r_update(instance, phase/25.0, alias, alias);
    compare("in-place", pixels, phase, output, alias);
    if (dump && fwrite(output, 1, bytes, dump) != bytes) status = 2;
    f0r_destruct(fresh);
  }
cleanup:
  if (instance) f0r_destruct(instance);
  free(input); free(output); free(alias); free(expected); free(fresh_output);
  return status;
}

int main(int argc, char **argv)
{
  static const unsigned int sizes[] = { 1, 3, 7, 257, 4099 };
  unsigned int i;
  int status = 0;
  FILE *dump = NULL;
  if (argc != 1 && (argc != 3 || strcmp(argv[1], "--dump"))) return 2;
  if (argc == 3 && !(dump = fopen(argv[2], "wb"))) return 2;
  if (!f0r_init()) return 2;
  for (i = 0; i < sizeof(sizes)/sizeof(sizes[0]); ++i)
    if (exercise(sizes[i], dump)) status = 2;
  f0r_deinit();
  if (dump && fclose(dump)) status = 2;
  printf("plugin=%s checks=%u failed=%u\n", TONAL_PLUGIN, checks, failures);
  return status ? status : failures ? 1 : 0;
}
