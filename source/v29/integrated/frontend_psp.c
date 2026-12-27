#include "cores/psp_api.h"
/* NUPlay's emulators: one front end (amariscalc) for a libretro core, built once for each core it is linked with:
 *   NUPlay PSX   PCSX-ReARMed (GPL-2.0)        NUPlay GB    Gambatte (GPL-2.0), Game Boy and Game Boy Color
 *   NUPlay GBA   gpSP (GPL-2.0)                NUPlay NES   FCEUmm (GPL-2.0)
 *   NUPlay MD    Genesis Plus GX (non-commercial license): Mega Drive, Master System, Game Gear
 * The core is linked into the program, so each program as built is under its core's license; this file's source ships beside it.
 *
 * NUPlay starts it through hbmenu's next-load API:   "<this NRO>" "<game file>" "home=<system folder>" "menu=<NUPlay.nro>"
 * and it goes back to NUPlay when the game is left. Its folders, in the system's folder (/switch/GAMES/emulators/<system>/):
 *   bios/     the console's BIOS, if you have dumped yours; without one the core's own is used (where it has one)
 *   saves/    each game's saved data (<game>.srm: a memory card, a cartridge's battery; <game>.rtc: its clock)
 *   states/   save states (<game>.st0 ... .st9)          covers/   the games' covers (NUPlay shows them)
 *   <system>.cfg   settings (written with every key the first time)   log.txt   the last run (log.prev.txt the one before)
 * In a game: L3 + R3 (both sticks pressed) or a touch of the screen opens the menu.
 */
#ifndef NUPLAY_SYS
#define NUPLAY_SYS "PSX"              /* the system's folder, and the emulator's name: NUPlay PSX */
#define NUPLAY_SYS_NAME "PlayStation"
#define NUPLAY_CORE_NAME "PCSX-ReARMed"
#define NUPLAY_PSX 1
#endif
#ifndef CORE_COMMIT
#define CORE_COMMIT "?"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <stdbool.h>
#include <time.h>
#include <sys/stat.h>
#include "libretro.h"
#ifndef HOST_TEST
#include <switch.h>
#include "closing.h"
#include <unistd.h>
#define SD "sdmc:"
/* newlib declares sysconf but libnx/libounce don't give it, and the core asks it the page size (the recompiler) and the number
 * of cores: answered here (weak, so a library that gives it one day wins) */
__attribute__((weak)) long sysconf(int name)
{
    if (name == _SC_PAGESIZE) return 4096;
    if (name == _SC_NPROCESSORS_ONLN || name == _SC_NPROCESSORS_CONF) return 3;
    return -1;
}
#else
#define SD "./sdroot"
#endif
#include "font.h"

#define DEFAULT_HOME SD "/switch/GAMES/emulators/" NUPLAY_SYS
#ifndef RETRO_ENVIRONMENT_SET_SAVE_STATE_DISABLE_UNDO
#define RETRO_ENVIRONMENT_SET_SAVE_STATE_DISABLE_UNDO 0x800005   /* (the core's own number for it) */
#endif
#define DEFAULT_MENU SD "/switch/NUPlay/NUPlay.nro"
#define SW 1280
#define SH 720
#define OUT_RATE 48000

/* ---------------------------------------------------------------- log */
static FILE *g_log;
static void logf_(const char *fmt, ...)
{
    if (!g_log) return;
    va_list a;
    va_start(a, fmt);
    vfprintf(g_log, fmt, a);
    va_end(a);
    fflush(g_log);
}
static void RETRO_CALLCONV core_log(enum retro_log_level level, const char *fmt, ...)
{
    static const char *names[] = {"debug", "info", "warn", "error"};
    if (!g_log || level == RETRO_LOG_DEBUG) return;
    fprintf(g_log, "[core %s] ", names[level & 3]);
    va_list a;
    va_start(a, fmt);
    vfprintf(g_log, fmt, a);
    va_end(a);
    fflush(g_log);
}

/* ---------------------------------------------------------------- paths */
static char g_game[1024], g_menu[1024] = DEFAULT_MENU, g_base[256];
static char g_home[600] = DEFAULT_HOME, d_bios[700], d_saves[700], d_states[700], f_cfg[700];

static void make_dirs(void)
{
    mkdir(SD "/switch", 0777);
    mkdir(SD "/switch/GAMES", 0777);
    mkdir(SD "/switch/GAMES/emulators", 0777);
    mkdir(g_home, 0777);
    snprintf(d_bios, sizeof(d_bios), "%s/bios", g_home);
    snprintf(d_saves, sizeof(d_saves), "%s/saves", g_home);
    snprintf(d_states, sizeof(d_states), "%s/states", g_home);
    {   /* the settings: <folder's name, in lower case>.cfg (psx.cfg, gbc.cfg...) */
        const char *b = strrchr(g_home, '/');
        char name[64];
        snprintf(name, sizeof(name), "%s", b ? b + 1 : g_home);
        for (char *c = name; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
        snprintf(f_cfg, sizeof(f_cfg), "%s/%s.cfg", g_home, name);
    }
    mkdir(d_bios, 0777);
    mkdir(d_saves, 0777);
    mkdir(d_states, 0777);
}

/* the game's name: its file name without folder or extension (a .cue and its .bin share it) */
static void game_base(const char *path, char *out, size_t n)
{
    const char *s = strrchr(path, '/');
    s = s ? s + 1 : path;
    snprintf(out, n, "%s", s);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = 0;
}

static int write_file(const char *path, const void *data, size_t size)
{
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, size, f) == size;
    if (fclose(f)) ok = 0;
    if (!ok) { remove(tmp); return 0; }
    remove(path);
    return rename(tmp, path) == 0;
}

static void *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END)) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET)) { fclose(f); return NULL; }
    void *p = malloc(n ? (size_t)n : 1);
    if (p && fread(p, 1, (size_t)n, f) != (size_t)n) { free(p); p = NULL; }
    fclose(f);
    if (p) *size = (size_t)n;
    return p;
}

/* ---------------------------------------------------------------- settings (psx.cfg) and the core's options */
#define MAX_OPTS 160
typedef struct { char key[64]; char value[64]; char values[400]; char desc[100]; } Opt;
static Opt g_opts[MAX_OPTS];
static int g_nopts;
typedef struct { char key[64]; char value[64]; } Pair;
static Pair g_cfg[MAX_OPTS];
static int g_ncfg, g_cfg_found;
#ifdef NUPLAY_PSX
int nuplay_psx_no_jit = 1;   /* (read by the core: set before retro_init, from the JIT probe) */
#else
static int nuplay_psx_no_jit = 1;
#endif

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
    return s;
}

static const char *cfg_get(const char *key)
{
    for (int i = 0; i < g_ncfg; i++)
        if (!strcmp(g_cfg[i].key, key)) return g_cfg[i].value;
    return NULL;
}

static void cfg_set(const char *key, const char *value)
{
    for (int i = 0; i < g_ncfg; i++)
        if (!strcmp(g_cfg[i].key, key)) { snprintf(g_cfg[i].value, sizeof(g_cfg[i].value), "%s", value); return; }
    if (g_ncfg < MAX_OPTS) {
        snprintf(g_cfg[g_ncfg].key, sizeof(g_cfg[0].key), "%s", key);
        snprintf(g_cfg[g_ncfg].value, sizeof(g_cfg[0].value), "%s", value);
        g_ncfg++;
    }
}

static void cfg_load(void)
{
    FILE *f = fopen(f_cfg, "r");
    g_ncfg = 0;
    g_cfg_found = f != NULL;
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        char *s = trim(line);
        if (!*s || *s == '#') continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(s), *v = trim(eq + 1);
        if (*v == '"') { v++; char *q = strchr(v, '"'); if (q) *q = 0; }
        if (*k) cfg_set(k, v);
    }
    fclose(f);
}

/* the front end's own keys */
static const char *front_keys[][3] = {
    {"nuplay_screen", "aspect", "aspect|full|integer   (the picture's shape: the console's own, the whole screen, or whole multiples of its pixels)"},
    {"nuplay_smooth", "off", "off|on   (smoothed pixels when the picture is enlarged)"},
#ifdef NUPLAY_PSX
    {"nuplay_pad1", "dualshock", "standard|dualshock   (player 1's controller: dualshock has the two sticks and works as a plain one in games without them)"},
    {"nuplay_pad2", "standard", "standard|dualshock   (player 2: a second controller)"},
#endif
};

static const char *front_default(const char *key);
/* psx.cfg is written whole: the front end's keys, then every core option with its values and the one in use */
static void cfg_save(void)
{
    char tmp[340];
    snprintf(tmp, sizeof(tmp), "%s.tmp", f_cfg);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "# NUPlay " NUPLAY_SYS " settings, one line each: key = value. A line that starts with # is a default, not used:\n"
               "# take the # away and change the value to set it. Delete the file and it is written anew.\n"
               "# The keys nuplay_* are NUPlay's; the others are " NUPLAY_CORE_NAME "'s own options (the values each accepts are listed above it).\n\n");
    for (size_t i = 0; i < sizeof(front_keys) / sizeof(*front_keys); i++) {
        const char *v = cfg_get(front_keys[i][0]);
        fprintf(f, "# %s\n%s%s = %s\n\n", front_keys[i][2], v ? "" : "#", front_keys[i][0], v ? v : front_keys[i][1]);
    }
    for (int i = 0; i < g_nopts; i++) {
        const char *v = cfg_get(g_opts[i].key), *d = front_default(g_opts[i].key);
        fprintf(f, "# %s: %s\n%s%s = %s\n", g_opts[i].desc, g_opts[i].values, v ? "" : "#", g_opts[i].key, v ? v : d ? d : g_opts[i].value);
    }
    /* settings of other versions' options, kept */
    for (int i = 0; i < g_ncfg; i++) {
        int known = 0;
        for (size_t j = 0; j < sizeof(front_keys) / sizeof(*front_keys); j++) known |= !strcmp(front_keys[j][0], g_cfg[i].key);
        for (int j = 0; j < g_nopts; j++) known |= !strcmp(g_opts[j].key, g_cfg[i].key);
        if (!known) fprintf(f, "%s = %s\n", g_cfg[i].key, g_cfg[i].value);
    }
    if (fclose(f) == 0) { remove(f_cfg); rename(tmp, f_cfg); }
}

static const char *front_get(const char *key)
{
    const char *v = cfg_get(key);
    if (v) return v;
    for (size_t i = 0; i < sizeof(front_keys) / sizeof(*front_keys); i++)
        if (!strcmp(front_keys[i][0], key)) return front_keys[i][1];
    return "";
}

/* one option as the core declares it: "Description; first|second|third", the first being the default */
static void opt_add(const char *key, const char *decl)
{
    if (g_nopts >= MAX_OPTS || !key || !decl) return;
    Opt *o = &g_opts[g_nopts];
    for (int i = 0; i < g_nopts; i++) if (!strcmp(g_opts[i].key, key)) o = &g_opts[i];
    if (o == &g_opts[g_nopts]) g_nopts++;
    snprintf(o->key, sizeof(o->key), "%s", key);
    const char *semi = strstr(decl, "; ");
    size_t dl = semi ? (size_t)(semi - decl) : strlen(decl);
    snprintf(o->desc, sizeof(o->desc), "%.*s", (int)(dl < sizeof(o->desc) - 1 ? dl : sizeof(o->desc) - 1), decl);
    const char *vals = semi ? semi + 2 : "";
    snprintf(o->values, sizeof(o->values), "%s", vals);
    const char *bar = strchr(vals, '|');
    size_t vl = bar ? (size_t)(bar - vals) : strlen(vals);
    snprintf(o->value, sizeof(o->value), "%.*s", (int)(vl < sizeof(o->value) - 1 ? vl : sizeof(o->value) - 1), vals);
}

/* what this front end asks of the core, unless psx.cfg says otherwise */
static const char *front_default(const char *key)
{
#ifndef NUPLAY_PSX
    (void)key;
    return NULL;
#endif
    if (!strcmp(key, "pcsx_rearmed_drc")) return nuplay_psx_no_jit ? "disabled" : "enabled";
    if (!strcmp(key, "pcsx_rearmed_drc_thread")) return "disabled";
    if (!strcmp(key, "pcsx_rearmed_memcard1")) return "libretro";
    return NULL;
}

static bool opt_value(const char *key, const char **value)
{
    static char held[64];
    const char *v = cfg_get(key);
    if (!strcmp(key, "pcsx_rearmed_drc") && nuplay_psx_no_jit) v = "disabled";   /* no JIT: never the recompiler */
    if (!v) v = front_default(key);
    if (!v) for (int i = 0; i < g_nopts; i++) if (!strcmp(g_opts[i].key, key)) { v = g_opts[i].value; break; }
    if (!v) return false;
    snprintf(held, sizeof(held), "%s", v);
    *value = held;
    return true;
}

/* ---------------------------------------------------------------- video */
static uint32_t *g_frame;             /* the core's last picture, RGBA */
static unsigned g_fw, g_fh;
static enum retro_pixel_format g_fmt = RETRO_PIXEL_FORMAT_0RGB1555;
static uint32_t *g_lut565, *g_lut1555;
static struct retro_system_av_info g_av;
static double g_fps = 59.94;
static uint64_t g_frames_drawn;

static inline uint32_t rgba(unsigned r, unsigned g, unsigned b) { return r | g << 8 | b << 16 | 0xff000000u; }

static void video_init(void)
{
    g_frame = calloc(1024 * 512, 4);
    g_lut565 = malloc(65536 * 4);
    g_lut1555 = malloc(65536 * 4);
    if (!g_frame || !g_lut565 || !g_lut1555) return;
    for (unsigned p = 0; p < 65536; p++) {
        unsigned r = p >> 11 & 31, g = p >> 5 & 63, b = p & 31;
        g_lut565[p] = rgba(r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2);
        r = p >> 10 & 31; g = p >> 5 & 31; b = p & 31;
        g_lut1555[p] = rgba(r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2);
    }
}

static void RETRO_CALLCONV video_cb(const void *data, unsigned w, unsigned h, size_t pitch)
{
    if (!data || !g_frame || !g_lut565) return;   /* (the same picture again) */
    if (w > 1024) w = 1024;
    if (h > 512) h = 512;
    g_fw = w; g_fh = h;
    g_frames_drawn++;
    for (unsigned y = 0; y < h; y++) {
        uint32_t *d = g_frame + (size_t)y * w;
        const uint8_t *row = (const uint8_t *)data + (size_t)y * pitch;
        if (g_fmt == RETRO_PIXEL_FORMAT_XRGB8888) {
            const uint32_t *s = (const uint32_t *)row;
            for (unsigned x = 0; x < w; x++) { uint32_t p = s[x]; d[x] = (p >> 16 & 255) | (p & 0xff00) | (p & 255) << 16 | 0xff000000u; }
        } else {
            const uint16_t *s = (const uint16_t *)row;
            const uint32_t *lut = g_fmt == RETRO_PIXEL_FORMAT_RGB565 ? g_lut565 : g_lut1555;
            for (unsigned x = 0; x < w; x++) d[x] = lut[s[x]];
        }
    }
}

/* the core's picture onto the screen (pitch in pixels), with the shape psx.cfg asks for */
static void blit(uint32_t *dst, unsigned pitch)
{
    unsigned w = g_fw, h = g_fh;
    for (unsigned y = 0; y < SH; y++) memset(dst + (size_t)y * pitch, 0, SW * 4);
    if (!w || !h) return;
    const char *shape = front_get("nuplay_screen");
    unsigned ow, oh;
    if (!strcmp(shape, "full")) { ow = SW; oh = SH; }   /* ("aspect", and 0.35's "4:3": the console's own shape) */
    else if (!strcmp(shape, "integer")) {
        unsigned k = SH / h < SW / w ? SH / h : SW / w;
        if (!k) k = 1;
        ow = w * k; oh = h * k;
        if (ow > SW) ow = SW;
        if (oh > SH) oh = SH;
    } else {
        double aspect = g_av.geometry.aspect_ratio > 0 ? g_av.geometry.aspect_ratio : 4.0 / 3.0;
        oh = SH; ow = (unsigned)(SH * aspect + 0.5);
        if (ow > SW) { ow = SW; oh = (unsigned)(SW / aspect + 0.5); }
    }
    unsigned ox = (SW - ow) / 2, oy = (SH - oh) / 2;
    uint32_t sx = (uint32_t)(((uint64_t)w << 16) / ow), sy = (uint32_t)(((uint64_t)h << 16) / oh);
    if (strcmp(front_get("nuplay_smooth"), "on")) {
        static unsigned xmap[SW];
        for (unsigned x = 0; x < ow; x++) xmap[x] = (unsigned)(((uint64_t)x * sx + sx / 2) >> 16);
        for (unsigned y = 0; y < oh; y++) {
            const uint32_t *s = g_frame + (size_t)(((uint64_t)y * sy + sy / 2) >> 16) * w;
            uint32_t *d = dst + (size_t)(oy + y) * pitch + ox;
            for (unsigned x = 0; x < ow; x++) d[x] = s[xmap[x]];
        }
        return;
    }
    for (unsigned y = 0; y < oh; y++) {
        int fy = (int)((uint64_t)y * sy + sy / 2) - 32768;
        if (fy < 0) fy = 0;
        unsigned y0 = (unsigned)fy >> 16, y1 = y0 + 1 < h ? y0 + 1 : y0, wy = (unsigned)fy >> 8 & 255;
        const uint32_t *r0 = g_frame + (size_t)y0 * w, *r1 = g_frame + (size_t)y1 * w;
        uint32_t *d = dst + (size_t)(oy + y) * pitch + ox;
        for (unsigned x = 0; x < ow; x++) {
            int fx = (int)((uint64_t)x * sx + sx / 2) - 32768;
            if (fx < 0) fx = 0;
            unsigned x0 = (unsigned)fx >> 16, x1 = x0 + 1 < w ? x0 + 1 : x0, wx = (unsigned)fx >> 8 & 255;
            uint32_t a = r0[x0], b = r0[x1], c = r1[x0], e = r1[x1], out = 0xff000000u;
            for (int sh = 0; sh < 24; sh += 8) {
                unsigned top = ((a >> sh & 255) * (256 - wx) + (b >> sh & 255) * wx) >> 8;
                unsigned bot = ((c >> sh & 255) * (256 - wx) + (e >> sh & 255) * wx) >> 8;
                out |= ((top * (256 - wy) + bot * wy) >> 8) << sh;
            }
            d[x] = out;
        }
    }
}

/* ---------------------------------------------------------------- text (NUPlay's font, its smallest size) */
static unsigned char *g_glyphs;
static void font_init(void)
{
    g_glyphs = malloc(GLYPH_COUNT * GLYPH_W * GLYPH_H);
    if (!g_glyphs) return;
    size_t n = 0;
    for (size_t i = 0; i + 1 < sizeof(glyph18_rle); i += 2) {
        size_t k = glyph18_rle[i];
        if (k > (size_t)GLYPH_COUNT * GLYPH_W * GLYPH_H - n) { free(g_glyphs); g_glyphs = NULL; return; }
        memset(g_glyphs + n, glyph18_rle[i + 1], k);
        n += k;
    }
}
static unsigned glyph_of(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = *p++;
    if (c >= 0xc0) {
        int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1;
        c &= 0x3f >> more;
        while (more-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 63);
    }
    *s = (const char *)p;
    unsigned lo = 0, hi = GLYPH_COUNT;
    while (lo < hi) { unsigned mid = (lo + hi) / 2; if (glyph_codes[mid] < c) lo = mid + 1; else hi = mid; }
    return lo < GLYPH_COUNT && glyph_codes[lo] == c ? lo : GLYPH_COUNT - 1;
}
static int text_w(const char *s)
{
    int n = 0;
    while (*s) n += glyph18_adv[glyph_of(&s)];
    return n;
}
static void text(uint32_t *dst, unsigned pitch, int x, int y, const char *s, uint32_t color)
{
    if (!g_glyphs) return;
    while (*s) {
        unsigned g = glyph_of(&s);
        const unsigned char *gl = g_glyphs + (size_t)g * GLYPH_W * GLYPH_H;
        for (int j = 0; j < GLYPH_H; j++) {
            int py = y + j;
            if (py < 0 || py >= SH) continue;
            for (int i = 0; i < GLYPH_W; i++) {
                unsigned a = gl[j * GLYPH_W + i];
                int px = x + i;
                if (!a || px < 0 || px >= SW) continue;
                uint32_t *d = dst + (size_t)py * pitch + px, o = *d, out = 0xff000000u;
                for (int sh = 0; sh < 24; sh += 8) out |= (((o >> sh & 255) * (255 - a) + (color >> sh & 255) * a) / 255) << sh;
                *d = out;
            }
        }
        x += glyph18_adv[g];
    }
}
static void tint(uint32_t *dst, unsigned pitch, int x, int y, int w, int h, uint32_t color, unsigned a)
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < SH; j++) {
        uint32_t *d = dst + (size_t)j * pitch;
        for (int i = x < 0 ? 0 : x; i < x + w && i < SW; i++) {
            uint32_t o = d[i], out = 0xff000000u;
            for (int sh = 0; sh < 24; sh += 8) out |= (((o >> sh & 255) * (255 - a) + (color >> sh & 255) * a) / 255) << sh;
            d[i] = out;
        }
    }
}
static void shade(uint32_t *dst, unsigned pitch, int x, int y, int w, int h, unsigned keep)
{
    for (int j = y; j < y + h; j++) {
        if (j < 0 || j >= SH) continue;
        uint32_t *d = dst + (size_t)j * pitch;
        for (int i = x < 0 ? 0 : x; i < x + w && i < SW; i++) {
            uint32_t o = d[i];
            d[i] = ((o & 255) * keep >> 8) | (((o >> 8 & 255) * keep >> 8) << 8) | (((o >> 16 & 255) * keep >> 8) << 16) | 0xff000000u;
        }
    }
}

/* ---------------------------------------------------------------- audio: the core's rate to the console's 48 kHz */
#define RING (OUT_RATE)               /* stereo frames: one second at most */
static int16_t g_ring[RING * 2];
static unsigned g_ring_r, g_ring_w;  /* frames, modulo RING */
static double g_in_rate = 44100, g_phase, g_adjust = 1.0;
static int16_t g_last[2];
static uint64_t g_audio_in, g_audio_out;
static unsigned ring_fill(void) { return (g_ring_w - g_ring_r + RING) % RING; }

static void ring_put(int16_t l, int16_t r)
{
    if (ring_fill() >= RING - 1) return;   /* (full: the newest is dropped) */
    g_ring[g_ring_w * 2] = l;
    g_ring[g_ring_w * 2 + 1] = r;
    g_ring_w = (g_ring_w + 1) % RING;
}

/* linear interpolation; g_adjust nudges the rate by up to half a percent to keep the console's queue at its mark */
static void resample(const int16_t *in, size_t frames)
{
    double step = g_in_rate / OUT_RATE * g_adjust;
    g_audio_in += frames;
    for (size_t i = 0; i < frames; i++) {
        int16_t l = in[i * 2], r = in[i * 2 + 1];
        while (g_phase < 1.0) {
            ring_put((int16_t)(g_last[0] + (l - g_last[0]) * g_phase), (int16_t)(g_last[1] + (r - g_last[1]) * g_phase));
            g_phase += step;
        }
        g_phase -= 1.0;
        g_last[0] = l; g_last[1] = r;
    }
}
static size_t RETRO_CALLCONV audio_batch_cb(const int16_t *data, size_t frames) { resample(data, frames); return frames; }
static void RETRO_CALLCONV audio_cb(int16_t l, int16_t r) { int16_t s[2] = {l, r}; resample(s, 1); }

#define AU_SLOTS 8
#define AU_FRAMES 1024
#define AU_TARGET (AU_FRAMES * 5)
static int g_audio_on;
#ifndef HOST_TEST

/* NUPlay PSP audio tuning */
static int psp_audio_primed;
static unsigned psp_audio_empty;
static unsigned psp_audio_failed;

static AudioOutBuffer g_au[AU_SLOTS];
static int16_t *g_au_data[AU_SLOTS];
static int g_au_busy[AU_SLOTS];
static void audio_open(void)
{

    psp_audio_primed = 0;
    psp_audio_empty = 0;
    psp_audio_failed = 0;
    Result rc = audoutInitialize();
    if (R_FAILED(rc)) { logf_("audio: audoutInitialize %08x (no sound)\n", rc); return; }
    if (audoutGetSampleRate() != OUT_RATE || audoutGetChannelCount() != 2) {
        logf_("audio: the output is %u Hz, %u channels (not 48000, 2): no sound\n", audoutGetSampleRate(), audoutGetChannelCount());
        audoutExit();
        return;
    }
    for (int i = 0; i < AU_SLOTS; i++) {
        size_t sz = (AU_FRAMES * 4 + 0xfff) & ~0xfff;
        g_au_data[i] = aligned_alloc(0x1000, sz);
        if (!g_au_data[i]) { logf_("audio: no memory\n"); audoutExit(); return; }
        memset(g_au_data[i], 0, sz);
        g_au[i].next = NULL;
        g_au[i].buffer = g_au_data[i];
        g_au[i].buffer_size = sz;
        g_au[i].data_size = AU_FRAMES * 4;
        g_au[i].data_offset = 0;
    }
    rc = audoutStartAudioOut();
    if (R_FAILED(rc)) { logf_("audio: start %08x\n", rc); audoutExit(); return; }
    g_audio_on = 1;
    logf_("audio: 48000 Hz stereo, from the core's %.0f Hz\n", g_in_rate);
}
static void audio_close(void)
{
    if (!g_audio_on) return;
    audoutStopAudioOut();
    bool flushed;
    audoutFlushAudioOutBuffers(&flushed);
    audoutExit();
    g_audio_on = 0;
}
static unsigned audio_queued(void)
{
    AudioOutBuffer *released = NULL;
    u32 count = 0;
    if (R_SUCCEEDED(audoutGetReleasedAudioOutBuffer(&released, &count)))
        for (int i = 0; i < AU_SLOTS; i++) if (g_au_busy[i]) {
            bool in = true;
            if (R_SUCCEEDED(audoutContainsAudioOutBuffer(&g_au[i], &in)) && !in) g_au_busy[i] = 0;
        }
    unsigned q = 0;
    for (int i = 0; i < AU_SLOTS; i++) q += g_au_busy[i] ? AU_FRAMES : 0;
    return q;
}
static void audio_push(void)
{
    if (!g_audio_on) { g_ring_r = g_ring_w; return; }
    unsigned q = audio_queued();

    if (psp_audio_primed && !q && g_audio_out > 0) {
        psp_audio_empty++;
        psp_audio_primed = 0;
    }

    if (!psp_audio_primed) {
        if (ring_fill() < AU_FRAMES * 3)
            return;

        psp_audio_primed = 1;
    }

    /* the rate follows the queue: a little faster when it grows, a little slower when it shrinks */
    double total = q + ring_fill();
    g_adjust = 1.0 + 0.005 * (total - AU_TARGET) / AU_TARGET;
    if (g_adjust < 0.995) g_adjust = 0.995;
    if (g_adjust > 1.005) g_adjust = 1.005;
    for (int i = 0; i < AU_SLOTS && ring_fill() >= AU_FRAMES; i++) {
        if (g_au_busy[i]) continue;
        unsigned saved_ring_r = g_ring_r;

        for (unsigned k = 0; k < AU_FRAMES; k++) {
            g_au_data[i][k * 2] = g_ring[g_ring_r * 2];
            g_au_data[i][k * 2 + 1] = g_ring[g_ring_r * 2 + 1];
            g_ring_r = (g_ring_r + 1) % RING;
        }
        armDCacheFlush(g_au_data[i], AU_FRAMES * 4);
        Result append_rc = audoutAppendAudioOutBuffer(&g_au[i]);

        if (R_SUCCEEDED(append_rc)) {
            g_au_busy[i] = 1;
            g_audio_out += AU_FRAMES;
        } else {
            g_ring_r = saved_ring_r;
            psp_audio_failed++;
            if (psp_audio_failed <= 5)
                logf_("PSP audio append failed: %08x\n",
                      (unsigned)append_rc);
            break;
        }
    }
    /* far too much waiting (after a pause): the oldest is dropped */
    while (ring_fill() > AU_TARGET * 3) g_ring_r = (g_ring_r + AU_FRAMES) % RING;
}
#else
static void audio_open(void) { g_audio_on = 1; }
static void audio_close(void) { g_audio_on = 0; }
static void audio_push(void) { g_audio_out += ring_fill(); g_ring_r = g_ring_w; }
#endif

/* ---------------------------------------------------------------- input */
static uint64_t g_held[2];
static int g_stick[2][2][2];          /* pad, left/right stick, x/y (libretro: y grows downwards) */
static unsigned g_device[2];
static int g_menu_wanted;
#ifndef HOST_TEST
static PadState g_pad[2];
static int g_touch_was;
#define B_A HidNpadButton_A
#define B_B HidNpadButton_B
#define B_X HidNpadButton_X
#define B_Y HidNpadButton_Y
#define B_L HidNpadButton_L
#define B_R HidNpadButton_R
#define B_ZL HidNpadButton_ZL
#define B_ZR HidNpadButton_ZR
#define B_LS HidNpadButton_StickL
#define B_RS HidNpadButton_StickR
#define B_MINUS HidNpadButton_Minus
#define B_PLUS HidNpadButton_Plus
#define B_UP HidNpadButton_Up
#define B_DOWN HidNpadButton_Down
#define B_LEFT HidNpadButton_Left
#define B_RIGHT HidNpadButton_Right
#define B_SUP HidNpadButton_StickLUp
#define B_SDOWN HidNpadButton_StickLDown
#define B_SLEFT HidNpadButton_StickLLeft
#define B_SRIGHT HidNpadButton_StickLRight
static void input_read(void)
{
    for (int p = 0; p < 2; p++) {
        padUpdate(&g_pad[p]);
        g_held[p] = padGetButtons(&g_pad[p]);
        for (int s = 0; s < 2; s++) {
            HidAnalogStickState st = padGetStickPos(&g_pad[p], s);
            g_stick[p][s][0] = st.x;
            g_stick[p][s][1] = -st.y;
        }
    }
    HidTouchScreenState ts = {0};
    int touch = hidGetTouchScreenStates(&ts, 1) > 0 && ts.count > 0;
    if (touch && !g_touch_was) g_menu_wanted = 1;
    g_touch_was = touch;
}
#else
enum { B_A = 1, B_B = 2, B_X = 4, B_Y = 8, B_LS = 16, B_RS = 32, B_L = 64, B_R = 128, B_ZL = 256, B_ZR = 512, B_PLUS = 1024,
       B_MINUS = 2048, B_LEFT = 4096, B_UP = 8192, B_RIGHT = 16384, B_DOWN = 32768, B_SLEFT = 1 << 16, B_SUP = 1 << 17,
       B_SRIGHT = 1 << 18, B_SDOWN = 1 << 19 };
static uint64_t g_script_keys;
static void input_read(void) { g_held[0] = g_script_keys; g_held[1] = 0; }
#endif
#define MENU_COMBO (B_LS | B_RS)

static void RETRO_CALLCONV input_poll_cb(void)
{
    input_read();
    if ((g_held[0] & MENU_COMBO) == MENU_COMBO) g_menu_wanted = 1;
}

static int16_t pad_bits(unsigned port)
{
    static const uint64_t map[16] = {
        [RETRO_DEVICE_ID_JOYPAD_B] = B_B, [RETRO_DEVICE_ID_JOYPAD_Y] = B_Y, [RETRO_DEVICE_ID_JOYPAD_SELECT] = B_MINUS,
        [RETRO_DEVICE_ID_JOYPAD_START] = B_PLUS, [RETRO_DEVICE_ID_JOYPAD_UP] = B_UP, [RETRO_DEVICE_ID_JOYPAD_DOWN] = B_DOWN,
        [RETRO_DEVICE_ID_JOYPAD_LEFT] = B_LEFT, [RETRO_DEVICE_ID_JOYPAD_RIGHT] = B_RIGHT, [RETRO_DEVICE_ID_JOYPAD_A] = B_A,
        [RETRO_DEVICE_ID_JOYPAD_X] = B_X, [RETRO_DEVICE_ID_JOYPAD_L] = B_L, [RETRO_DEVICE_ID_JOYPAD_R] = B_R,
        [RETRO_DEVICE_ID_JOYPAD_L2] = B_ZL, [RETRO_DEVICE_ID_JOYPAD_R2] = B_ZR, [RETRO_DEVICE_ID_JOYPAD_L3] = B_LS,
        [RETRO_DEVICE_ID_JOYPAD_R3] = B_RS};
    uint64_t h = g_held[port];
    if ((h & MENU_COMBO) == MENU_COMBO) h &= ~(uint64_t)MENU_COMBO;   /* (the menu's buttons aren't the game's) */
    /* the left stick as the cross too, on a controller without sticks */
    if ((g_device[port] & RETRO_DEVICE_MASK) != RETRO_DEVICE_ANALOG) {
        if (h & B_SUP) h |= B_UP;
        if (h & B_SDOWN) h |= B_DOWN;
        if (h & B_SLEFT) h |= B_LEFT;
        if (h & B_SRIGHT) h |= B_RIGHT;
    }
    int16_t bits = 0;
    for (int i = 0; i < 16; i++) if (h & map[i]) bits |= (int16_t)(1 << i);
    return bits;
}

static int16_t RETRO_CALLCONV input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if (port > 1 || g_menu_wanted > 1) return 0;
    if (device == RETRO_DEVICE_JOYPAD) {
        int16_t bits = pad_bits(port);
        return id == RETRO_DEVICE_ID_JOYPAD_MASK ? bits : (bits >> id & 1);
    }
    if (device == RETRO_DEVICE_ANALOG) {
        if (index == RETRO_DEVICE_INDEX_ANALOG_BUTTON) return (pad_bits(port) >> id & 1) ? 0x7fff : 0;
        if (index > 1 || id > 1) return 0;
        int v = g_stick[port][index][id];
        return (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
    }
    return 0;
}

static unsigned pad_device(const char *name) { return !strcmp(name, "dualshock") ? RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_ANALOG, 1) : RETRO_DEVICE_JOYPAD; }
static void pads_apply(void)
{
    for (unsigned p = 0; p < 2; p++) {
        g_device[p] = pad_device(front_get(p ? "nuplay_pad2" : "nuplay_pad1"));
        retro_set_controller_port_device(p, g_device[p]);
    }
}

/* ---------------------------------------------------------------- messages on the screen */
static char g_osd[160];
static double g_osd_until;
static double now_s(void)
{
#ifndef HOST_TEST
    return (double)armGetSystemTick() / armGetSystemTickFreq();
#else
    static double t;
    return t += 1.0 / 60;
#endif
}
static void osd(const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    vsnprintf(g_osd, sizeof(g_osd), fmt, a);
    va_end(a);
    g_osd_until = now_s() + 3.0;
    logf_("osd: %s\n", g_osd);
}

/* ---------------------------------------------------------------- disc changes (the core's disk control) */
static struct retro_disk_control_ext_callback g_disk;
static int g_disk_ok;

/* ---------------------------------------------------------------- the environment */
static bool RETRO_CALLCONV environ_cb(unsigned cmd, void *data)
{
    /* (no data: only these few take none; any other is refused rather than read through a null pointer) */
    if (!data && cmd != RETRO_ENVIRONMENT_GET_INPUT_BITMASKS && cmd != RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE &&
        cmd != RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE)
        return false;
    switch (cmd) {
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)data = d_bios; return true;
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data = d_saves; return true;
    case RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY: *(const char **)data = g_home; return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
        enum retro_pixel_format f = *(const enum retro_pixel_format *)data;
        if (f > RETRO_PIXEL_FORMAT_RGB565) return false;
        g_fmt = f;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback *)data)->log = core_log; return true;
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: return false;   /* (so the core declares them with SET_VARIABLES) */
    case RETRO_ENVIRONMENT_SET_VARIABLES:
        for (const struct retro_variable *v = data; v && v->key; v++) opt_add(v->key, v->value);
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *v = data;
        v->value = NULL;

        /* NUPlay Aurora: PSP software backend */
        if (v->key) {
            if (!strcmp(v->key, "ppsspp_backend")) {
                v->value = "none";
                return true;
            }

            if (!strcmp(v->key, "ppsspp_software_rendering")) {
                v->value = "enabled";
                return true;
            }
        }

        return v->key && opt_value(v->key, &v->value);
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)data = false; return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY: return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool *)data = true; return true;
    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS: return true;
    case RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION: *(unsigned *)data = 1; return true;
    case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE:   /* (NULL: the game has no discs to change, as a cartridge) */
        memset(&g_disk, 0, sizeof(g_disk));
        if (data) g_disk = *(const struct retro_disk_control_ext_callback *)data;
        g_disk_ok = data != NULL;
        return true;
    case RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE:
        memset(&g_disk, 0, sizeof(g_disk));
        if (data) memcpy(&g_disk, data, sizeof(struct retro_disk_control_callback));
        g_disk_ok = data != NULL;
        return true;
    case RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION: *(unsigned *)data = 0; return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE: { const struct retro_message *m = data; if (m && m->msg) osd("%s", m->msg); return true; }
    case RETRO_ENVIRONMENT_SET_MESSAGE_EXT: { const struct retro_message_ext *m = data; if (m && m->msg && m->target != RETRO_MESSAGE_TARGET_LOG) osd("%s", m->msg); else if (m && m->msg) logf_("core: %s\n", m->msg); return true; }
    case RETRO_ENVIRONMENT_SET_GEOMETRY: g_av.geometry = *(const struct retro_game_geometry *)data; return true;
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
        g_av = *(const struct retro_system_av_info *)data;
        if (g_av.timing.fps > 1) g_fps = g_av.timing.fps;
        if (g_av.timing.sample_rate > 1000) g_in_rate = g_av.timing.sample_rate;
        logf_("av info: %.3f fps, %.0f Hz\n", g_fps, g_in_rate);
        return true;
    case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
    case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
    case RETRO_ENVIRONMENT_SET_SAVE_STATE_DISABLE_UNDO:
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
        return true;
    default:
        return false;
    }
}

/* ---------------------------------------------------------------- memory card and save states */
static char f_card[600];
static uint32_t g_card_sum;
static double g_card_changed;

static uint32_t sum32(const uint8_t *p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}
static void card_load(void)
{
    uint8_t *mem = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    size_t n = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM), got = 0;
    snprintf(f_card, sizeof(f_card), "%s/%s.srm", d_saves, g_base);
    if (!mem || !n) { logf_("saved data: none from the core\n"); return; }
    void *p = read_file(f_card, &got);
    if (p && got == n) { memcpy(mem, p, n); logf_("saved data: %s\n", f_card); }
    else if (p) logf_("saved data: %s has %zu bytes, not %zu: not used (kept as it is)\n", f_card, got, n);
    else logf_("saved data: new (%s)\n", f_card);
    free(p);
    g_card_sum = sum32(mem, n);
}
/* written when it has stayed the same a moment after a change (not while the game is still writing it), and at the end */
static void card_flush(int now)
{
    uint8_t *mem = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    size_t n = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    if (!mem || !n || !f_card[0]) return;
    uint32_t s = sum32(mem, n);
    if (s == g_card_sum) { g_card_changed = 0; return; }
    if (!g_card_changed) g_card_changed = now_s();
    static uint32_t seen;
    if (s != seen) { seen = s; g_card_changed = now_s(); }
    if (!now && now_s() - g_card_changed < 1.0) return;
    if (write_file(f_card, mem, n)) { g_card_sum = s; g_card_changed = 0; logf_("saved data written\n"); }
    else osd("The saved data could not be written (%s)", f_card);
}
/* a cartridge's clock (Game Boy games with one): read at the start, written with the saved data */
static void rtc_file(char *out, size_t n) { snprintf(out, n, "%s/%s.rtc", d_saves, g_base); }
static void rtc_load(void)
{
    uint8_t *mem = retro_get_memory_data(RETRO_MEMORY_RTC);
    size_t n = retro_get_memory_size(RETRO_MEMORY_RTC), got = 0;
    char p[800];
    if (!mem || !n) return;
    rtc_file(p, sizeof(p));
    void *b = read_file(p, &got);
    if (b && got == n) { memcpy(mem, b, n); logf_("clock: %s\n", p); }
    free(b);
}
static void rtc_save(void)
{
    uint8_t *mem = retro_get_memory_data(RETRO_MEMORY_RTC);
    size_t n = retro_get_memory_size(RETRO_MEMORY_RTC);
    char p[800];
    if (!mem || !n) return;
    rtc_file(p, sizeof(p));
    if (!write_file(p, mem, n)) logf_("clock: %s could not be written\n", p);
}
static int g_slot;
static void state_path(char *out, size_t n, int slot) { snprintf(out, n, "%s/%s.st%d", d_states, g_base, slot); }
static int state_save(int slot)
{
    size_t n = retro_serialize_size();
    void *buf = n ? malloc(n) : NULL;
    char path[600];
    state_path(path, sizeof(path), slot);
    int ok = buf && retro_serialize(buf, n) && write_file(path, buf, n);
    free(buf);
    osd(ok ? "State %d saved" : "State %d could not be saved", slot);
    return ok;
}
static int state_load(int slot)
{
    char path[600];
    size_t n = 0;
    state_path(path, sizeof(path), slot);
    void *buf = read_file(path, &n);
    int ok = buf && retro_unserialize(buf, n);
    free(buf);
    osd(ok ? "State %d loaded" : "State %d: none saved, or it could not be loaded", slot);
    return ok;
}

/* ---------------------------------------------------------------- the screen */
#ifndef HOST_TEST
static Framebuffer g_fb;
static int g_fb_ok;
static void screen_open(void)
{
    NWindow *win = nwindowGetDefault();
    nwindowSetDimensions(win, SW, SH);
    Result rc = framebufferCreate(&g_fb, win, SW, SH, PIXEL_FORMAT_RGBA_8888, 2);
    if (R_SUCCEEDED(rc)) rc = framebufferMakeLinear(&g_fb);
    g_fb_ok = R_SUCCEEDED(rc);
    logf_("screen: %dx%d framebuffer %08x\n", SW, SH, rc);
}
static void screen_close(void) { if (g_fb_ok) framebufferClose(&g_fb); g_fb_ok = 0; }
static uint32_t *screen_begin(unsigned *pitch)
{
    if (!g_fb_ok) return NULL;
    u32 stride = 0;
    uint32_t *p = framebufferBegin(&g_fb, &stride);
    *pitch = stride / 4;
    return p;
}
static void screen_end(void) { framebufferEnd(&g_fb); }
#else
static uint32_t g_shot[SW * SH];
static void screen_open(void) {}
static void screen_close(void) {}
static uint32_t *screen_begin(unsigned *pitch) { *pitch = SW; return g_shot; }
static void screen_end(void) {}
#endif

static void draw_osd(uint32_t *dst, unsigned pitch)
{
    if (g_osd[0] && now_s() < g_osd_until) {
        int w = text_w(g_osd);
        shade(dst, pitch, 20, SH - 64, w + 28, 44, 70);
        text(dst, pitch, 34, SH - 60, g_osd, rgba(244, 249, 255));
    }
}

/* a page with a message, for when there is no game to run */
static void message_screen(const char *line1, const char *line2, double seconds)
{
    double end = now_s() + seconds;
    while (now_s() < end) {
#ifndef HOST_TEST
        if (!app_running()) break;
        input_read();
        if (g_held[0] & (B_A | B_B | B_PLUS)) break;
#endif
        unsigned pitch;
        uint32_t *d = screen_begin(&pitch);
        if (!d) break;
        for (unsigned y = 0; y < SH; y++) for (unsigned x = 0; x < SW; x++) d[(size_t)y * pitch + x] = rgba(13, 23, 44);
        text(d, pitch, 80, 260, "NUPlay " NUPLAY_SYS, rgba(127, 214, 255));
        text(d, pitch, 80, 320, line1, rgba(244, 249, 255));
        if (line2) text(d, pitch, 80, 370, line2, rgba(160, 180, 210));
        screen_end();
#ifdef HOST_TEST
        break;
#else
        svcSleepThread(30000000);
#endif
    }
}

/* ---------------------------------------------------------------- the menu (L3 + R3, or a touch) */
enum { M_CONTINUE, M_SAVE, M_LOAD, M_DISC, M_SCREEN, M_SMOOTH, M_PAD, M_RESET, M_EXIT, M_COUNT };
static int g_quit;

static void cycle(const char *key, const char *const *values, int n, int d)
{
    const char *v = front_get(key);
    int i = 0;
    while (i < n && strcmp(values[i], v)) i++;
    i = ((i < n ? i : 0) + d + n) % n;
    cfg_set(key, values[i]);
    cfg_save();
}

/* the menu's lines for this system and game: a disc line only for a game of several discs, a controller line only on PSX */
static int g_items[M_COUNT], g_nitems;
static void menu_items(void)
{
    g_nitems = 0;
    for (int i = 0; i < M_COUNT; i++) {
        if (i == M_DISC && !(g_disk_ok && g_disk.get_num_images && g_disk.get_num_images() > 1)) continue;
#ifndef NUPLAY_PSX
        if (i == M_PAD) continue;
#endif
        g_items[g_nitems++] = i;
    }
}
static void menu_draw(uint32_t *d, unsigned pitch, int sel)
{
    static const char *names[M_COUNT] = {"Continue", "Save state", "Load state", "Disc", "Picture", "Smooth pixels",
                                         "Controller 1", "Reset the game", "Return to NUPlay"};
    blit(d, pitch);
    shade(d, pitch, 0, 0, SW, SH, 90);
    shade(d, pitch, 300, 60, 680, 600, 120);
    text(d, pitch, 330, 80, g_base, rgba(127, 214, 255));
    for (int row = 0; row < g_nitems; row++) {
        char v[200] = "";
        int i = g_items[row], y = 150 + row * 52;
        if (i == M_SAVE || i == M_LOAD) {
            char p[600];
            struct stat st;
            state_path(p, sizeof(p), g_slot);
            snprintf(v, sizeof(v), "<  slot %d  >%s", g_slot, i == M_LOAD && stat(p, &st) ? "  (empty)" : "");
        } else if (i == M_DISC) {
            unsigned n = g_disk_ok && g_disk.get_num_images ? g_disk.get_num_images() : 0;
            unsigned cur = n && g_disk.get_image_index ? g_disk.get_image_index() : 0;
            if (n > 1) snprintf(v, sizeof(v), "<  %u of %u  >", cur + 1, n);
            else snprintf(v, sizeof(v), "only one");
        } else if (i == M_SCREEN) snprintf(v, sizeof(v), "<  %s  >", front_get("nuplay_screen"));
        else if (i == M_SMOOTH) snprintf(v, sizeof(v), "<  %s  >", front_get("nuplay_smooth"));
        else if (i == M_PAD) snprintf(v, sizeof(v), "<  %s  >", front_get("nuplay_pad1"));
        if (row == sel) tint(d, pitch, 316, y - 6, 648, 46, rgba(60, 120, 190), 150);
        text(d, pitch, 340, y, names[i], row == sel ? rgba(255, 255, 255) : rgba(190, 205, 225));
        if (v[0]) text(d, pitch, 960 - text_w(v), y, v, row == sel ? rgba(127, 214, 255) : rgba(150, 165, 190));
    }
    text(d, pitch, 330, 630, "A choose   B back   LEFT/RIGHT change", rgba(150, 165, 190));
    draw_osd(d, pitch);
}

/* one press in the menu (sel: its line); returns 1 when the menu closes */
static int menu_key(int *sel, uint64_t k)
{
    int d = (k & (B_RIGHT | B_SRIGHT)) ? 1 : (k & (B_LEFT | B_SLEFT)) ? -1 : 0;
    if (!g_nitems) menu_items();
    if (k & (B_DOWN | B_SDOWN)) *sel = (*sel + 1) % g_nitems;
    if (k & (B_UP | B_SUP)) *sel = (*sel + g_nitems - 1) % g_nitems;
    if (k & B_B) return 1;
    static const char *shapes[] = {"aspect", "full", "integer"}, *onoff[] = {"off", "on"}, *pads[] = {"standard", "dualshock"};
    switch (g_items[*sel]) {
    case M_SAVE: case M_LOAD:
        if (d) g_slot = (g_slot + d + 10) % 10;
        if (k & B_A) { if (*sel == M_SAVE) state_save(g_slot); else state_load(g_slot); return 1; }
        break;
    case M_DISC:
        if (g_disk_ok && g_disk.get_num_images && g_disk.get_num_images() > 1 && (d || (k & B_A))) {
            unsigned n = g_disk.get_num_images(), cur = g_disk.get_image_index();
            unsigned next = (cur + (d ? d : 1) + n) % n;
            bool ok = g_disk.set_eject_state(true) && g_disk.set_image_index(next) && g_disk.set_eject_state(false);
            osd(ok ? "Disc %u in" : "Disc %u could not be put in", next + 1);
        }
        break;
    case M_SCREEN: if (d || (k & B_A)) cycle("nuplay_screen", shapes, 3, d ? d : 1); break;
    case M_SMOOTH: if (d || (k & B_A)) cycle("nuplay_smooth", onoff, 2, 1); break;
    case M_PAD: if (d || (k & B_A)) { cycle("nuplay_pad1", pads, 2, 1); pads_apply(); } break;
    case M_RESET: if (k & B_A) { retro_reset(); osd("Reset"); return 1; } break;
    case M_EXIT: if (k & B_A) { g_quit = 1; return 1; } break;
    case M_CONTINUE: if (k & B_A) return 1; break;
    }
    return 0;
}

#ifndef HOST_TEST
static void menu_run(void)
{
    int sel = 0;
    uint64_t prev = g_held[0] | MENU_COMBO;
    menu_items();
    card_flush(1);
    rtc_save();
    logf_("menu opened\n");
    while (app_running()) {
        input_read();
        uint64_t k = g_held[0] & ~prev;
        prev = g_held[0];
        int closing = k ? menu_key(&sel, k) : 0;
        unsigned pitch;
        uint32_t *d = screen_begin(&pitch);
        if (d) { menu_draw(d, pitch, sel); screen_end(); }
        if (closing) break;
        svcSleepThread(10000000);
    }
    /* the buttons still held aren't given to the game until they are let go */
    while (app_running()) { input_read(); if (!(g_held[0] & (B_A | B_B | MENU_COMBO))) break; svcSleepThread(10000000); }
    g_menu_wanted = 0;
}
#endif

/* ---------------------------------------------------------------- JIT: whether this console lets the program make code */
static void jit_probe(void)
{
#if !defined(HOST_TEST) && defined(NUPLAY_PSX)
    Jit j;
    Result rc = jitCreate(&j, 0x1000);
    if (R_SUCCEEDED(rc)) {
        nuplay_psx_no_jit = 0;
        logf_("jit: available (type %d, %s)\n", j.type, j.rw_addr != j.src_addr ? "kaiHEN's alias" : "mapped on each change");
        /* (code mapped anew on each change would copy the whole cache for every block: slower than the interpreter) */
        if (j.type == JitType_SetProcessMemoryPermission && j.rw_addr == j.src_addr) { nuplay_psx_no_jit = 1; logf_("jit: no kaiHEN alias on this console (an older kaiHEN?): the interpreter\n"); }
#ifndef NUPLAY_KAIHEN_JIT
        if (j.type == JitType_SetProcessMemoryPermission) { nuplay_psx_no_jit = 1; logf_("jit: this build has no libkaihen (its Docker image is older): the interpreter\n"); }
#endif
        jitClose(&j);
    } else logf_("jit: not available here (%08x): the interpreter is used\n", rc);
#endif
}

/* ---------------------------------------------------------------- arguments: "<game>" "menu=<NUPlay.nro>" */
static void parse_args(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        if (!strncmp(argv[i], "menu=", 5)) snprintf(g_menu, sizeof(g_menu), "%s", argv[i] + 5);
        else if (!strncmp(argv[i], "home=", 5)) snprintf(g_home, sizeof(g_home), "%s", argv[i] + 5);
        else if (!g_game[0] && strchr(argv[i], '.')) snprintf(g_game, sizeof(g_game), "%s", argv[i]);
    }
}

static void back_to_menu(void)
{
#ifndef HOST_TEST
    if (g_menu[0] && envHasNextLoad()) {
        char arg[1100];
        snprintf(arg, sizeof(arg), "\"%s\"", g_menu);
        Result rc = envSetNextLoad(g_menu, arg);
        logf_("back to %s: %08x\n", g_menu, rc);
    }
#endif
}

#ifdef HOST_TEST
static int host_frames = 120;
static const char *host_shot;
#endif


static void integrated_cleanup(void)
{
    free(g_frame);
    free(g_lut565);
    free(g_lut1555);
    free(g_glyphs);

    g_frame = NULL;
    g_lut565 = NULL;
    g_lut1555 = NULL;
    g_glyphs = NULL;

#ifndef HOST_TEST
    closing_end();
    for (int i = 0; i < AU_SLOTS; i++) {
        free(g_au_data[i]);
        g_au_data[i] = NULL;
        g_au_busy[i] = 0;
    }
#endif

    if (g_log) {
        fclose(g_log);
        g_log = NULL;
    }
}

int nuplay_psp_run(int argc, char **argv)
{
    g_quit = 0;
    g_game[0] = 0;
    g_base[0] = 0;

    snprintf(g_home, sizeof(g_home), "%s", DEFAULT_HOME);
    snprintf(g_menu, sizeof(g_menu), "%s", DEFAULT_MENU);

    g_nopts = 0;
    g_ncfg = 0;
    g_cfg_found = 0;
    g_fw = 0;
    g_fh = 0;
    g_frames_drawn = 0;
    g_fmt = RETRO_PIXEL_FORMAT_0RGB1555;
    g_fps = 59.94;

    g_ring_r = 0;
    g_ring_w = 0;
    g_phase = 0;
    g_adjust = 1.0;
    g_in_rate = 44100;
    g_audio_in = 0;
    g_audio_out = 0;

    g_menu_wanted = 0;
    memset(g_device, 0, sizeof(g_device));
#ifndef HOST_TEST
    g_touch_was = 0;
#endif
    g_disk_ok = 0;
    g_card_sum = 0;
    g_card_changed = 0;
    g_slot = 0;
    g_osd[0] = 0;
    g_osd_until = 0;

    memset(&g_av, 0, sizeof(g_av));
    memset(&g_disk, 0, sizeof(g_disk));
    memset(g_last, 0, sizeof(g_last));
    memset(g_held, 0, sizeof(g_held));
    memset(g_stick, 0, sizeof(g_stick));

    parse_args(argc, argv);
    make_dirs();
    {
        char a[740], b[740];
        snprintf(a, sizeof(a), "%s/log.txt", g_home);
        snprintf(b, sizeof(b), "%s/log.prev.txt", g_home);
        remove(b);
        rename(a, b);
        g_log = fopen(a, "w");
    }
    time_t t = time(NULL);
    logf_("NUPlay " NUPLAY_SYS " 0.41.2 (" NUPLAY_CORE_NAME "'s libretro core %s)\nstarted %s", CORE_COMMIT, ctime(&t));
#ifdef HOST_TEST
    for (int i = 1; i < argc; i++) {
        if (!strncmp(argv[i], "frames=", 7)) host_frames = atoi(argv[i] + 7);
        if (!strncmp(argv[i], "shot=", 5)) host_shot = argv[i] + 5;
    }
#else
    closing_watch();
    padConfigureInput(2, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&g_pad[0]);
    padInitialize(&g_pad[1], HidNpadIdType_No2);
    hidInitializeTouchScreen();
#endif
    video_init();
    font_init();
    screen_open();
    logf_("game: %s\nhome: %s\nmenu: %s\n", g_game[0] ? g_game : "(none)", g_home, g_menu);
    if (!g_game[0]) {
        message_screen(NUPLAY_SYS_NAME " games are started from NUPlay: Emulators.", "Going back to NUPlay...", 4);
        screen_close();
        /* Return directly to Aurora. */
        integrated_cleanup();
        return 0;
    }
    game_base(g_game, g_base, sizeof(g_base));
    cfg_load();
    jit_probe();

    retro_set_environment(environ_cb);
    retro_set_video_refresh(video_cb);
    retro_set_audio_sample(audio_cb);
    retro_set_audio_sample_batch(audio_batch_cb);
    retro_set_input_poll(input_poll_cb);
    retro_set_input_state(input_state_cb);
    retro_init();
    if (!g_cfg_found) cfg_save();   /* (the first time: every key, with its values, to edit) */

    /* a core that reads the game itself is given its path; another, the game's bytes */
    struct retro_system_info sys = {0};
    retro_get_system_info(&sys);
    struct retro_game_info info = {g_game, NULL, 0, NULL};
    void *rom = NULL;
    logf_("core: %s %s (needs the path: %d)\n", sys.library_name ? sys.library_name : "?", sys.library_version ? sys.library_version : "", sys.need_fullpath);
    if (!sys.need_fullpath) {
        size_t n = 0;
        rom = read_file(g_game, &n);
        if (rom) { info.data = rom; info.size = n; }
        else logf_("the game could not be read\n");
    }
    if ((!sys.need_fullpath && !rom) || !retro_load_game(&info)) {
        char where[800];
        logf_("the core could not load the game\n");
        snprintf(where, sizeof(where), "See %s/log.txt", g_home);
        message_screen("This game could not be loaded.", where, 8);
        retro_deinit();
        free(rom);
        screen_close();
        /* Return directly to Aurora. */
        integrated_cleanup();
        return 1;
    }
    retro_get_system_av_info(&g_av);
    if (g_av.timing.fps > 1) g_fps = g_av.timing.fps;
    if (g_av.timing.sample_rate > 1000) g_in_rate = g_av.timing.sample_rate;
    logf_("loaded: %.3f fps, %.0f Hz, %ux%u, aspect %.3f\n", g_fps, g_in_rate, g_av.geometry.base_width, g_av.geometry.base_height, g_av.geometry.aspect_ratio);
    pads_apply();
    card_load();
    rtc_load();
    audio_open();

    uint64_t ran = 0;
#ifndef HOST_TEST
    double start = now_s(), last_card = start;
    while (!g_quit && app_running()) {
        double tnow = now_s();
        double due = (tnow - start) * g_fps - (double)ran;
        if (due > 4 || due < -4) { start = tnow - ran / g_fps; due = 1; }   /* (after a pause, the HOME menu or a slow moment) */
        if (due < 1) { svcSleepThread((int64_t)((1 - due) / g_fps * 1e9)); continue; }
        int n = due >= 2 ? 2 : 1;
        for (int i = 0; i < n; i++) { retro_run(); ran++; }
        audio_push();
        unsigned pitch;
        uint32_t *d = screen_begin(&pitch);
        if (d) { blit(d, pitch); draw_osd(d, pitch); screen_end(); }
        if (g_menu_wanted) { g_menu_wanted = 2; menu_run(); start = now_s() - ran / g_fps; }
        if (tnow - last_card > 0.5) { card_flush(0); last_card = tnow; }
    }
#else
    for (int f = 0; f < host_frames && !g_quit; f++) {
        retro_run();
        ran++;
        audio_push();
        if (f % 30 == 0) card_flush(0);
    }
    unsigned pitch;
    uint32_t *d = screen_begin(&pitch);
    blit(d, pitch);
    if (host_shot) {
        FILE *f = fopen(host_shot, "wb");
        if (f) {
            fprintf(f, "P6\n%d %d\n255\n", SW, SH);
            for (int i = 0; i < SW * SH; i++) { unsigned char c[3] = {g_shot[i] & 255, g_shot[i] >> 8 & 255, g_shot[i] >> 16 & 255}; fwrite(c, 1, 3, f); }
            fclose(f);
        }
    }
    printf("frames=%llu drawn=%llu size=%ux%u audio_in=%llu audio_out=%llu fps=%.2f rate=%.0f\n", (unsigned long long)ran,
           (unsigned long long)g_frames_drawn, g_fw, g_fh, (unsigned long long)g_audio_in, (unsigned long long)g_audio_out, g_fps, g_in_rate);
    {
        int saved = state_save(0), loaded = state_load(0);
        printf("state0=%d load0=%d\n", saved, loaded);
    }
    {   /* the menu: the picture's shape changed from it (and kept in psx.cfg), drawn over the game */
        int sel = 0;
        menu_items();
        while (g_items[sel] != M_SCREEN) sel++;
        menu_key(&sel, B_RIGHT);
        printf("menu: screen=%s\n", front_get("nuplay_screen"));
        menu_key(&sel, B_DOWN);
        menu_key(&sel, B_A);
        printf("menu: smooth=%s sel=%d\n", front_get("nuplay_smooth"), sel);
        if (host_shot) {
            char p2[300];
            snprintf(p2, sizeof(p2), "%s.menu.ppm", host_shot);
            menu_draw(g_shot, SW, sel);
            FILE *f = fopen(p2, "wb");
            if (f) {
                fprintf(f, "P6\n%d %d\n255\n", SW, SH);
                for (int i = 0; i < SW * SH; i++) { unsigned char c[3] = {g_shot[i] & 255, g_shot[i] >> 8 & 255, g_shot[i] >> 16 & 255}; fwrite(c, 1, 3, f); }
                fclose(f);
            }
        }
    }
    {
        uint8_t *mem = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
        if (mem) mem[0x2000] ^= 0x5a;   /* a change to the card, to see it written at the end */
    }
#endif
    logf_("leaving after %llu frames\n", (unsigned long long)ran);

#ifndef HOST_TEST
    logf_("PSP audio: empty=%u failed=%u in=%llu out=%llu\n",
          psp_audio_empty,
          psp_audio_failed,
          (unsigned long long)g_audio_in,
          (unsigned long long)g_audio_out);
#endif

    audio_close();
    card_flush(1);
    rtc_save();
    retro_unload_game();
    free(rom);
    retro_deinit();
    screen_close();
    /* Return directly to Aurora. */
    integrated_cleanup();
    return 0;
}
