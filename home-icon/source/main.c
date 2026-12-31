// SPDX-License-Identifier: GPL-2.0-only
// NUPlay's icon on the HOME menu: the program NUPlay starts to put it there or take it off.
//
// NUPlay starts it with what to do ("do=add" or "do=remove") and where NUPlay is ("menu=sdmc:/switch/NUPlay/NUPlay.nro"), and is
// started again when it ends. What happened is left in RESULT for NUPlay to say it: nothing is asked here, NUPlay already did.
//
// The package is made by ImDella's SW2 NRO Forwarder (../forwarder) and installed by SeedSwap's home_install (../seedswap). How
// the two are joined comes from viejunerd's nxflow_home (nx2-home, shortcut.c).
#include "dlc_game.h"
#include "home.h"
#include "hosts.h"
#include "klfs.h"
#include "model.h"
#include "platform.h"
#include "sigcmd.h"
#include "util.h"
#include "nsp_core.h"
#include "show.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DIR "/switch/NUPlay/home"
#define RESULT DIR "/result.txt"
#define ICON_INI DIR "/icon.ini"
#define WAITING DIR "/waiting.txt"  // (the plugin was put on the card: the console has to be restarted)
#define FRAMES DIR "/frames.bin"
#define WORK DIR "/new.nsp"
#define WORK_NPDM DIR "/new.npdm"
#define KEYS "/switch/prod.keys"

extern const uint8_t icon_loader[], icon_loader_end[];

static Frames fr;
static uint32_t *fr_px;
static PlatThread *fr_thread;
static atomic_int fr_step, fr_goal, fr_stop;  // (the window shown, how far the bar has to go in thousandths, and the end)

static void frames_load(void) {
    char p[300];
    plat_sd_path(FRAMES, p, sizeof(p));
    FILE *f = fopen(p, "rb");
    if (!f) return;
    setvbuf(f, NULL, _IONBF, 0);
    bool ok = fread(&fr, 1, sizeof(fr), f) == sizeof(fr) && frames_ok(&fr);
    size_t n = ok ? FRAMES_PX(fr) : 0;
    fr_px = ok ? malloc(n * 4) : NULL;
    if (fr_px && fread(fr_px, 4, n, f) != n) {
        free(fr_px);
        fr_px = NULL;
    }
    fclose(f);
}

static void frame(float full) {
    Canvas *c = plat_frame_begin();
    if (c && c->px) {
        if (fr_px) show_draw(c->px, c->stride, &fr, fr_px, atomic_load(&fr_step), full, plat_ms());
        else for (int y = 0; y < c->h; y++) memset(c->px + (size_t)y * c->stride, 0, (size_t)c->w * 4);
    }
    plat_frame_end();
}

// Only this thread draws once it is started: whatever the rest is waiting for, the bar moves.
static void drawing(void *arg) {
    (void)arg;
    float full = 0;
    while (!atomic_load(&fr_stop)) {
        float goal = (float)atomic_load(&fr_goal) / 1000;
        full += goal > full ? (goal - full) * 0.12f : 0;
        frame(full);
        plat_sleep_ms(16);
    }
    for (int twice = 0; twice < 2; twice++) frame(1);  // (what stays on the screen until NUPlay draws)
}

// Where the bar is when each step starts.
static const int STEP_AT[] = {30, 150, 300, 930, 1000};

static void step(int s) {
    static uint64_t at;
    if (s == atomic_load(&fr_step) && at) return;
    if (at) for (uint64_t gone = plat_ms() - at; gone < 350; gone = 350) plat_sleep_ms((int)(350 - gone));  // (long enough to be read)
    atomic_store(&fr_step, s);
    atomic_store(&fr_goal, STEP_AT[s]);
    plat_loop();
    if (!fr_thread) frame((float)STEP_AT[s] / 1000);
    at = plat_ms();
}

static void result(const char *status, const char *detail) {
    char text[900], line[600];
    snprintf(line, sizeof(line), "%s", detail ? detail : "");
    for (char *p = line; *p; p++) if (*p == '\n' || *p == '\r') *p = ' ';
    snprintf(text, sizeof(text), "status=%s\ndetail=%s\n", status, line);
    if (!write_text(VFS_SD, RESULT, text)) app_log("ERROR %s can't be written: %s", RESULT, vfs_last_error());
    app_log("NUPlay's icon: %s%s%s", status, line[0] ? ": " : "", line);
}

// When the console was started, in seconds: other than the one written in WAITING once it has been restarted.
static long long started_at(void) { return (long long)time(NULL) - (long long)(plat_ms() / 1000); }

static bool restarted_since(void) {
    char v[24] = "";
    char *t = read_text(VFS_SD, WAITING, 4096);
    bool ok = t && ini_get(t, "boot", v, sizeof(v));
    free(t);
    long long gone = started_at() - strtoll(v, NULL, 10);
    return ok && (gone > 45 || gone < -45);
}

static uint64_t icon_recorded(void) {
    char v[24] = "";
    char *t = read_text(VFS_SD, ICON_INI, 4096);
    uint64_t app = t && ini_get(t, "home", v, sizeof(v)) ? strtoull(v, NULL, 16) : 0;
    free(t);
    return (app >> 56) == 0x04 && !(app & 0xfff) ? app : 0;
}

// The title the icon gets: always the same one, so that putting it again replaces it. `salt` goes on to another when that one is
// somebody else's.
static uint64_t icon_app(unsigned salt, uint64_t lo, uint64_t hi) {
    char text[64];
    uint64_t h = 0xcbf29ce484222325ull;
    int n = snprintf(text, sizeof(text), "NUPlay Aurora icon %u", salt);
    for (int i = 0; i < n; i++) h = (h ^ (uint8_t)text[i]) * 0x100000001b3ull;
    h ^= h >> 29;
    uint64_t app = NSP_SW2_PREF_MIN | (h & 0xffffffff000ull);
    if (app >= lo && app <= hi) return app;
    if (lo < NSP_SW2_PID_MIN) lo = NSP_SW2_PID_MIN;
    if (hi > NSP_SW2_PID_MAX) hi = NSP_SW2_PID_MAX;
    lo = (lo + 0xfff) & ~0xfffull;
    hi &= ~0xfffull;
    return lo <= hi ? lo + (h % (((hi - lo) >> 12) + 1) << 12) : 0;
}

static bool whole(const char *path, const void *d, size_t n) {
    vfs_delete(VFS_SD, path);
    VfsFile *f = vfs_create(VFS_SD, path, (int64_t)n) == 0 ? vfs_open(VFS_SD, path, true) : NULL;
    bool ok = f && vfs_write(f, 0, d, n) == 0 && vfs_flush(f) == 0;
    if (f) vfs_close(f);
    return ok;
}

typedef struct { uint64_t id; char name[64]; uint8_t *npdm; size_t n; NspNpdmInfo in; } Donor;

// The permissions of a Switch 2 game, read from the console and kept where home_install looks for them. Nothing of the game changes.
static bool donor_read(uint64_t id, const char *name, Donor *d, char *why, size_t whyn) {
    uint8_t *npdm = NULL, info[0x1a4];
    size_t n = 0;
    char p[200], text[200];
    int rc = plat_read_program_policy(id, &npdm, &n, info);
    if (rc) {
        snprintf(why, whyn, "0x%x", (unsigned)rc);
        return false;
    }
    if (!npdm_host_ok(npdm, n, id, info, sizeof(info), why, whyn)) goto no;
    if (npdm_acid_key_bits(npdm, n) != 3072) {
        snprintf(why, whyn, "not a Switch 2 signature");
        goto no;
    }
    if (!nsp_inspect_npdm(npdm, n, &d->in, why, whyn)) goto no;
    snprintf(p, sizeof(p), "%s/%016llx", HOSTS_DIR, (unsigned long long)id);
    mkdirs(VFS_SD, p);
    snprintf(p, sizeof(p), "%s/%016llx/codeinfo.bin", HOSTS_DIR, (unsigned long long)id);
    bool ok = whole(p, info, sizeof(info));
    snprintf(p, sizeof(p), "%s/%016llx/main.npdm", HOSTS_DIR, (unsigned long long)id);
    ok = ok && whole(p, npdm, n);
    snprintf(p, sizeof(p), "%s/%016llx/host.ini", HOSTS_DIR, (unsigned long long)id);
    snprintf(text, sizeof(text), "name=%s\nnpdm_from=the console\n", name);
    ok = ok && write_text(VFS_SD, p, text);
    if (!ok) {
        snprintf(why, whyn, "the SD card can't be written (%s)", vfs_last_error());
        goto no;
    }
    d->id = id;
    snprintf(d->name, sizeof(d->name), "%s", name);
    d->npdm = npdm;
    d->n = n;
    return true;
no:
    free(npdm);
    return false;
}

// The game NUPlay runs over goes first (if it runs the player's games, so will the icon), then any other Switch 2 game.
static bool donor_find(Donor *d, char *why, size_t whyn) {
    AppEntry *apps = NULL;
    uint64_t own = plat_own_program();
    int n = apps_list(&apps), seen = 0;
    char one[240] = "";
    bool ok = false;
    vfs_rmtree(VFS_SD, HOSTS_DIR);
    why[0] = 0;
    for (int pass = 0; pass < 2 && !ok; pass++)
        for (int i = 0; i < n && !ok; i++) {
            uint64_t id = apps[i].id;
            if ((id >> 56) != 0x04 || (id & 0xfff) || (id == (own & ~0xfffull)) != (pass == 0) || home_is_ours(id)) continue;
            seen++;
            ok = donor_read(id, apps[i].name, d, one, sizeof(one));
            if (ok) continue;
            app_log("donor %016llx (%s) not used: %s", (unsigned long long)id, apps[i].name, one);
            snprintf(why, whyn, "%s: %s", apps[i].name[0] ? apps[i].name : "?", one);
        }
    free(apps);
    if (n < 0) snprintf(why, whyn, "the installed games can't be listed");
    if (ok) app_log("NUPlay's icon with the permissions of %s (%016llx)", d->name, (unsigned long long)d->id);
    else app_log("no Switch 2 game to use (%d seen)", seen);
    return ok;
}

// Room for the games NUPlay opens, which have what the title they are started over asks for in its main.npdm: the memory for graphics
// (0x10, a limit) and the system's for a program's own mappings (0x14, taken from the title's, so no more than is needed). Many donors
// ask for little (48 and 0 MB: Ocarina of Time, made for 96 and 24, ended as it started;
// Mario Kart World is made for 192 and 64). Nintendo's signature isn't over these numbers.
#define ROOM_GRAPHICS (320u << 20)
#define ROOM_SYSTEM (64u << 20)
static uint32_t word(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void put_word(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> 8 * i); }
static void more_room(Donor *d) {
    uint8_t *m = d->npdm;
    uint32_t graphics = word(m + 0x10), sys = word(m + 0x14);
    if (graphics < ROOM_GRAPHICS) put_word(m + 0x10, ROOM_GRAPHICS);
    if (sys < ROOM_SYSTEM && (m[0x0c] & 0x0f) == 7) {  // (64-bit code in 39 bits of addresses, as every game with system memory)
        put_word(m + 0x14, ROOM_SYSTEM);
        m[0x0c] |= 0x30;
    }
    app_log("the icon's memory: graphics %u MB (the donor's %u), system %u MB (%u), flags %02x", (unsigned)(word(m + 0x10) >> 20),
            (unsigned)(graphics >> 20), (unsigned)(word(m + 0x14) >> 20), (unsigned)(sys >> 20), m[0x0c]);
}

static bool pick_app(uint64_t before, const Donor *d, uint64_t *app, char *err, size_t errn) {
    if (before && before >= d->in.pid_min && before <= d->in.pid_max && home_is_ours(before)) {
        *app = before;
        return true;
    }
    if (home_open(HOME_NAND)) {
        snprintf(err, errn, "The console's memory can't be opened for installing (%s).", home_last_error());
        return false;
    }
    int there = 0;
    *app = 0;
    for (unsigned salt = 0; salt < 16 && !*app && there >= 0; salt++) {
        uint64_t a = icon_app(salt, d->in.pid_min, d->in.pid_max);
        if (!a || a == (d->id & ~0xfffull)) continue;
        there = home_is_ours(a) ? 0 : home_record_exists(a);
        if (there == 0) *app = a;
    }
    if (there < 0) snprintf(err, errn, "The installed games can't be listed (%s).", home_last_error());
    else if (!*app) snprintf(err, errn, "No free title id was found.");
    home_close();
    return *app != 0;
}

// What SeedSwap's installer asks of the parts left out: the icon has no DLC, and only its own donor (donor_find) signs it.
int dlc_beside_count(const char *dir) { (void)dir; return 0; }
void dlc_beside_clear(const char *dir, uint64_t program_id) { (void)dir; (void)program_id; }
void lib_learn_editions(char *unread, size_t n) { if (n) unread[0] = 0; }

static bool installing(float frac, const char *text) {
    (void)text;
    int now = STEP_AT[2] + (int)((frac < 0 ? 0 : frac > 1 ? 1 : frac) * (float)(STEP_AT[3] - STEP_AT[2]));
    if (now > atomic_load(&fr_goal)) atomic_store(&fr_goal, now);
    return true;
}

// 1 when the title is on the HOME menu, 0 when it isn't, -1 when the console doesn't say.
static int on_home(uint64_t app) {
    if (home_open(HOME_NAND)) return -1;
    int r = home_record_exists(app);
    home_close();
    return r;
}

static void add(const char *menu) {
    char err[500] = "", hex[17], npdm_fs[300], nsp_fs[300], nro_fs[700], argv[NSP_FWD_ARGV_CAP];
    Donor d = {0};
    uint8_t *icon = NULL;
    size_t icon_n = 0;
    uint64_t app = 0, before = icon_recorded();
    bool dir = false, waited = restarted_since();
    step(0);
    if (before && (plat_own_program() & ~0xfffull) == before) { result("open", NULL); return; }
    if (vfs_stat(VFS_SD, KEYS, &dir, NULL) || dir) { result("nokeys", NULL); return; }
    if (!donor_find(&d, err, sizeof(err))) { result("nodonor", err); return; }
    if (!home_patches_ready(err, sizeof(err))) {
        SigSource src = plat_signature_source();
        bool there = plat_signature_plugin_there();
        if (klfs_level() < 3 || plat_hen_protocol() < 14) result(klfs_level() < 1 ? "layeredfs" : "kaihen", err);
        else if (there && (src == SIGSRC_PLUGIN_OUTDATED || (src == SIGSRC_NONE && !waited))) {
            char at[40];
            snprintf(at, sizeof(at), "boot=%lld\n", started_at());
            write_text(VFS_SD, WAITING, at);
            result("restart", NULL);
        } else if (there && src == SIGSRC_NONE) result("plugin", err);  // (it was restarted already, or so it seems)
        else result("fail", err);
        goto done;
    }
    vfs_delete(VFS_SD, WAITING);
    step(1);
    NspNroMeta m;
    char why[240] = "";
    plat_sd_path(!strncmp(menu, "sdmc:", 5) ? menu + 5 : menu, nro_fs, sizeof(nro_fs));
    if (!nsp_parse_nro_file(nro_fs, menu, &m, &icon, &icon_n, why, sizeof(why))) {
        snprintf(err, sizeof(err), "%s can't be read: %s", menu, why);
        result("fail", err);
        goto done;
    }
    if (!pick_app(before, &d, &app, err, sizeof(err))) { result("fail", err); goto done; }
    more_room(&d);
    if (!whole(WORK_NPDM, d.npdm, d.n)) {
        snprintf(err, sizeof(err), "The SD card can't be written (%s).", vfs_last_error());
        result("fail", err);
        goto done;
    }
    snprintf(hex, sizeof(hex), "%016llx", (unsigned long long)app);
    snprintf(argv, sizeof(argv), "\"%s\"", menu);
    plat_sd_path(WORK, nsp_fs, sizeof(nsp_fs));
    plat_sd_path(WORK_NPDM, npdm_fs, sizeof(npdm_fs));
    NspBuildConfig c = {
        .loader_bytes = icon_loader, .loader_size = (size_t)(icon_loader_end - icon_loader), .npdm_path = npdm_fs, .out_path = nsp_fs,
        .name = m.name, .author = m.author, .version = m.version, .title_id_hex = hex, .icon_bytes = icon, .icon_size = icon_n,
        .nro_path = menu, .nro_argv = argv,
        // (all the languages: a game NUPlay opens asks the console for its own, which answers only one of the title's)
        .languages = 0xffff, .return_to_menu = false, .no_user_select = false, .verify = true,
    };
    if (!nsp_build_to_file(&c, NULL, why, sizeof(why))) {
        snprintf(err, sizeof(err), "The icon couldn't be made: %s", why);
        result("fail", err);
        goto done;
    }
    step(2);
    HomeTarget t = {.where = HOME_NAND, .files = HOME_FILES_DUMP};
    HomeInstall res;
    if (!home_install(WORK, NULL, KEYS, &t, NULL, 0, installing, &res, err, sizeof(err))) { result("fail", err); goto done; }
    char text[400];
    snprintf(text, sizeof(text), "home=%s\ndonor=%016llx\ndonor_name=%s\nversion=%s\n", hex, (unsigned long long)d.id, d.name, m.version);
    if (!write_text(VFS_SD, ICON_INI, text)) app_log("ERROR %s can't be written", ICON_INI);
    if (before && before != app && home_is_ours(before) && !home_remove(before, why, sizeof(why)))
        app_log("ERROR the earlier icon %016llx stays: %s", (unsigned long long)before, why);
    step(3);
    if (on_home(app) != 1) {  // (installed, but the console doesn't have it: nothing is left behind)
        snprintf(err, sizeof(err), "The console doesn't list the icon after installing it (%s).", home_last_error());
        if (home_remove(app, why, sizeof(why))) vfs_delete(VFS_SD, ICON_INI);
        result("fail", err);
        goto done;
    }
    result("added", d.name);
    step(4);
    plat_sleep_ms(350);
done:
    free(d.npdm);
    free(icon);
    vfs_delete(VFS_SD, WORK);
    vfs_delete(VFS_SD, WORK_NPDM);
}

static void take_off(void) {
    char err[500] = "";
    uint64_t app = icon_recorded();
    step(0);
    if (app && (plat_own_program() & ~0xfffull) == app) { result("open", NULL); return; }
    // (deleted from the HOME menu itself: home_remove still clears what it left on the card)
    if (app && home_is_ours(app) && !home_remove(app, err, sizeof(err))) { result("fail", err); return; }
    vfs_delete(VFS_SD, ICON_INI);
    result("removed", NULL);
}

int main(int argc, char **argv) {
    const char *menu = "sdmc:/switch/NUPlay/NUPlay.nro";
    bool adding = false, removing = false;
    for (int i = 1; i < argc; i++) {
        if (!argv[i]) continue;
        if (!strcmp(argv[i], "do=add")) adding = true;
        if (!strcmp(argv[i], "do=remove")) removing = true;
        if (!strncmp(argv[i], "menu=", 5) && argv[i][5] && strlen(argv[i]) < 400 && !strchr(argv[i], '"')) menu = argv[i] + 5;
    }
    frames_load();
    bool up = plat_init();
    if (up) fr_thread = plat_thread_start(drawing, NULL);
    if (up && adding != removing) {
        ss_paths_set(DIR, DIR);
        app_log("NUPlay's icon on the HOME menu (SeedSwap %s): %s", SEEDSWAP_VERSION, adding ? "add" : "remove");
        plat_keep_awake(true);
        klfs_set_level(plat_layeredfs());
        if (adding) add(menu);
        else take_off();
        plat_keep_awake(false);
    }
    vfs_delete(VFS_SD, FRAMES);
    if (!plat_run_next(menu)) app_log("ERROR %s couldn't be started again", menu);
    if (fr_px) atomic_store(&fr_step, (int)fr.n - 1);  // (back to NUPlay, which takes a few seconds to open)
    atomic_store(&fr_stop, 1);
    if (fr_thread) plat_thread_join(fr_thread);
    else if (up) frame(1);
    if (up) plat_exit();
    free(fr_px);
    return 0;
}
