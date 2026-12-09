/* Exercise remapping through the public frei0r ABI. */
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <frei0r.h>

typedef struct {
    f0r_instance_t (*construct)(unsigned, unsigned);
    void (*destruct)(f0r_instance_t);
    void (*set)(f0r_instance_t, f0r_param_t, int);
    void (*update)(f0r_instance_t, double, const uint32_t *, uint32_t *);
} api_t;

typedef struct {
    const char *plugin;
    api_t api;
    f0r_instance_t instance;
    unsigned w, h, count, phase;
    uint32_t *input, *output, *alias, *opaque, *mask;
    FILE *dump;
    int frames, failed;
} fixture_t;

static void set(fixture_t *f, int index, double value)
{
    f->api.set(f->instance, &value, index);
}

static void position(fixture_t *f, int index, double x, double y)
{
    f0r_param_position_t p = { x, y };
    f->api.set(f->instance, &p, index);
}

static void check(fixture_t *f, int pass, const char *label)
{
    if (!pass) {
        fprintf(stderr, "%s %ux%u phase %u frame %d: %s\n",
                f->plugin, f->w, f->h, f->phase, f->frames, label);
        ++f->failed;
    }
}

static void render(fixture_t *f, int preset, int mode, int operation)
{
    size_t bytes = f->count * sizeof(*f->output);
    memset(f->output, 0x5a, bytes);
    f->api.update(f->instance, f->phase, f->input, f->output);
    if (f->dump) {
        fprintf(f->dump, "%u %u %u %d %d %d\n", f->w, f->h, f->phase, preset, mode, operation);
        if (fwrite(f->output, 1, bytes, f->dump) != bytes) exit(2);
    } else {
        memcpy(f->alias, f->input, bytes);
        f->api.update(f->instance, f->phase, f->alias, f->alias);
        check(f, !memcmp(f->alias, f->output, bytes), "aliased output");
    }
    ++f->frames;
}

static void nearest(fixture_t *f, int perspective)
{
    size_t bytes = f->count * sizeof(*f->input);
    render(f, 0, 0, 0);
    check(f, !memcmp(f->input, f->output, bytes), "identity");
    if (perspective) {
        position(f, 0, 0.125, 0.25);
        position(f, 1, 0.875, 0.25);
        position(f, 2, 0.125, 0.75);
        position(f, 3, 0.875, 0.75);
        memset(f->mask, 0, bytes);
        for (unsigned y = 0; y < f->h; ++y)
            for (unsigned x = 0; x < f->w; ++x) {
                unsigned dx = (unsigned)lrint((0.125 + 0.75 * ((double)x / f->w)) * f->w);
                unsigned dy = (unsigned)lrint((0.25 + 0.5 * ((double)y / f->h)) * f->h);
                f->mask[dy * f->w + dx] = f->input[y * f->w + x];
            }
    } else {
        set(f, 0, 0.375); set(f, 1, 0.625);
        set(f, 2, 0.875); set(f, 3, 0.75);
        double cx = f->w * 0.375, cy = f->h * 0.625;
        double scale = 4.0 / (f->w*f->w + f->h*f->h);
        for (unsigned y = 0; y < f->h; ++y)
            for (unsigned x = 0; x < f->w; ++x) {
                double dx = x - cx, dy = y - cy;
                double r = (dx*dx + dy*dy) * scale;
                double k = 0.375*r + 0.25*r*r + 1.0;
                int sx = (int)(cx + k*dx), sy = (int)(cy + k*dy);
                f->mask[y*f->w+x] = sx >= 0 && sx < (int)f->w && sy >= 0 && sy < (int)f->h ?
                    f->input[(unsigned)sy*f->w+(unsigned)sx] : 0;
            }
    }
    render(f, 1, 0, 0);
    check(f, !memcmp(f->output, f->mask, bytes), "warped nearest sampling, holes and collisions");
}

static void corner_triangles(fixture_t *f)
{
    size_t bytes = f->count * sizeof(*f->input);
    const double rectangle[4][2] = {{0.375,0.375}, {0.625,0.375},
                                    {0.625,0.625}, {0.375,0.625}};
    const double feathers[] = {1.0, 17.0};
    /* A constant color separates the mapped triangle from the black outside. */
    for (unsigned i = 0; i < f->count; ++i) {
        uint8_t *p = (uint8_t *)&f->input[i];
        p[0] = 23; p[1] = 61; p[2] = 97; p[3] = 255;
    }
    set(f, 8, 0.0); set(f, 11, 0.5 / 7.0); set(f, 14, 0.0);
    for (unsigned side = 0; side < 4; ++side) {
        double vertex[4][2];
        memcpy(vertex, rectangle, sizeof(vertex));
        memcpy(vertex[(side + 1) % 4], vertex[side], sizeof(vertex[0]));
        for (unsigned i = 0; i < 4; ++i) {
            set(f, 2*i, vertex[i][0]); set(f, 2*i+1, vertex[i][1]);
        }
        set(f, 12, 0.0);
        render(f, 3 + side, 0, -1);
        memcpy(f->opaque, f->output, bytes);
        for (unsigned feather = 0; feather < 2; ++feather) {
            unsigned covered = 0, feathered = 0;
            set(f, 13, feathers[feather] / 100.0); set(f, 12, 1.0);
            render(f, 3 + side, 0, feather);
            for (unsigned i = 0; i < f->count; ++i) {
                const uint8_t *base = (const uint8_t *)&f->opaque[i];
                const uint8_t *pixel = (const uint8_t *)&f->output[i];
                int expected = 0;
                if (base[0] || base[1] || base[2]) {
                    double distance = HUGE_VAL;
                    double x = i % f->w + 0.5, y = i / f->w + 0.5;
                    for (unsigned edge = 0; edge < 4; ++edge) {
                        if (edge == side) continue; /* no boundary of zero length */
                        unsigned next = (edge + 1) % 4;
                        double ax = (3*vertex[edge][0]-1)*f->w + 0.5;
                        double ay = (3*vertex[edge][1]-1)*f->h + 0.5;
                        double dx = 3*(vertex[next][0]-vertex[edge][0])*f->w;
                        double dy = 3*(vertex[next][1]-vertex[edge][1])*f->h;
                        double d = fabs(dx*(y-ay)-dy*(x-ax)) / hypot(dx,dy);
                        if (d < distance) distance = d;
                    }
                    expected = distance < feathers[feather] ?
                        (int)(255 * distance / feathers[feather]) : 255;
                    ++covered;
                    if (expected > 0 && expected < 255) ++feathered;
                }
                /* The independent double-distance oracle allows one byte of
                 * float rounding, while still detecting a spurious zero edge. */
                if (memcmp(base, pixel, 3) || abs((int)pixel[3]-expected) > 1) {
                    check(f, 0, "triangle color or alpha distance to valid edges");
                    break;
                }
            }
            check(f, covered != 0, "triangle has mapped pixels");
            if (feather == 1) check(f, feathered != 0, "triangle has feathered pixels");
        }
    }
}

static void corners(fixture_t *f)
{
    size_t bytes = f->count * sizeof(*f->input);
    render(f, 0, 0, 0);
    check(f, !memcmp(f->output, f->input, bytes), "identity");
    set(f, 0, 0.375); set(f, 2, 0.625); set(f, 4, 0.625); set(f, 6, 0.375);
    set(f, 1, 0.375); set(f, 3, 0.375); set(f, 5, 0.625); set(f, 7, 0.625);
    set(f, 13, 0.17);
    for (int mode = 0; mode < 7; ++mode) {
        set(f, 11, (mode + 0.5) / 7.0);
        set(f, 12, 0.0);
        render(f, 1, mode, -1);
        memcpy(f->opaque, f->output, bytes);
        const uint8_t black[] = { 0, 0, 0, 255 };
        check(f, !memcmp(f->output, black, 4), "opaque background bytes");
        /* The quadrangle excludes its exact boundary when it selects
         * an inverse solution. Coordinates and vertices use pixel centers. */
        unsigned corner = (7 * f->h / 8) * f->w + 7 * f->w / 8;
        check(f, !memcmp(&f->output[corner], black, 4), "exact quadrangle boundary");
        set(f, 12, 1.0);
        for (int op = 0; op < 5; ++op) {
            set(f, 14, (op + 0.5) / 5.0);
            render(f, 1, mode, op);
            if (op == 0) memcpy(f->mask, f->output, bytes);
            for (unsigned i = 0; i < f->count; ++i) {
                const uint8_t *base = (const uint8_t *)&f->opaque[i];
                const uint8_t *pixel = (const uint8_t *)&f->output[i];
                int alpha = base[3], mask = ((const uint8_t *)&f->mask[i])[3];
                int sum = alpha + mask, diff = alpha - mask;
                int expected[] = {mask, alpha > mask ? alpha : mask,
                    alpha < mask ? alpha : mask, sum > 255 ? 255 : sum, diff < 0 ? 0 : diff};
                if (memcmp(base, pixel, 3) || pixel[3] != expected[op]) {
                    check(f, 0, "alpha operation modified color or wrong alpha byte");
                    break;
                }
            }
            if (op == 0) check(f, ((uint8_t*)f->output)[3] == 0, "transparent background");
        }
    }
    /* Collapse the last side into a triangle to exercise its distinct map. */
    set(f, 6, 0.625); set(f, 11, 0.2); set(f, 12, 0.0);
    render(f, 2, 1, -1);
    corner_triangles(f);
}

static void fish(fixture_t *f)
{
    render(f, 0, 1, 0);
    set(f, 0, 0.6); set(f, 2, 0.375);
    for (int dir = 0; dir < 2; ++dir) {
        set(f, 1, (double)dir);
        set(f, 8, (double)dir);
        for (int mode = 0; mode < 7; ++mode) {
            set(f, 5, (mode + 0.5) / 7.0);
            render(f, dir + 1, mode, 0);
            unsigned center = (f->h/2)*f->w + f->w/2;
            if (mode == 0) check(f, f->input[center] == f->output[center], "fixed center");
        }
    }
}

static void whirl(fixture_t *f)
{
    size_t bytes = f->count * sizeof(*f->input);
    render(f, 0, 0, 0);
    check(f, !memcmp(f->output, f->input, bytes), "neutral");
    set(f, 0, 0.65); set(f, 1, 0.72); set(f, 2, 0.5);
    set(f, 3, 0.38); set(f, 4, 0.54);
    render(f, 1, 1, 0);
    check(f, f->input[f->w-1] == f->output[f->w-1], "outside warp radius");
    memcpy(f->mask, f->output, bytes);
    render(f, 1, 1, 1);
    check(f, !memcmp(f->output, f->mask, bytes), "cached warp");
    set(f, 2, 0.0);
    render(f, 2, 0, 0);
    check(f, !memcmp(f->output, f->input, bytes), "zero radius after warp");
}

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 4) return 2;
    fixture_t f = {0};
    f.plugin = argv[1];
    void *lib = dlopen(argv[2], RTLD_NOW);
    if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 2; }
    int (*init)(void) = dlsym(lib, "f0r_init");
    void (*deinit)(void) = dlsym(lib, "f0r_deinit");
    f.api.construct = dlsym(lib, "f0r_construct");
    f.api.destruct = dlsym(lib, "f0r_destruct");
    f.api.set = dlsym(lib, "f0r_set_param_value");
    f.api.update = dlsym(lib, "f0r_update");
    if (!init || !deinit || !f.api.construct || !f.api.destruct ||
        !f.api.set || !f.api.update || !init()) return 2;
    if (argc == 4 && !(f.dump = fopen(argv[3], "wb"))) return 2;
    const unsigned sizes[][2] = {{8,8}, {8,24}, {24,8}, {32,24}, {80,64}};
    for (unsigned s = 0; s < sizeof(sizes)/sizeof(sizes[0]); ++s) {
        f.w = sizes[s][0]; f.h = sizes[s][1]; f.count = f.w*f.h;
        f.input = calloc(f.count, sizeof(*f.input));
        f.output = calloc(4*f.count, sizeof(*f.output));
        if (!f.input || !f.output) return 2;
        f.alias = f.output+f.count;
        f.opaque = f.alias+f.count; f.mask = f.opaque+f.count;
        for (f.phase = 0; f.phase < 3; ++f.phase) {
            f.instance = f.api.construct(f.w, f.h);
            if (!f.instance) return 2;
            for (unsigned i = 0; i < f.count; ++i) {
                unsigned x = i%f.w, y = i/f.w;
                uint8_t *p = (uint8_t *)&f.input[i];
                p[0] = 19*x + 3*y + 13 + 7*f.phase;
                p[1] = 7*x + 17*y + 73 + 3*f.phase;
                p[2] = 11*x + 5*y + 199 + 17*f.phase;
                p[3] = f.phase == 2 ? 255 : (i%7 == 0 ? 0 : 13*x + 31*y + f.phase);
            }
            if (!strcmp(f.plugin, "perspective")) nearest(&f, 1);
            else if (!strcmp(f.plugin, "lenscorrection")) nearest(&f, 0);
            else if (!strcmp(f.plugin, "c0rners")) corners(&f);
            else if (!strcmp(f.plugin, "defish0r")) fish(&f);
            else if (!strcmp(f.plugin, "whirlpinch0r")) whirl(&f);
            else return 2;
            f.api.destruct(f.instance);
        }
        free(f.input); free(f.output);
    }
    if (f.dump && fclose(f.dump)) return 2;
    deinit(); dlclose(lib);
    printf("%s frames=%d failed=%d\n", f.plugin, f.frames, f.failed);
    return f.failed != 0;
}
