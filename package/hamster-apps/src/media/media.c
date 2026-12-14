/* Media - przegladarka obrazow i filmow w trybie tekstowym.
 * .bmp i .mp4: piksele zamieniane na kolorowe kratki (polbloki, 16 kolorow).
 * .hpf i .hvf: natywne formaty Hamster Linux (kratki + litery) - wyswietlane wprost.
 * Za duzy obraz jest zmniejszany do tego, co zmiesci sie na ekranie. */
#include "hm.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { A_NEXT = 1, A_PREV, A_QUIT, A_ERR };

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static const char *base(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
static const char *DNAME[] = { "off", "pattern", "smooth" };

static void status(const char *left, const char *right)
{
    t_fill(0, T_H - 1, T_W, 1, ' ', UI_BAR);
    int l = strlen(right);
    char b[256]; snprintf(b, sizeof b, "%s", left);
    if (T_W - l - 1 >= 0 && T_W - l - 1 < (int)sizeof b) b[T_W - l - 1] = 0;
    t_text(0, T_H - 1, b, UI_BAR);
    if (l < T_W) t_text(T_W - l, T_H - 1, right, UI_KEY);
}

static int common_key(int k)
{
    if (k == 'q' || k == 'Q' || k == K_ESC || k == K_CTRL('c')) return A_QUIT;
    if (k == 'n' || k == K_PGDN) return A_NEXT;
    if (k == 'p' || k == K_PGUP) return A_PREV;
    return 0;
}

static void show_canvas_centered(const Canvas *c, int sx, int sy)
{
    int W = T_W, H = T_H - 1;
    t_fill(0, 0, W, H, ' ', AT(7, 0));
    int x0 = c->w < W ? (W - c->w) / 2 : 0, y0 = c->h < H ? (H - c->h) / 2 : 0;
    t_canvas(c, sx, sy, x0, y0, c->w < W ? c->w : W, c->h < H ? c->h : H);
}

/* ---------------- BMP ---------------- */
static int view_bmp(const char *path)
{
    int fill = 0, dith = DITHER_FS, reload = 1;
    Rgb *img = NULL; Canvas *cv = NULL;
    int sw = 0, sh = 0; double spar = 1;
    char err[128] = "";
    if (bmp_info(path, &sw, &sh, &spar, err)) { ui_msg("Media", err); return A_ERR; }
    for (;;) {
        if (reload) {
            rgb_free(img); img = NULL; cv_free(cv); cv = NULL;
            status(" Loading...", "");
            t_flush();
            img = bmp_load_fit(path, T_W, (T_H - 1) * 2, fill, err);
            if (!img) { ui_msg("Media", err); return A_ERR; }
            reload = 0; dith = dith < 0 ? DITHER_FS : dith;
            cv = cv_new(img->w, (img->h + 1) / 2);
            rgb_to_canvas(img, cv, dith);
        }
        show_canvas_centered(cv, 0, 0);
        char l[300], r[128];
        snprintf(l, sizeof l, " %s  %dx%d -> %dx%d", base(path), sw, sh, img->w, img->h);
        snprintf(r, sizeof r, "d dither:%s  f %s  n/p next  q quit ", DNAME[dith], fill ? "real size" : "fill");
        status(l, r);
        t_flush();
        int k = t_key(-1), a = common_key(k);
        if (a) { rgb_free(img); cv_free(cv); return a; }
        if (k == 'd') { dith = (dith + 1) % 3; rgb_to_canvas(img, cv, dith); }
        else if (k == 'f') { fill = !fill; reload = 1; }
        else if (k == K_RESIZE) reload = 1;
    }
}

/* ---------------- HPF ---------------- */
static int view_hpf(const char *path)
{
    char err[128];
    Canvas *c = hpf_load(path, err);
    if (!c) { ui_msg("Media", err); return A_ERR; }
    int sx = 0, sy = 0;
    for (;;) {
        int W = T_W, H = T_H - 1;
        if (sx > c->w - W) sx = c->w - W; if (sx < 0) sx = 0;
        if (sy > c->h - H) sy = c->h - H; if (sy < 0) sy = 0;
        show_canvas_centered(c, sx, sy);
        char l[300];
        snprintf(l, sizeof l, " %s  %dx%d", base(path), c->w, c->h);
        status(l, (c->w > W || c->h > H) ? "arrows scroll  n/p next  q quit " : "n/p next  q quit ");
        t_flush();
        int k = t_key(-1), a = common_key(k);
        if (a) { cv_free(c); return a; }
        if (k == K_LEFT) sx -= 8; if (k == K_RIGHT) sx += 8;
        if (k == K_UP) sy -= 4; if (k == K_DOWN) sy += 4;
    }
}

/* ---------------- HVF ---------------- */
static int view_hvf(const char *path)
{
    char err[128];
    HvfReader *r = hvf_open(path, err);
    if (!r) { ui_msg("Media", err); return A_ERR; }
    int paused = 0, loop = 1, ms = 100, sx = 0, sy = 0, ended = 0, res;
    res = hvf_next(r, &ms);
    if (res <= 0) { hvf_close(r); ui_msg("Media", res < 0 ? "The .hvf file is damaged" : "The film is empty"); return A_ERR; }
    double due = now() + ms / 1000.0;
    for (;;) {
        int W = T_W, H = T_H - 1;
        if (sx > r->w - W) sx = r->w - W; if (sx < 0) sx = 0;
        if (sy > r->h - H) sy = r->h - H; if (sy < 0) sy = 0;
        show_canvas_centered(r->cv, sx, sy);
        char l[300];
        snprintf(l, sizeof l, " %s  frame %d/%d  %s%s", base(path), r->cur, r->nframes,
                 ended ? "end" : paused ? "paused" : "playing", loop ? "  loop" : "");
        status(l, "space pause  , . step  l loop  q ");
        t_flush();
        int k = 0;
        if (paused || ended) k = t_key(-1);
        else for (;;) { int w = (int)((due - now()) * 1000); if (w <= 0) break; if ((k = t_key(w))) break; }
        int a = common_key(k);
        if (a) { hvf_close(r); return a; }
        int adv = 0;
        switch (k) {
        case 0: adv = 1; break;
        case ' ':
            if (ended) { hvf_rewind(r); hvf_next(r, &ms); ended = paused = 0; }
            else paused = !paused;
            due = now() + ms / 1000.0;
            break;
        case 'l': loop = !loop; break;
        case 'r': case K_HOME: hvf_rewind(r); hvf_next(r, &ms); ended = 0; due = now() + ms / 1000.0; break;
        case '.': paused = 1; if (!ended) adv = 1; break;
        case ',': {
            int target = r->cur - 1; if (target < 1) target = 1;
            hvf_rewind(r);
            while (r->cur < target && hvf_next(r, &ms) > 0) ;
            paused = 1; ended = 0;
        } break;
        case K_LEFT: sx -= 8; break; case K_RIGHT: sx += 8; break;
        case K_UP: sy -= 4; break; case K_DOWN: sy += 4; break;
        }
        if (adv) {
            res = hvf_next(r, &ms);
            if (res < 0) { hvf_close(r); ui_msg("Media", "The .hvf file is damaged"); return A_ERR; }
            if (res == 0) {
                if (loop && !paused) { hvf_rewind(r); hvf_next(r, &ms); }
                else ended = 1;
            }
            due += ms / 1000.0;
            if (due < now() - 1) due = now() + ms / 1000.0;
        }
    }
}

/* ---------------- MP4 ---------------- */
static void fmt_time(char *b, double t)
{
    if (t < 0) t = 0;
    int s = (int)t;
    sprintf(b, "%d:%02d", s / 60, s % 60);
}

static int view_mp4(const char *path)
{
    char err[128];
    if (!video_available()) { ui_msg("Media", "MP4 support is not available in this build."); return A_ERR; }
    status(" Opening video...", ""); t_flush();
    Video *v = video_open(path, err);
    if (!v) { ui_msg("Media", err); return A_ERR; }
    int sw, sh, fill = 0, dith = DITHER_ORDERED, paused = 0, ended = 0, dw = 0, dh = 0, shown = 0;
    double spar, fps, dur, pts = 0, t0 = now(), cur = 0;
    video_size(v, &sw, &sh, &spar, &fps, &dur);
    Rgb *img = NULL; Canvas *cv = NULL;
    for (;;) {
        int nw, nh, k = 0;
        fit_size(sw, sh, spar, T_W, (T_H - 1) * 2, fill, &nw, &nh);
        if (nw != dw || nh != dh || !cv) {
            dw = nw; dh = nh; cv_free(cv); cv = cv_new(dw, (dh + 1) / 2);
            if (img && (img->w != dw || img->h != dh)) { rgb_free(img); img = NULL; }
            t_redraw();
        }
        int draw = 1;
        if (!paused && !ended) {
            double late = (now() - t0) - pts;
            int r = video_next(v, dw, dh, &img, &pts, late > 0.25);
            if (r <= 0) {
                if (!shown) { video_close(v); rgb_free(img); cv_free(cv); ui_msg("Media", "Cannot decode this video"); return A_ERR; }
                ended = 1;
            } else {
                cur = pts;
                double wait = pts - (now() - t0);
                if (wait < -0.12 && shown) draw = 0;          /* spozniona klatka - nie rysuj */
                while (draw && !k && (wait = pts - (now() - t0)) > 0.005) k = t_key((int)(wait * 1000));
                if (draw) { rgb_to_canvas(img, cv, dith); shown++; }
            }
        }
        if (draw) {
            char l[300], a[16], b[16];
            show_canvas_centered(cv, 0, 0);
            fmt_time(a, cur); fmt_time(b, dur);
            snprintf(l, sizeof l, " %s  %s / %s  %dx%d -> %dx%d%s", base(path), a, b, sw, sh, dw, dh,
                     ended ? "  end" : paused ? "  paused" : "");
            status(l, "space pause  <- -> 10s  d dither  f fill  q ");
            t_flush();
        }
        if (!k) k = t_key((paused || ended) ? -1 : 0);
        if (!k) continue;
        int a = common_key(k);
        if (a) { video_close(v); rgb_free(img); cv_free(cv); return a; }
        if (k == ' ') {
            if (ended) { video_seek(v, 0); ended = paused = 0; pts = 0; t0 = now(); }
            else { paused = !paused; t0 = now() - pts; }
        } else if (k == K_LEFT || k == K_RIGHT) {
            double t = cur + (k == K_LEFT ? -10 : 10);
            if (t < 0) t = 0;
            if (dur > 0 && t > dur - 1) t = dur - 1;
            status(" Seeking...", ""); t_flush();
            if (video_seek(v, t) == 0) {
                double p = 0;
                ended = 0;
                while (video_next(v, dw, dh, &img, &p, 1) > 0 && p < t - 0.05) ;   /* do wlasciwej klatki */
                pts = cur = p; t0 = now() - p;
                if (img) rgb_to_canvas(img, cv, dith);
            }
        } else if (k == 'r' || k == K_HOME) { video_seek(v, 0); ended = 0; pts = 0; t0 = now(); }
        else if (k == 'd') { dith = (dith + 1) % 3; if (img) rgb_to_canvas(img, cv, dith); }
        else if (k == 'f') fill = !fill;
    }
}

static int show(const char *f)
{
    const char *e = file_ext(f);
    t_redraw();
    if (!strcmp(e, "bmp")) return view_bmp(f);
    if (!strcmp(e, "hpf")) return view_hpf(f);
    if (!strcmp(e, "hvf")) return view_hvf(f);
    if (!strcmp(e, "mp4") || !strcmp(e, "m4v") || !strcmp(e, "mov")) return view_mp4(f);
    ui_msg("Media", "Unknown file type.\nMedia opens .bmp, .mp4, .hpf and .hvf files.");
    return A_ERR;
}

int media_main(int argc, char **argv)
{
    char picked[1024];
    char **files = argv + 1;
    int n = argc - 1, i = 0, help = 0;
    for (int j = 1; j < argc; j++) if (!strcmp(argv[j], "-h") || !strcmp(argv[j], "--help")) help = 1;
    if (help) {
        printf("Usage: media [FILE...]\nShows .bmp and .mp4 as colored squares, and Hamster .hpf/.hvf files.\n"
               "Keys: q quit, n/p next/previous file, d dithering, f fill window, space pause.\n");
        return 0;
    }
    t_init();
    if (n == 0) {
        while (ui_pick_file("Media - open a picture or film", "bmp mp4 hpf hvf", picked, sizeof picked))
            if (show(picked) == A_QUIT) break;
    } else {
        for (;;) {
            int a = show(files[i]);
            if (a == A_QUIT || (a == A_ERR && n == 1)) break;
            if (a == A_PREV) i = (i + n - 1) % n; else i = (i + 1) % n;
        }
    }
    t_end();
    return 0;
}
