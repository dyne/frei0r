/* Ordered RGBA oracle for premultiplication and color keying. The 256x256
 * input enumerates every color/alpha pair in each RGB channel. --dump keeps
 * self-describing differential frames; --word-reference audits the historical
 * bluescreen word layout separately from the declared RGBA8888 contract. */
#include <frei0r.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned int checks, failures;
static int word_reference;

typedef struct {
  void *allocation;
  uint32_t *pixels;
} frame;

static frame allocate(size_t bytes)
{
  frame result;
  result.allocation = malloc(bytes + 47);
  result.pixels = result.allocation ?
    (uint32_t *)(((uintptr_t)result.allocation + 31) & ~(uintptr_t)15) : NULL;
  if (result.pixels) memset((unsigned char *)result.pixels - 16, 0xa5, bytes + 32);
  return result;
}

static void compare(const char *mode, unsigned int width, unsigned int height,
                    unsigned int phase, const void *expected, const void *actual,
                    size_t bytes)
{
  const unsigned char *a = expected, *b = actual;
  size_t i;
  ++checks;
  for (i = 0; i < bytes; ++i) if (a[i] != b[i]) {
    ++failures;
    fprintf(stderr, "%s size=%ux%u phase=%u %s pixel=%zu channel=%c expected=%u actual=%u\n",
            KEYING_PLUGIN, width, height, phase, mode, i/4, "RGBA"[i%4], a[i], b[i]);
    return;
  }
}

static void configure(f0r_instance_t instance, unsigned int phase)
{
  if (!phase) return; /* Keep constructor defaults as a separate case. */
  if (!strcmp(KEYING_PLUGIN, "premultiply")) {
    static const double modes[] = {0, 1, 1, 0, 1, 0};
    double value = modes[phase%6];
    f0r_set_param_value(instance, &value, 0);
  } else {
    static const double distances[] = {0.288, 0, 1, 0.125, 0.288, 0.5};
    f0r_param_color_t color = {0.125f, 0.75f, 0.375f};
    double distance = distances[phase%6], invert = phase%2;
    if (phase%3 == 0) { color.r = 0; color.g = 0.94; color.b = 0; }
    if (phase%3 == 2) { color.r = 1; color.g = 0; color.b = 1; }
    f0r_set_param_value(instance, &color, 0);
    f0r_set_param_value(instance, &distance, 1);
    f0r_set_param_value(instance, &invert, 2);
  }
}

static void reference(f0r_instance_t instance, const uint32_t *input,
                      uint32_t *expected, unsigned int count)
{
  const unsigned char *src = (const unsigned char *)input;
  unsigned char *dst = (unsigned char *)expected;
  unsigned int i, c;
  double mode;
  f0r_get_param_value(instance, &mode, !strcmp(KEYING_PLUGIN, "premultiply") ? 0 : 2);
  if (!strcmp(KEYING_PLUGIN, "premultiply")) {
    for (i = 0; i < count; ++i, src += 4, dst += 4) {
      unsigned int a = src[3];
      for (c = 0; c < 3; ++c) {
        unsigned int value = src[c];
        if (mode < 0.5) value = value*a/256;
        else if (a && a < 255) { value = value*256/a; if (value > 255) value = 255; }
        dst[c] = (unsigned char)value;
      }
      dst[3] = src[3];
    }
  } else {
    f0r_param_color_t color;
    double distance;
    unsigned int outer, inner, target[3];
    f0r_get_param_value(instance, &color, 0);
    f0r_get_param_value(instance, &distance, 1);
    outer = (unsigned int)(distance*distance*195075); inner = outer/2;
    target[0] = (unsigned int)(255*color.r);
    target[1] = (unsigned int)(255*color.g);
    target[2] = (unsigned int)(255*color.b);
    for (i = 0; i < count; ++i, src += 4, dst += 4) {
      unsigned int d = 0, a = word_reference ? input[i] >> 24 : src[3];
      for (c = 0; c < 3; ++c) {
        int delta = (int)(word_reference ? (input[i] >> (8*c)) & 255 : src[c]) - (int)target[c];
        d += delta*delta;
      }
      if (d < outer) { a = 0; if (d > inner) a = (unsigned char)(256*(d-inner)/inner); }
      if (mode >= 0.5) a = 255-a;
      if (word_reference) expected[i] = (input[i] & 0x00ffffffu) | (a << 24);
      else { memcpy(dst, src, 3); dst[3] = (unsigned char)a; }
    }
  }
}

static int exercise(unsigned int width, unsigned int height, FILE *dump)
{
  const size_t bytes = (size_t)width*height*4;
  frame buffers[4];
  f0r_instance_t instances[2] = {NULL, NULL};
  unsigned int i, phase, phases = !strcmp(KEYING_PLUGIN, "premultiply") ? 6 : 12;
  int status = 0;
  unsigned char guard[16];
  memset(guard, 0xa5, sizeof(guard));
  for (i = 0; i < 4; ++i) { buffers[i] = allocate(bytes); if (!buffers[i].pixels) status = 2; }
  for (i = 0; i < 2; ++i) { instances[i] = f0r_construct(width,height); if (!instances[i]) status = 2; }
  if (status) goto cleanup;
  for (phase = 0; phase < phases; ++phase) {
    unsigned char *input = (unsigned char *)buffers[0].pixels;
    uint32_t *out = buffers[1].pixels, *alias = buffers[2].pixels, *expected = buffers[3].pixels;
    for (i = 0; i < width*height; ++i) {
      input[4*i] = (unsigned char)i;
      input[4*i+1] = (unsigned char)(i*17+phase*23);
      input[4*i+2] = (unsigned char)(255-i+phase*11);
      input[4*i+3] = (unsigned char)(i/256+phase*31);
    }
    for (i = 0; i < 2; ++i) configure(instances[i],phase);
    memcpy(alias,input,bytes);
    reference(instances[0],buffers[0].pixels,expected,width*height);
    f0r_update(instances[0],phase/25.0,buffers[0].pixels,out);
    compare("input-unchanged",width,height,phase,alias,input,bytes);
    compare("byte-reference",width,height,phase,expected,out,bytes);
    f0r_update(instances[1],phase/25.0,alias,alias);
    compare("in-place-reference",width,height,phase,expected,alias,bytes);
    for (i = 0; i < 4; ++i) {
      compare("leading-guard",width,height,phase,guard,(unsigned char *)buffers[i].pixels-16,16);
      compare("trailing-guard",width,height,phase,guard,(unsigned char *)buffers[i].pixels+bytes,16);
    }
    if (dump) {
      if (fprintf(dump,"%u %u %u separate\n",width,height,phase) < 0 || fwrite(out,1,bytes,dump) != bytes ||
          fprintf(dump,"%u %u %u in-place\n",width,height,phase) < 0 || fwrite(alias,1,bytes,dump) != bytes) { status = 2; break; }
    }
  }
cleanup:
  for (i = 0; i < 2; ++i) if (instances[i]) f0r_destruct(instances[i]);
  for (i = 0; i < 4; ++i) free(buffers[i].allocation);
  return status;
}

int main(int argc, char **argv)
{
  /* The first three sizes honor frei0r's multiples-of-eight contract. The
   * fourth is a supplemental implementation probe for vector tails. */
  const unsigned int sizes[][2] = {{8,8},{32,24},{256,256},{321,241}};
  FILE *dump = NULL;
  unsigned int i;
  int status = 0;
  f0r_plugin_info_t info;
  for (i = 1; i < (unsigned int)argc; ++i) {
    if (!strcmp(argv[i],"--word-reference")) word_reference = 1;
    else if (!strcmp(argv[i],"--dump") && i+1 < (unsigned int)argc) { dump = fopen(argv[++i],"wb"); if (!dump) return 2; }
    else return 2;
  }
  if (!f0r_init()) return 2;
  f0r_get_plugin_info(&info);
  if (info.color_model != F0R_COLOR_MODEL_RGBA8888) status = 2;
  if (!status) for (i = 0; i < sizeof(sizes)/sizeof(sizes[0]); ++i)
    if (exercise(sizes[i][0],sizes[i][1],dump)) status = 2;
  f0r_deinit();
  if (dump && fclose(dump)) status = 2;
  printf("plugin=%s reference=%s checks=%u failed=%u\n",KEYING_PLUGIN,word_reference ? "native-word" : "RGBA",checks,failures);
  return status ? status : failures ? 1 : 0;
}
