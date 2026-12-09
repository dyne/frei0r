/* Typed parameter/history and byte-layout contracts for grading filters.
 * Immutable baseline comparisons use --dump; no target-native word packing. */
#include <frei0r.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef union {
  double number;
  f0r_param_color_t color;
  f0r_param_string string;
} parameter;

static unsigned int checks, failures;
static int word_reference;

static unsigned char clamp_byte(double value)
{
  return (unsigned char)(value < 0 ? 0 : value > 255 ? 255 : value);
}

static void check_alpha_and_addition(f0r_instance_t instance, const uint32_t *input,
                                    const uint32_t *output, unsigned int width,
                                    unsigned int height, unsigned int phase)
{
  const unsigned char *src = (const unsigned char *)input, *dst = (const unsigned char *)output;
  unsigned int pixels = width*height, i;
  double channel = 0;
  if (word_reference) return;
  if (!strcmp(GRADING_PLUGIN, "curves")) f0r_get_param_value(instance, &channel, 0);
  if (!strcmp(GRADING_PLUGIN, "sopsat") || (!strcmp(GRADING_PLUGIN, "curves") && (int)(channel*10) == 3)) return;
  ++checks;
  for (i = 0; i < pixels; ++i) if (src[i*4+3] != dst[i*4+3]) {
    ++failures;
    fprintf(stderr, "%s size=%ux%u phase=%u alpha pixel=%u expected=%u actual=%u\n",
            GRADING_PLUGIN, width, height, phase, i, src[i*4+3], dst[i*4+3]);
    break;
  }
  if (!strcmp(GRADING_PLUGIN, "coloradj_RGB") && phase > 0) {
    double action, norm, controlled, rgb[3];
    unsigned int c;
    f0r_get_param_value(instance, &action, 3); f0r_get_param_value(instance, &norm, 4);
    f0r_get_param_value(instance, &controlled, 5);
    for (c = 0; c < 3; ++c) f0r_get_param_value(instance, &rgb[c], c);
    if (action < 0.3 && norm < 0.5) {
      ++checks;
      for (i = 0; i < pixels*4; ++i) {
        unsigned int alpha = src[(i/4)*4+3], expected;
        if (i%4 == 3) expected = alpha;
        else {
          float adjusted = (float)src[i]+((float)rgb[i%4]-0.5)*150.0;
          expected = clamp_byte(rintf(adjusted < 0 ? 0 : adjusted > 255 ? 255 : adjusted));
          if (controlled >= 0.5) expected = ((255-alpha)*src[i]+alpha*expected)/255;
        }
        if (dst[i] != expected) {
          ++failures;
          fprintf(stderr, "%s size=%ux%u phase=%u byte-addition byte=%u expected=%u actual=%u\n",
                  GRADING_PLUGIN, width, height, phase, i, expected, dst[i]);
          break;
        }
      }
    }
  }
}

static void compare(const char *mode, unsigned int width, unsigned int height,
                    unsigned int phase, const void *expected, const void *actual)
{
  const unsigned char *a = expected, *b = actual;
  size_t offset, bytes = (size_t)width*height*4;
  ++checks;
  for (offset = 0; offset < bytes; ++offset) {
    if (a[offset] != b[offset]) {
      ++failures;
      fprintf(stderr, "%s size=%ux%u phase=%u %s pixel=%zu channel=%c expected=%u actual=%u\n",
              GRADING_PLUGIN, width, height, phase, mode, offset/4, "RGBA"[offset%4], a[offset], b[offset]);
      return;
    }
  }
}

static void configure(f0r_instance_t instance, const parameter *defaults,
                      unsigned int phase, int count)
{
  parameter p[16];
  int index;
  if (!phase) return;
  memcpy(p, defaults, sizeof(p));
  if (!strcmp(GRADING_PLUGIN, "curves")) {
    static const double points[10] = { 0, 0.1, 0.25, 0.3, 0.5, 0.5, 0.75, 0.7, 1, 0.9 };
    p[0].number = phase >= 10 && phase <= 11 ? (phase-4)/10.0 : ((phase+3)%6)/10.0;
    p[1].number = phase%2;
    p[2].number = (phase%4)/10.0;
    p[3].number = phase == 6 ? 0.3 : phase == 7 ? 0.4 : 0.5;
    p[4].number = (phase/2)%2;
    p[5].string = phase == 8 || phase == 9 ?
      "0;0#0;0#0.3;0.1|0.7;0.9#1;1#1;1" : "";
    for (index = 0; index < 10; ++index) p[index+6].number = points[index];
    if (phase == 13) {
      p[0].number = 0.5; p[1].number = 0; p[3].number = 0.2;
      p[6].number = p[7].number = 0; p[8].number = p[9].number = 1;
    }
  } else if (!strcmp(GRADING_PLUGIN, "balanc0r")) {
    f0r_param_color_t color = { 0.7f, 0.9f, 0.5f };
    p[0].color = color; p[1].number = phase%3/2.0;
    if (phase == 13) { p[0].color = defaults[0].color; p[1].number = 0.4; }
  } else if (!strcmp(GRADING_PLUGIN, "coloradj_RGB")) {
    p[0].number = 0.3; p[1].number = 0.6; p[2].number = 0.8;
    p[3].number = phase%3 == 0 ? 0.9 : phase%3 == 1 ? 0.1 : 0.5;
    p[4].number = (phase/3)%2; p[5].number = phase%2; p[6].number = phase%2 ? 0.1 : 0.9;
    if (phase == 13) { p[3].number = 0.1; p[4].number = 0; p[5].number = 1; }
  } else if (!strcmp(GRADING_PLUGIN, "colorenhance")) {
    for (index = 0; index < count; ++index) p[index].number = (phase+3*index)%9/10.0;
  } else if (!strcmp(GRADING_PLUGIN, "hueshift0r")) {
    p[0].number = phase == 13 ? 0 : phase/13.0;
  } else if (!strcmp(GRADING_PLUGIN, "sopsat")) {
    for (index = 0; index < 4; ++index) {
      p[index].number = (1.0+index*0.1)/20.0;
      p[index+4].number = 0.5+(index-1)*0.01;
      p[index+8].number = (1.0+index*0.1)/20.0;
    }
    p[12].number = phase%3 == 0 ? 0.1 : phase%3 == 1 ? 0.075 : 0.2;
    if (phase == 13) memcpy(p, defaults, sizeof(p));
  } else if (!strcmp(GRADING_PLUGIN, "sigmoidaltransfer")) {
    p[0].number = phase%3/2.0; p[1].number = (phase+1)%3/2.0;
  } else if (!strcmp(GRADING_PLUGIN, "three_point_balance")) {
    f0r_param_color_t black = {0.05f,0.1f,0.15f}, grey = {0.4f,0.5f,0.6f}, white = {0.85f,0.9f,0.95f};
    p[0].color = black; p[1].color = grey; p[2].color = white;
    p[3].number = phase%3 == 0 ? 0 : 1; p[4].number = phase%2;
    if (phase == 13) memcpy(p, defaults, sizeof(p));
  }
  for (index = 0; index < count; ++index) f0r_set_param_value(instance, &p[index], index);
}

static int exercise(unsigned int width, unsigned int height, FILE *dump, int lifetime)
{
  parameter defaults[16] = {0};
  f0r_plugin_info_t info;
  f0r_instance_t instance = f0r_construct(width, height);
  unsigned int phase, i, pixels = width*height;
  size_t bytes = (size_t)pixels*4;
  uint32_t *input = malloc(bytes), *out = malloc(bytes), *alias = malloc(bytes), *fresh_out = malloc(bytes);
  int status = 0, index;
  char *default_string = NULL;
  if (!instance || !input || !out || !alias || !fresh_out) { status = 2; goto cleanup; }
  f0r_get_plugin_info(&info);
  if (info.num_params > 16) { status = 2; goto cleanup; }
  for (index = 0; index < info.num_params; ++index) {
    f0r_param_info_t param;
    f0r_get_param_info(&param, index);
    f0r_get_param_value(instance, &defaults[index], index);
    if (param.type == F0R_PARAM_STRING) {
      size_t len = strlen(defaults[index].string)+1;
      default_string = malloc(len);
      if (!default_string) { status = 2; goto cleanup; }
      memcpy(default_string, defaults[index].string, len);
      defaults[index].string = default_string;
    }
  }
  for (phase = 0; phase < (lifetime ? 56u : 14u); ++phase) {
    unsigned int preset = phase%14;
    unsigned char *p = (unsigned char *)input;
    f0r_instance_t fresh = f0r_construct(width, height);
    if (!fresh) { status = 2; break; }
    configure(instance, defaults, preset, info.num_params);
    configure(fresh, defaults, preset, info.num_params);
    for (i = 0; i < pixels; ++i, p += 4) {
      p[0] = (unsigned char)(13+i+phase*19); p[1] = (unsigned char)(73+i*7+phase*17);
      p[2] = (unsigned char)(199+i*19+phase*11); p[3] = (unsigned char)(i*127+phase);
      if (word_reference) {
        unsigned char r = p[0], g = p[1]; p[0] = p[3]; p[1] = p[2]; p[2] = g; p[3] = r;
      }
    }
    memcpy(alias, input, bytes);
    f0r_update(instance, phase/25.0, input, out);
    compare("input-unchanged", width, height, phase, alias, input);
    check_alpha_and_addition(instance, input, out, width, height, preset);
    f0r_update(fresh, phase/25.0, input, fresh_out);
    /* A constructor has intentionally different state after cycling presets. */
    if (preset || phase == 0) compare("parameter-refresh", width, height, phase, fresh_out, out);
    f0r_update(instance, phase/25.0, alias, alias);
    /* Baseline coloradj aliases were not equivalent; the repaired contract
     * requires the separate and in-place results to agree. */
    compare("in-place", width, height, phase, out, alias);
    if (word_reference) {
      unsigned char *a = (unsigned char *)out, *b = (unsigned char *)alias;
      for (i = 0; i < pixels; ++i, a += 4, b += 4) {
        unsigned char r = a[0], g = a[1]; a[0] = a[3]; a[1] = a[2]; a[2] = g; a[3] = r;
        r = b[0]; g = b[1]; b[0] = b[3]; b[1] = b[2]; b[2] = g; b[3] = r;
      }
    }
    if (dump && (fwrite(out, 1, bytes, dump) != bytes || fwrite(alias, 1, bytes, dump) != bytes)) status = 2;
    f0r_destruct(fresh);
  }
cleanup:
  if (instance) f0r_destruct(instance);
  free(default_string); free(input); free(out); free(alias); free(fresh_out);
  return status;
}

int main(int argc, char **argv)
{
  static const unsigned int sizes[][2] = {{32,24},{321,240}};
  FILE *dump = NULL;
  unsigned int i;
  int status = 0, lifetime = argc == 2 && !strcmp(argv[1], "--lifetime");
  if (argc == 4 && !strcmp(argv[1], "--word-reference") && !strcmp(argv[2], "--dump")) {
    word_reference = 1; --argc; ++argv;
  }
  if (argc != 1 && !lifetime && (argc != 3 || strcmp(argv[1], "--dump"))) return 2;
  if (argc == 3 && !(dump = fopen(argv[2], "wb"))) return 2;
  status = f0r_init();
  /* The upstream ColorEnhance initializer returns zero without resources.
   * Exercise its existing rendering implementation explicitly in this fixture. */
  if (!status && strcmp(GRADING_PLUGIN, "colorenhance")) return 2;
  status = 0;
  for (i = 0; i < sizeof(sizes)/sizeof(sizes[0]); ++i)
    if (exercise(sizes[i][0], sizes[i][1], dump, lifetime)) status = 2;
  f0r_deinit();
  if (dump && fclose(dump)) status = 2;
  printf("plugin=%s checks=%u failed=%u\n", GRADING_PLUGIN, checks, failures);
  return status ? status : failures ? 1 : 0;
}
