#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <frei0r.h>

enum { guard = 1024 };
static const uint32_t canary = 0xA5A5A5A5u;

typedef struct {
    f0r_instance_t (*construct)(unsigned, unsigned);
    void (*destruct)(f0r_instance_t);
    void (*set)(f0r_instance_t, f0r_param_t, int);
    void (*get)(f0r_instance_t, f0r_param_t, int);
    void (*update2)(f0r_instance_t, double, const uint32_t *, const uint32_t *,
                    const uint32_t *, uint32_t *);
} plugin_api_t;

static uint32_t *frame_new(size_t n)
{
    uint32_t *p = malloc((n + 2 * guard) * sizeof(*p));
    size_t i;
    if (!p) exit(2);
    for (i = 0; i < guard; ++i) p[i] = p[guard + n + i] = canary;
    for (i = 0; i < n; ++i) p[guard + i] = 0xFF000000u | (uint32_t)(i * 2654435761u);
    return p + guard;
}

static void frame_free(uint32_t *f)
{
    free(f - guard);
}

static int guards_intact(const uint32_t *f, size_t n)
{
    size_t i;
    for (i = 0; i < guard; ++i)
        if (f[i - guard] != canary || f[n + i] != canary) return 0;
    return 1;
}

static int render(const plugin_api_t *api, f0r_instance_t inst, double pos,
                  const uint32_t *a, const uint32_t *b, uint32_t *out, size_t n)
{
    memset(out, 0, n * sizeof(*out));
    api->set(inst, &pos, 0);
    api->update2(inst, 0.0, a, b, a, out);
    return guards_intact(out, n);
}

static int check_size(const plugin_api_t *api, unsigned w, unsigned h)
{
    static const double bad[] = { -1e300, -2.0, -0.5, -1e-9, 1.0 + 1e-9, 1.02,
                                  1.5, 5.0, 1e300, NAN, INFINITY, -INFINITY };
    const size_t n = (size_t)w * h, bytes = n * sizeof(uint32_t);
    uint32_t *a = frame_new(n), *b = frame_new(n), *out = frame_new(n);
    uint32_t *end[2] = { frame_new(n), frame_new(n) };
    f0r_instance_t inst = api->construct(w, h);
    int errors = 0;
    size_t i;

    if (!inst) errors = 1;
    for (i = 0; i < n; ++i) b[i] = ~b[i];
    if (inst) {
        render(api, inst, 0.0, a, b, end[0], n);
        render(api, inst, 1.0, a, b, end[1], n);
    }
    if (inst && n > 1 && !memcmp(end[0], end[1], bytes)) {
        fprintf(stderr, "%ux%u: positions 0 and 1 render identically\n", w, h);
        ++errors;
    }
    for (i = 0; inst && i < sizeof(bad) / sizeof(bad[0]); ++i) {
        double want = (isnan(bad[i]) || bad[i] < 0.0) ? 0.0 : 1.0, got = -1.0;
        if (!render(api, inst, bad[i], a, b, out, n)) {
            fprintf(stderr, "%ux%u: position %g wrote outside the frame\n", w, h, bad[i]);
            ++errors;
            break;
        }
        api->get(inst, &got, 0);
        if (got != want || memcmp(out, end[want != 0.0], bytes)) {
            fprintf(stderr, "%ux%u: position %g not clamped to %g\n", w, h, bad[i], want);
            ++errors;
        }
    }
    if (inst) api->destruct(inst);
    frame_free(a);
    frame_free(b);
    frame_free(out);
    frame_free(end[0]);
    frame_free(end[1]);
    return errors;
}

int main(int argc, char **argv)
{
    static const unsigned sizes[][2] = { {1, 1}, {7, 33}, {33, 7}, {17, 17}, {64, 48} };
    plugin_api_t api;
    int (*init)(void);
    void (*deinit)(void);
    void *lib;
    int errors = 0;
    size_t i;

    if (argc != 2 || !(lib = dlopen(argv[1], RTLD_NOW))) return 2;
    init = (int (*)(void))dlsym(lib, "f0r_init");
    deinit = (void (*)(void))dlsym(lib, "f0r_deinit");
    *(void **)&api.construct = dlsym(lib, "f0r_construct");
    *(void **)&api.destruct = dlsym(lib, "f0r_destruct");
    *(void **)&api.set = dlsym(lib, "f0r_set_param_value");
    *(void **)&api.get = dlsym(lib, "f0r_get_param_value");
    *(void **)&api.update2 = dlsym(lib, "f0r_update2");
    if (!init || !deinit || !api.construct || !api.destruct || !api.set ||
        !api.get || !api.update2 || !init()) return 2;
    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i)
        errors += check_size(&api, sizes[i][0], sizes[i][1]);
    deinit();
    return errors != 0;
}
