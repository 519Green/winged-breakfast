/* Winged Breakfast screensaver for Linux (SDL2).
 *
 *   winged-breakfast                 run full screen on every monitor; any key or mouse movement exits
 *   winged-breakfast --window        run in a resizable window (Esc closes)
 *   winged-breakfast --settings      sliders for speed, toasters and slices of toast
 *   winged-breakfast --root          draw into the window XScreenSaver provides
 *   winged-breakfast --window-id ID  draw into an existing X11 window
 *   winged-breakfast --speed N --toasters N --toast N    override the saved settings for this run
 *   winged-breakfast --bench W H out.bmp [frames]        render offscreen, save a frame and timings
 *
 * The artwork is embedded, so the program is a single file. Build with make.
 */

#include <SDL.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"
#include "font.h"

/* ---------- embedded files ---------- */

#define ASSET(sym, path) \
    __asm__(".pushsection .rodata\n.globl " #sym "\n" #sym ":\n.incbin \"" path "\"\n" \
            ".globl " #sym "_end\n" #sym "_end:\n.popsection\n"); \
    extern const unsigned char sym[], sym##_end[];

ASSET(a_flap1, "../sprites/flap_01.png") ASSET(a_flap2, "../sprites/flap_02.png")
ASSET(a_flap3, "../sprites/flap_03.png") ASSET(a_flap4, "../sprites/flap_04.png")
ASSET(a_flap5, "../sprites/flap_05.png") ASSET(a_flap6, "../sprites/flap_06.png")
ASSET(a_flap7, "../sprites/flap_07.png") ASSET(a_flap8, "../sprites/flap_08.png")
ASSET(a_toast1, "../sprites/toast_1268_16.png") ASSET(a_toast2, "../sprites/toast_1698_217.png")
ASSET(a_toast3, "../sprites/toast_781_453.png") ASSET(a_toast4, "../sprites/toast_1958_510.png")
ASSET(a_toast5, "../sprites/toast_1428_1354.png")
ASSET(a_font, "font.png")

/* ---------- settings ---------- */

#define SPEED_MIN 25
#define SPEED_MAX 300
#define COUNT_MAX 30

typedef struct { int speed, toasters, toast; } Settings;   /* speed in percent, counts per monitor */
static Settings cfg = { 100, 8, 7 };

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void config_path(char *out, size_t n, int dir_only)
{
    const char *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    char dir[900];
    if (xdg && *xdg) snprintf(dir, sizeof dir, "%s/winged-breakfast", xdg);
    else snprintf(dir, sizeof dir, "%s/.config/winged-breakfast", home ? home : ".");
    if (dir_only) snprintf(out, n, "%s", dir);
    else snprintf(out, n, "%s/settings.conf", dir);
}

static void settings_load(void)
{
    char path[1024], key[32];
    int v;
    FILE *f;
    config_path(path, sizeof path, 0);
    f = fopen(path, "r");
    if (!f) return;
    while (fscanf(f, " %31[a-z] = %d", key, &v) == 2) {
        if (!strcmp(key, "speed")) cfg.speed = clampi(v, SPEED_MIN, SPEED_MAX);
        else if (!strcmp(key, "toasters")) cfg.toasters = clampi(v, 0, COUNT_MAX);
        else if (!strcmp(key, "toast")) cfg.toast = clampi(v, 0, COUNT_MAX);
    }
    fclose(f);
}

static int settings_save(void)
{
    char path[1024], *p;
    FILE *f;
    config_path(path, sizeof path, 1);
    for (p = path + 1; *p; p++)
        if (*p == '/') { *p = 0; mkdir(path, 0755); *p = '/'; }
    mkdir(path, 0755);
    config_path(path, sizeof path, 0);
    f = fopen(path, "w");
    if (!f) { fprintf(stderr, "winged-breakfast: cannot write %s: %s\n", path, strerror(errno)); return 0; }
    fprintf(f, "speed=%d\ntoasters=%d\ntoast=%d\n", cfg.speed, cfg.toasters, cfg.toast);
    fclose(f);
    return 1;
}

/* ---------- artwork ---------- */

#define SRC_W 2310.0f       /* frame the on-screen proportions are based on */
#define SRC_H 1728.0f
#define FLAP_SCALE 0.77f    /* brings the wingbeat frames to the toast's scale */
#define N_FLAP 8
#define N_TOAST 5
#define N_SPRITES (N_FLAP + N_TOAST)
#define N_SIZES 3

typedef struct {
    const unsigned char *png, *png_end;
    float ax, ay;           /* anchor: the same point on the body in every wingbeat frame */
    unsigned char *rgba;
    int w, h;
} Sprite;

static Sprite art[N_SPRITES] = {
    { a_flap1, a_flap1_end, 163, 398 }, { a_flap2, a_flap2_end, 239, 345 },
    { a_flap3, a_flap3_end, 319, 231 }, { a_flap4, a_flap4_end, 307, 190 },
    { a_flap5, a_flap5_end, 280, 191 }, { a_flap6, a_flap6_end, 289, 191 },
    { a_flap7, a_flap7_end, 262, 313 }, { a_flap8, a_flap8_end, 185, 380 },
    { a_toast1, a_toast1_end, 118.8f, 89.1f }, { a_toast2, a_toast2_end, 119.8f, 89.2f },
    { a_toast3, a_toast3_end, 120.6f, 90.4f }, { a_toast4, a_toast4_end, 119.1f, 90.4f },
    { a_toast5, a_toast5_end, 119.5f, 90.3f },
};
static const float SIZES[N_SIZES] = { 0.85f, 0.97f, 1.1f };

static unsigned char *font_rgba;
static int font_w, font_h;

static void die(const char *what, const char *why)
{
    fprintf(stderr, "winged-breakfast: %s: %s\n", what, why);
    exit(1);
}

static void art_load(void)
{
    int i, n;
    for (i = 0; i < N_SPRITES; i++) {
        art[i].rgba = stbi_load_from_memory(art[i].png, (int)(art[i].png_end - art[i].png), &art[i].w, &art[i].h, &n, 4);
        if (!art[i].rgba) die("cannot decode a sprite", stbi_failure_reason());
    }
    font_rgba = stbi_load_from_memory(a_font, (int)(a_font_end - a_font), &font_w, &font_h, &n, 4);
    if (!font_rgba) die("cannot decode the font", stbi_failure_reason());
}

/* Shrinks an image by averaging the source pixels each new pixel covers. */
static unsigned char *shrink(const unsigned char *src, int sw, int sh, int dw, int dh)
{
    float *tmp = malloc(sizeof(float) * 4 * dw * sh);
    unsigned char *dst = malloc(4 * (size_t)dw * dh);
    float fx = (float)sw / dw, fy = (float)sh / dh;
    int x, y, k, c;
    if (!tmp || !dst) die("out of memory", "scaling a sprite");
    for (y = 0; y < sh; y++)
        for (x = 0; x < dw; x++) {
            float a0 = x * fx, a1 = a0 + fx, acc[4] = { 0, 0, 0, 0 };
            for (k = (int)a0; k < sw && k < a1; k++) {
                float lo = k > a0 ? k : a0, hi = (k + 1) < a1 ? (k + 1) : a1, wgt = hi - lo;
                const unsigned char *p = src + 4 * ((size_t)y * sw + k);
                float al = p[3] / 255.0f * wgt;
                acc[0] += p[0] * al; acc[1] += p[1] * al; acc[2] += p[2] * al; acc[3] += al;
            }
            for (c = 0; c < 4; c++) tmp[4 * ((size_t)y * dw + x) + c] = acc[c] / fx;
        }
    for (y = 0; y < dh; y++) {
        float a0 = y * fy, a1 = a0 + fy;
        for (x = 0; x < dw; x++) {
            float acc[4] = { 0, 0, 0, 0 };
            unsigned char *q = dst + 4 * ((size_t)y * dw + x);
            for (k = (int)a0; k < sh && k < a1; k++) {
                float lo = k > a0 ? k : a0, hi = (k + 1) < a1 ? (k + 1) : a1, wgt = hi - lo;
                const float *p = tmp + 4 * ((size_t)k * dw + x);
                for (c = 0; c < 4; c++) acc[c] += p[c] * wgt;
            }
            acc[3] /= fy;       /* alpha 0..1; colour sums are premultiplied */
            for (c = 0; c < 3; c++) {
                float v = acc[3] > 0.0001f ? acc[c] / fy / acc[3] : 0;
                q[c] = (unsigned char)(v > 255 ? 255 : v + 0.5f);
            }
            q[3] = (unsigned char)(acc[3] >= 1 ? 255 : acc[3] * 255 + 0.5f);
        }
    }
    free(tmp);
    return dst;
}

/* ---------- one drawing surface: a monitor, a window, or an offscreen image ---------- */

typedef struct {
    int toaster, zi, slice, placed;
    float x, y, z, speed, phase, period, wobble;
} Flyer;

typedef struct { SDL_Texture *tex; float w, h; } Scaled;

typedef struct {
    SDL_Window *win;
    SDL_Renderer *r;
    int w, h;
    float s, clock;
    Flyer f[2 * COUNT_MAX];
    int n;
    Scaled cache[N_SPRITES][N_SIZES];
    SDL_Texture *font;
} Screen;

/* Flight direction on screen (y down): the way the toasters face in the artwork. */
#define DIR_X (-0.94f)
#define DIR_Y 0.34f

static float rnd(void) { return (float)(rand() / (RAND_MAX + 1.0)); }

static SDL_Texture *make_texture(SDL_Renderer *r, const unsigned char *rgba, int w, int h)
{
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!t) die("cannot create a texture", SDL_GetError());
    SDL_UpdateTexture(t, NULL, rgba, w * 4);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}

static void cache_clear(Screen *sc)
{
    int i, j;
    for (i = 0; i < N_SPRITES; i++)
        for (j = 0; j < N_SIZES; j++)
            if (sc->cache[i][j].tex) { SDL_DestroyTexture(sc->cache[i][j].tex); sc->cache[i][j].tex = NULL; }
}

static float sprite_scale(const Screen *sc, int sprite, int zi)
{
    return sc->s * SIZES[zi] * (sprite < N_FLAP ? FLAP_SCALE : 1.0f);
}

/* The artwork is shrunk once per size on the CPU, so drawing is a plain copy. */
static Scaled *scaled(Screen *sc, int sprite, int zi)
{
    Scaled *c = &sc->cache[sprite][zi];
    if (!c->tex) {
        const Sprite *sp = &art[sprite];
        float scale = sprite_scale(sc, sprite, zi);
        if (scale < 1.0f) {
            int w = (int)ceilf(sp->w * scale), h = (int)ceilf(sp->h * scale);
            unsigned char *px;
            if (w < 1) w = 1;
            if (h < 1) h = 1;
            px = shrink(sp->rgba, sp->w, sp->h, w, h);
            c->tex = make_texture(sc->r, px, w, h);
            free(px);
            c->w = (float)w; c->h = (float)h;
        } else {
            c->tex = make_texture(sc->r, sp->rgba, sp->w, sp->h);
            c->w = sp->w * scale; c->h = sp->h * scale;
        }
    }
    return c;
}

static float margin(const Screen *sc, const Flyer *f) { return 330 * sc->s * f->z; }

static int too_close(const Screen *sc, const Flyer *f)
{
    int i;
    float lim = 300 * sc->s;
    for (i = 0; i < sc->n; i++) {
        const Flyer *o = &sc->f[i];
        float dx = o->x - f->x, dy = o->y - f->y;
        if (o == f || !o->placed) continue;
        if (dx * dx + dy * dy < lim * lim) return 1;
    }
    return 0;
}

static void place(Screen *sc, Flyer *f, int anywhere)
{
    float m = margin(sc, f);
    int tries;
    for (tries = 0; tries < 25; tries++) {
        if (anywhere) {
            f->x = rnd() * (sc->w + 2 * m) - m;
            f->y = rnd() * (sc->h + 2 * m) - m;
        } else {
            float w_top = sc->w * fabsf(DIR_Y), w_right = sc->h * fabsf(DIR_X);
            if (rnd() * (w_top + w_right) < w_top) { f->x = rnd() * sc->w + m; f->y = -m; }
            else { f->x = sc->w + m; f->y = rnd() * sc->h - m; }
        }
        if (!too_close(sc, f)) break;
    }
    f->placed = 1;
}

static int by_z(const void *a, const void *b)
{
    float d = ((const Flyer *)a)->z - ((const Flyer *)b)->z;
    return d < 0 ? -1 : d > 0;
}

static void flock_build(Screen *sc, int w, int h)
{
    int i;
    cache_clear(sc);
    sc->w = w < 1 ? 1 : w;
    sc->h = h < 1 ? 1 : h;
    sc->s = fmaxf(sc->w / SRC_W, sc->h / SRC_H);
    sc->n = cfg.toasters + cfg.toast;
    for (i = 0; i < sc->n; i++) {
        Flyer *f = &sc->f[i];
        f->toaster = i < cfg.toasters;
        f->zi = rand() % N_SIZES;
        f->z = SIZES[f->zi];
        f->speed = (95 + rnd() * 50) * f->z;
        f->phase = rnd();
        f->period = 0.6f + rnd() * 0.2f;
        f->wobble = rnd() * 6.283f;
        f->slice = N_FLAP + rand() % N_TOAST;
        f->placed = 0;
    }
    qsort(sc->f, sc->n, sizeof(Flyer), by_z);
    for (i = 0; i < sc->n; i++) place(sc, &sc->f[i], 1);
}

static void flock_update(Screen *sc, float dt)
{
    int i;
    float speed = cfg.speed / 100.0f;
    sc->clock += dt;
    for (i = 0; i < sc->n; i++) {
        Flyer *f = &sc->f[i];
        float v = f->speed * sc->s * speed, m = margin(sc, f);
        f->x += DIR_X * v * dt;
        f->y += DIR_Y * v * dt;
        f->phase += dt / f->period;
        f->phase -= floorf(f->phase);
        if (f->x < -m || f->y > sc->h + m) place(sc, f, 0);
    }
}

static void draw_sprite(Screen *sc, int sprite, int zi, float x, float y, float alpha)
{
    Scaled *c;
    float scale = sprite_scale(sc, sprite, zi);
    SDL_FRect d;
    if (alpha <= 0.004f) return;
    c = scaled(sc, sprite, zi);
    d.x = roundf(x - art[sprite].ax * scale);
    d.y = roundf(y - art[sprite].ay * scale);
    d.w = c->w; d.h = c->h;
    SDL_SetTextureAlphaMod(c->tex, alpha >= 0.996f ? 255 : (Uint8)(alpha * 255 + 0.5f));
    SDL_RenderCopyF(sc->r, c->tex, NULL, &d);
}

static void flock_draw(Screen *sc)
{
    int k;
    SDL_SetRenderDrawColor(sc->r, 0, 0, 0, 255);
    SDL_RenderClear(sc->r);
    for (k = 0; k < sc->n; k++) {
        const Flyer *f = &sc->f[k];
        float scale = sc->s * f->z;
        if (f->toaster) {
            /* Step through the eight frames. Each is held, then blended briefly into the next. */
            float pos = f->phase * N_FLAP;
            int i = (int)pos % N_FLAP, j = (i + 1) % N_FLAP;
            float t = fmaxf(0, (pos - floorf(pos) - 0.55f) / 0.45f);
            /* The body lifts as the wings come down and sinks as they rise. */
            float y = f->y + cosf(f->phase * 6.2831853f) * 7 * scale;
            if (t < 0.5f) {
                draw_sprite(sc, i, f->zi, f->x, y, 1);
                draw_sprite(sc, j, f->zi, f->x, y, t * 2);
            } else {
                draw_sprite(sc, i, f->zi, f->x, y, (1 - t) * 2);
                draw_sprite(sc, j, f->zi, f->x, y, 1);
            }
        } else {
            float bob = sinf(sc->clock * 1.3f + f->wobble) * 5 * scale;
            draw_sprite(sc, f->slice, f->zi, f->x, f->y + bob, 1);
        }
    }
}

/* ---------- windows ---------- */

static void screen_open(Screen *sc, SDL_Window *win, int vsync)
{
    int w, h;
    memset(sc, 0, sizeof *sc);
    sc->win = win;
    sc->r = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
    if (!sc->r) sc->r = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!sc->r) die("cannot create a renderer", SDL_GetError());
    SDL_GetRendererOutputSize(sc->r, &w, &h);
    flock_build(sc, w, h);
}

static void screen_close(Screen *sc)
{
    cache_clear(sc);
    if (sc->font) SDL_DestroyTexture(sc->font);
    if (sc->r) SDL_DestroyRenderer(sc->r);
    if (sc->win) SDL_DestroyWindow(sc->win);
}

/* Keeps the pace near 60 frames a second where the display does not do it for us. */
static float frame_dt(Uint64 *last)
{
    Uint64 freq = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
    double dt = (double)(now - *last) / freq;
    if (dt < 0.012) {
        SDL_Delay((Uint32)((1.0 / 60 - dt) * 1000));
        now = SDL_GetPerformanceCounter();
        dt = (double)(now - *last) / freq;
    }
    *last = now;
    return (float)(dt > 0.1 ? 0.1 : dt);
}

enum { MODE_FULL, MODE_WINDOW, MODE_FOREIGN };

#define MAX_SCREENS 16

static int run_saver(int mode, unsigned long xid)
{
    static Screen screens[MAX_SCREENS];
    int n = 0, i, running = 1;
    float moved = 0;
    Uint64 last;
    Uint32 started;

    if (mode == MODE_FOREIGN) {
        SDL_Window *w = SDL_CreateWindowFrom((void *)(uintptr_t)xid);
        if (!w) die("cannot use the given window", SDL_GetError());
        screen_open(&screens[n++], w, 1);
    } else if (mode == MODE_WINDOW) {
        SDL_Window *w = SDL_CreateWindow("Winged Breakfast", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                         1120, 630, SDL_WINDOW_RESIZABLE);
        if (!w) die("cannot open a window", SDL_GetError());
        screen_open(&screens[n++], w, 1);
    } else {
        int displays = SDL_GetNumVideoDisplays();
        for (i = 0; i < displays && n < MAX_SCREENS; i++) {
            /* Sized to the monitor as well as flagged full screen, so it also covers the
               screen where no window manager is running. */
            SDL_Rect b = { SDL_WINDOWPOS_UNDEFINED_DISPLAY(i), SDL_WINDOWPOS_UNDEFINED_DISPLAY(i), 640, 480 };
            SDL_Window *w;
            SDL_GetDisplayBounds(i, &b);
            w = SDL_CreateWindow("Winged Breakfast", b.x, b.y, b.w, b.h,
                                 SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_BORDERLESS);
            if (!w) continue;
            screen_open(&screens[n], w, n == 0);
            n++;
        }
        if (!n) die("cannot open a full screen window", SDL_GetError());
        SDL_ShowCursor(SDL_DISABLE);
    }

    started = SDL_GetTicks();
    last = SDL_GetPerformanceCounter();
    while (running) {
        SDL_Event e;
        float dt;
        while (SDL_PollEvent(&e)) {
            int settled = SDL_GetTicks() - started > 500;   /* ignore the pointer settling as the windows open */
            switch (e.type) {
            case SDL_QUIT:
                running = 0;
                break;
            case SDL_KEYDOWN:
                if (mode == MODE_FULL || (mode == MODE_WINDOW && e.key.keysym.sym == SDLK_ESCAPE)) running = 0;
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (mode == MODE_FULL && settled) running = 0;
                break;
            case SDL_MOUSEMOTION:
                if (mode == MODE_FULL && settled) {
                    moved += fabsf((float)e.motion.xrel) + fabsf((float)e.motion.yrel);
                    if (moved > 12) running = 0;
                }
                break;
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
                    for (i = 0; i < n; i++)
                        if (SDL_GetWindowID(screens[i].win) == e.window.windowID) {
                            int w, h;
                            SDL_GetRendererOutputSize(screens[i].r, &w, &h);
                            if (w != screens[i].w || h != screens[i].h) flock_build(&screens[i], w, h);
                        }
                if (e.window.event == SDL_WINDOWEVENT_CLOSE) running = 0;
                break;
            }
        }
        dt = frame_dt(&last);
        for (i = 0; i < n; i++) {
            flock_update(&screens[i], dt);
            flock_draw(&screens[i]);
            SDL_RenderPresent(screens[i].r);
        }
    }
    for (i = 0; i < n; i++) {
        if (mode == MODE_FOREIGN) screens[i].win = NULL;    /* not ours to destroy */
        screen_close(&screens[i]);
    }
    return 0;
}

/* ---------- settings screen ---------- */

#define UI_W 720
#define UI_H 450

static float text_width(const char *s, float size)
{
    float w = 0;
    for (; *s; s++)
        if (*s >= FONT_FIRST && *s <= FONT_LAST) w += FONT_ADV[*s - FONT_FIRST];
    return w * size;
}

static void text(Screen *sc, float x, float y, const char *s, float size, Uint8 r, Uint8 g, Uint8 b)
{
    SDL_SetTextureColorMod(sc->font, r, g, b);
    for (; *s; s++) {
        int c = *s - FONT_FIRST;
        SDL_Rect src;
        SDL_FRect dst;
        if (*s < FONT_FIRST || *s > FONT_LAST) continue;
        src.x = (c % FONT_COLS) * FONT_CELL_W; src.y = (c / FONT_COLS) * FONT_CELL_H;
        src.w = FONT_CELL_W; src.h = FONT_CELL_H;
        dst.x = x - size; dst.y = y - size; dst.w = FONT_CELL_W * size; dst.h = FONT_CELL_H * size;
        SDL_RenderCopyF(sc->r, sc->font, &src, &dst);
        x += FONT_ADV[c] * size;
    }
}

static void fill(Screen *sc, float x, float y, float w, float h, Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
    SDL_FRect q;
    q.x = x; q.y = y; q.w = w; q.h = h;
    SDL_SetRenderDrawColor(sc->r, r, g, b, a);
    SDL_RenderFillRectF(sc->r, &q);
}

typedef struct { const char *label; int *value, lo, hi, step; const char *unit; } Slider;

#define ROW_Y(i) (118 + (i) * 78)
#define TRACK_X 330.0f
#define TRACK_W 260.0f
#define BTN_Y 368.0f
#define BTN_H 44.0f
#define SAVE_X 396.0f
#define CANCEL_X 546.0f
#define BTN_W 134.0f

static int slider_from_x(const Slider *s, float x)
{
    float t = (x - TRACK_X) / TRACK_W;
    int v = s->lo + (int)floorf(t * (s->hi - s->lo) / s->step + 0.5f) * s->step;
    return clampi(v, s->lo, s->hi);
}

static int inside(float x, float y, float rx, float ry, float rw, float rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static int run_settings(void)
{
    static Screen sc;
    Settings saved = cfg;
    Slider sl[3];
    int sel = 0, drag = -1, result = -1, i;
    Uint64 last;
    SDL_Window *win;

    sl[0].label = "Speed"; sl[0].value = &cfg.speed; sl[0].lo = SPEED_MIN; sl[0].hi = SPEED_MAX; sl[0].step = 5; sl[0].unit = "%";
    sl[1].label = "Toasters"; sl[1].value = &cfg.toasters; sl[1].lo = 0; sl[1].hi = COUNT_MAX; sl[1].step = 1; sl[1].unit = "";
    sl[2].label = "Slices of toast"; sl[2].value = &cfg.toast; sl[2].lo = 0; sl[2].hi = COUNT_MAX; sl[2].step = 1; sl[2].unit = "";

    win = SDL_CreateWindow("Winged Breakfast settings", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, UI_W, UI_H, 0);
    if (!win) die("cannot open the settings window", SDL_GetError());
    screen_open(&sc, win, 1);
    SDL_RenderSetLogicalSize(sc.r, UI_W, UI_H);
    flock_build(&sc, UI_W, UI_H);
    sc.font = make_texture(sc.r, font_rgba, font_w, font_h);
    SDL_SetRenderDrawBlendMode(sc.r, SDL_BLENDMODE_BLEND);

    last = SDL_GetPerformanceCounter();
    while (result < 0) {
        SDL_Event e;
        Settings before = cfg;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT:
                result = 0;
                break;
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_CLOSE) result = 0;
                break;
            case SDL_KEYDOWN:
                switch (e.key.keysym.sym) {
                case SDLK_ESCAPE: result = 0; break;
                case SDLK_RETURN: case SDLK_KP_ENTER: result = 1; break;
                case SDLK_UP: sel = (sel + 2) % 3; break;
                case SDLK_DOWN: case SDLK_TAB: sel = (sel + 1) % 3; break;
                case SDLK_LEFT: *sl[sel].value = clampi(*sl[sel].value - sl[sel].step, sl[sel].lo, sl[sel].hi); break;
                case SDLK_RIGHT: *sl[sel].value = clampi(*sl[sel].value + sl[sel].step, sl[sel].lo, sl[sel].hi); break;
                }
                break;
            case SDL_MOUSEBUTTONDOWN: {
                float x = (float)e.button.x, y = (float)e.button.y;
                for (i = 0; i < 3; i++)
                    if (inside(x, y, TRACK_X - 14, ROW_Y(i) - 8, TRACK_W + 28, 50)) {
                        sel = drag = i;
                        *sl[i].value = slider_from_x(&sl[i], x);
                    }
                if (inside(x, y, SAVE_X, BTN_Y, BTN_W, BTN_H)) result = 1;
                if (inside(x, y, CANCEL_X, BTN_Y, BTN_W, BTN_H)) result = 0;
                break;
            }
            case SDL_MOUSEMOTION:
                if (drag >= 0) *sl[drag].value = slider_from_x(&sl[drag], (float)e.motion.x);
                break;
            case SDL_MOUSEBUTTONUP:
                drag = -1;
                break;
            }
        }
        /* The picture behind the sliders shows the settings as they change. */
        if (before.toasters != cfg.toasters || before.toast != cfg.toast) flock_build(&sc, UI_W, UI_H);

        flock_update(&sc, frame_dt(&last));
        flock_draw(&sc);
        fill(&sc, 0, 0, UI_W, UI_H, 0, 0, 0, 150);
        text(&sc, 40, 28, "Winged Breakfast", 1.2f, 255, 255, 255);
        for (i = 0; i < 3; i++) {
            char num[32];
            float y = (float)ROW_Y(i), t = (float)(*sl[i].value - sl[i].lo) / (sl[i].hi - sl[i].lo);
            Uint8 hi = i == sel ? 255 : 200;
            snprintf(num, sizeof num, "%d%s", *sl[i].value, sl[i].unit);
            text(&sc, 40, y, sl[i].label, 0.8f, hi, hi, i == sel ? 255 : 200);
            fill(&sc, TRACK_X, y + 13, TRACK_W, 6, 90, 90, 96, 255);
            fill(&sc, TRACK_X, y + 13, TRACK_W * t, 6, 232, 170, 60, 255);
            fill(&sc, TRACK_X + TRACK_W * t - 7, y + 2, 14, 28, i == sel ? 255 : 210, i == sel ? 255 : 210, i == sel ? 255 : 210, 255);
            text(&sc, TRACK_X + TRACK_W + 26, y, num, 0.8f, hi, hi, hi);
        }
        fill(&sc, SAVE_X, BTN_Y, BTN_W, BTN_H, 232, 170, 60, 255);
        text(&sc, SAVE_X + (BTN_W - text_width("Save", 0.8f)) / 2, BTN_Y + 7, "Save", 0.8f, 20, 20, 20);
        fill(&sc, CANCEL_X, BTN_Y, BTN_W, BTN_H, 70, 70, 76, 255);
        text(&sc, CANCEL_X + (BTN_W - text_width("Cancel", 0.8f)) / 2, BTN_Y + 7, "Cancel", 0.8f, 235, 235, 235);
        text(&sc, 40, BTN_Y + 2, "Arrow keys adjust.", 0.5f, 170, 170, 170);
        text(&sc, 40, BTN_Y + 24, "Enter saves, Esc cancels.", 0.5f, 170, 170, 170);
        SDL_RenderPresent(sc.r);
    }
    screen_close(&sc);
    if (result == 1) return settings_save() ? 0 : 1;
    cfg = saved;
    return 0;
}

/* ---------- offscreen test ---------- */

static int run_bench(int w, int h, const char *out, int frames, int ui)
{
    static Screen sc;
    SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    Uint64 t0;
    double ms;
    int i;
    if (!surf) die("cannot create the image", SDL_GetError());
    memset(&sc, 0, sizeof sc);
    sc.r = SDL_CreateSoftwareRenderer(surf);
    if (!sc.r) die("cannot create a renderer", SDL_GetError());
    flock_build(&sc, w, h);
    flock_draw(&sc);    /* builds the scaled artwork, so the timing below is drawing only */
    t0 = SDL_GetPerformanceCounter();
    for (i = 0; i < frames; i++) {
        flock_update(&sc, 1.0f / 60);
        flock_draw(&sc);
    }
    ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000 / SDL_GetPerformanceFrequency() / frames;
    if (ui) {   /* also exercise the text drawing */
        sc.font = make_texture(sc.r, font_rgba, font_w, font_h);
        text(&sc, 20, 20, "Winged Breakfast 0123456789%", 1, 255, 255, 255);
    }
    SDL_RenderPresent(sc.r);
    if (SDL_SaveBMP(surf, out) != 0) die("cannot save the image", SDL_GetError());
    printf("%dx%d, %d toasters, %d toast: %.2f ms per frame over %d frames\n", w, h, cfg.toasters, cfg.toast, ms, frames);
    return 0;
}

/* ---------- start ---------- */

static void usage(void)
{
    puts("Winged Breakfast screensaver\n"
         "  winged-breakfast                 full screen on every monitor; any key or mouse movement exits\n"
         "  winged-breakfast --window        resizable window (Esc closes)\n"
         "  winged-breakfast --settings      sliders for speed, toasters and slices of toast\n"
         "  winged-breakfast --root          draw into the window XScreenSaver provides\n"
         "  winged-breakfast --window-id ID  draw into an existing X11 window\n"
         "  --speed N (25-300)  --toasters N (0-30)  --toast N (0-30)   override the saved settings");
}

int main(int argc, char **argv)
{
    int mode = MODE_FULL, want_settings = 0, want_root = 0, bench = 0, bw = 0, bh = 0, bframes = 300, i;
    unsigned long xid = 0;
    const char *bout = NULL, *env;

    settings_load();
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        while (a[0] == '-' && a[1] == '-') a++;     /* accept -option and --option */
        if (!strcmp(a, "-window")) mode = MODE_WINDOW;
        else if (!strcmp(a, "-settings")) want_settings = 1;
        else if (!strcmp(a, "-root")) want_root = 1;
        else if (!strcmp(a, "-window-id") && i + 1 < argc) xid = strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "-speed") && i + 1 < argc) cfg.speed = clampi(atoi(argv[++i]), SPEED_MIN, SPEED_MAX);
        else if (!strcmp(a, "-toasters") && i + 1 < argc) cfg.toasters = clampi(atoi(argv[++i]), 0, COUNT_MAX);
        else if (!strcmp(a, "-toast") && i + 1 < argc) cfg.toast = clampi(atoi(argv[++i]), 0, COUNT_MAX);
        else if ((!strcmp(a, "-bench") || !strcmp(a, "-bench-ui")) && i + 3 < argc) {
            bench = !strcmp(a, "-bench") ? 1 : 2;
            bw = atoi(argv[i + 1]); bh = atoi(argv[i + 2]); bout = argv[i + 3];
            i += 3;
            if (i + 1 < argc && atoi(argv[i + 1]) > 0) bframes = atoi(argv[++i]);
        }
        else if (!strcmp(a, "-help") || !strcmp(a, "-h")) { usage(); return 0; }
        else { fprintf(stderr, "winged-breakfast: unknown option %s\n", argv[i]); usage(); return 2; }
    }

    /* XScreenSaver names the window to draw on in the environment. */
    env = getenv("XSCREENSAVER_WINDOW");
    if (!xid && want_root && env && *env) xid = strtoul(env, NULL, 0);
    if (xid) mode = MODE_FOREIGN;

    if (bench) SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    else if (mode == MODE_FOREIGN) SDL_setenv("SDL_VIDEODRIVER", "x11", 1);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) die("cannot start video", SDL_GetError());
    srand((unsigned)time(NULL));
    art_load();

    if (bench) i = run_bench(bw, bh, bout, bframes, bench == 2);
    else if (want_settings) i = run_settings();
    else i = run_saver(mode, xid);
    SDL_Quit();
    return i;
}
