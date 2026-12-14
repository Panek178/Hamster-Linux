/* hfm - Hamster Film Maker: filmy poklatkowe (.hvf i .mp4).
 * Kazda klatka rysowana jest w edytorze Draw (z podgladem poprzedniej klatki). */
#include "hm.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

#define MAXF 2000
typedef struct {
    Canvas *f[MAXF]; int ms[MAXF]; int n, cur, w, h, deftime, dirty;
    char path[1024];
} Film;

static double now(void)
{
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void film_free(Film *F) { for (int i = 0; i < F->n; i++) cv_free(F->f[i]); F->n = 0; F->cur = 0; }

static void film_new(Film *F, int w, int h)
{
    film_free(F);
    F->w = w; F->h = h; F->deftime = 200;
    F->f[0] = cv_new(w, h); F->ms[0] = F->deftime; F->n = 1; F->cur = 0; F->dirty = 0; F->path[0] = 0;
}

static int insert(Film *F, int at, Canvas *c, int ms)
{
    if (F->n >= MAXF || !c) { cv_free(c); return -1; }
    memmove(F->f + at + 1, F->f + at, sizeof(Canvas *) * (F->n - at));
    memmove(F->ms + at + 1, F->ms + at, sizeof(int) * (F->n - at));
    F->f[at] = c; F->ms[at] = ms; F->n++; F->dirty = 1;
    return 0;
}

static void draw_main_screen(Film *F, const char *msg)
{
    const char *nm = F->path[0] ? strrchr(F->path, '/') : NULL;
    nm = nm ? nm + 1 : (F->path[0] ? F->path : "untitled");
    int total = 0; for (int i = 0; i < F->n; i++) total += F->ms[i];
    t_fill(0, 0, T_W, 1, ' ', UI_BAR);
    t_textf(0, 0, UI_BAR, " Hamster Film Maker  %s%s  frame %d/%d  %d ms  film %d.%ds  %dx%d",
            nm, F->dirty ? "*" : "", F->cur + 1, F->n, F->ms[F->cur], total / 1000, (total % 1000) / 100, F->w, F->h);
    /* podglad */
    int vh = T_H - 3, vw = T_W;
    t_fill(0, 1, T_W, vh, 0xB0, AT(8, 0));
    Canvas *c = F->f[F->cur];
    int x0 = c->w < vw ? (vw - c->w) / 2 : 0, y0 = 1 + (c->h < vh ? (vh - c->h) / 2 : 0);
    t_canvas(c, 0, 0, x0, y0, c->w < vw ? c->w : vw, c->h < vh ? c->h : vh);
    /* tasma filmowa */
    int y = T_H - 2, per = 5, vis = T_W / per, first = F->cur - vis / 2;
    if (first > F->n - vis) first = F->n - vis;
    if (first < 0) first = 0;
    t_fill(0, y, T_W, 1, 0xCD, AT(8, 0));
    for (int i = 0; i < vis && first + i < F->n; i++) {
        char b[8]; snprintf(b, sizeof b, "%4d", first + i + 1);
        t_text(i * per, y, b, first + i == F->cur ? UI_SEL : AT(7, 0));
        t_put(i * per + 4, y, 0xB3, AT(8, 0));
    }
    t_fill(0, T_H - 1, T_W, 1, ' ', UI_BAR);
    if (msg && *msg) t_text(0, T_H - 1, msg, AT(15, 4));
    else t_text(0, T_H - 1, " Enter edit  a add  d copy  x del  <-> frame  t time  space play  s save  F1 more", UI_BAR);
    t_flush();
}

static void play(Film *F)
{
    int i = 0;
    double due = now();
    for (;;) {
        F->cur = i;
        draw_main_screen(F, " Playing - any key stops");
        due += F->ms[i] / 1000.0;
        int w = (int)((due - now()) * 1000);
        if (w < 0) { w = 0; due = now(); }
        int k = t_key(w);
        if (k && k != K_RESIZE) break;
        if (++i >= F->n) i = 0;
    }
}

static int save_film(Film *F, const char *path, char *err)
{
    const char *e = file_ext(path);
    if (!strcmp(e, "hvf")) {
        HvfWriter *w = hvf_create(path, F->w, F->h, F->deftime, err);
        if (!w) return -1;
        for (int i = 0; i < F->n; i++) hvf_add(w, F->f[i], F->ms[i]);
        return hvf_finish(w, err);
    }
    if (!strcmp(e, "mp4")) {
        if (!video_available()) { strcpy(err, "MP4 support is not available in this build - save as .hvf"); return -1; }
        VEnc *v = venc_open(path, F->w * 8, F->h * 16, err);
        if (!v) return -1;
        int64_t t = 0;
        for (int i = 0; i < F->n; i++) {
            char m[80]; snprintf(m, sizeof m, " Saving MP4: frame %d of %d ...", i + 1, F->n);
            draw_main_screen(F, m);
            Rgb *r = canvas_to_rgb(F->f[i], 8);
            if (!r || venc_frame(v, r, t)) { rgb_free(r); venc_close(v, t, err); strcpy(err, "Error while encoding MP4"); return -1; }
            rgb_free(r);
            t += F->ms[i];
        }
        return venc_close(v, t, err);
    }
    strcpy(err, "Use .hvf (Hamster video) or .mp4 as the file name ending");
    return -1;
}

static int open_film(Film *F, const char *path, char *err)
{
    const char *e = file_ext(path);
    if (!strcmp(e, "hvf")) {
        HvfReader *r = hvf_open(path, err);
        if (!r) return -1;
        film_free(F);
        F->w = r->w; F->h = r->h; F->deftime = r->deftime;
        int ms, res;
        while (F->n < MAXF && (res = hvf_next(r, &ms)) > 0) { F->f[F->n] = cv_dup(r->cv); F->ms[F->n] = ms; F->n++; }
        hvf_close(r);
        if (!F->n) { film_new(F, T_W, T_H - 3); strcpy(err, "The film is empty or damaged"); return -1; }
        F->cur = 0; F->dirty = 0; snprintf(F->path, sizeof F->path, "%s", path);
        return 0;
    }
    if (!strcmp(e, "mp4")) {
        Video *v = video_open(path, err);
        if (!v) return -1;
        int sw, sh, dw, dh; double par, fps, dur, pts, last = 0;
        video_size(v, &sw, &sh, &par, &fps, &dur);
        int w = T_W, h = T_H - 3;
        fit_size(sw, sh, par, w, h * 2, 1, &dw, &dh);
        film_free(F);
        F->w = dw; F->h = (dh + 1) / 2; F->deftime = fps > 0 ? (int)(1000 / fps + 0.5) : 40;
        Rgb *img = NULL;
        int limit = 300, r;
        while (F->n < limit && (r = video_next(v, dw, dh, &img, &pts, 0)) > 0) {
            Canvas *c = cv_new(F->w, F->h);
            rgb_to_canvas(img, c, DITHER_FS);
            if (F->n) { int d = (int)((pts - last) * 1000 + 0.5); F->ms[F->n - 1] = d > 0 ? d : F->deftime; }
            last = pts;
            F->f[F->n] = c; F->ms[F->n] = F->deftime; F->n++;
            if (F->n % 5 == 0) { char m[80]; snprintf(m, sizeof m, " Importing frame %d (max %d) ...", F->n, limit); F->cur = F->n - 1; draw_main_screen(F, m); }
        }
        video_close(v); rgb_free(img);
        if (!F->n) { film_new(F, T_W, T_H - 3); strcpy(err, "Cannot decode this video"); return -1; }
        F->cur = 0; F->dirty = 1;
        snprintf(F->path, sizeof F->path, "%s", path);
        char *d = strrchr(F->path, '.'); if (d) strcpy(d, ".hvf");
        return 0;
    }
    strcpy(err, "Film Maker opens .hvf and .mp4 files");
    return -1;
}

static const char *HELP =
    "Film Maker makes stop-motion films, frame by frame.\n"
    "Enter / e   draw this frame (the editor shows the previous\n"
    "            frame faintly - 'o' turns that off)\n"
    "a           add an empty frame after this one\n"
    "d           copy this frame (easy small changes = animation)\n"
    "x / Del     delete this frame\n"
    "< >         move this frame left / right\n"
    "<- -> Home End   go to frame (mouse: click the film strip)\n"
    "t           time of this frame in ms     T  time of all frames\n"
    "space / p   play the film\n"
    "s / ^S      save: name.hvf (Hamster video, keeps letters) or\n"
    "            name.mp4 (normal video, any player can show it)\n"
    "o open (.hvf, or .mp4 to import)   n new film   q quit";

static int ask_save(Film *F, char *msg)
{
    char name[1024], err[160] = "";
    snprintf(name, sizeof name, "%s", F->path[0] ? F->path : "film.hvf");
    if (!ui_input("Save film as (.hvf or .mp4): ", name, sizeof name) || !name[0]) return -1;
    if (!*file_ext(name)) strncat(name, ".hvf", sizeof name - strlen(name) - 1);
    if (save_film(F, name, err)) { snprintf(msg, 160, " %s", err); return -1; }
    if (!strcmp(file_ext(name), "hvf")) { snprintf(F->path, sizeof F->path, "%s", name); F->dirty = 0; }
    else F->dirty = 0;
    snprintf(msg, 160, " Saved %s", name);
    return 0;
}

int hfm_main(int argc, char **argv)
{
    static Film F;
    char msg[160] = "", err[160];
    if (argc > 1 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
        printf("Usage: hfm [FILM.hvf|FILM.mp4]\nHamster Film Maker - stop-motion films. F1 inside shows the keys.\n");
        return 0;
    }
    t_init();
    film_new(&F, T_W, T_H - 3);
    if (argc > 1) {
        if (access(argv[1], F_OK) == 0) { if (open_film(&F, argv[1], err)) snprintf(msg, sizeof msg, " %s", err); }
        else snprintf(F.path, sizeof F.path, "%s", argv[1]);
    }
    for (;;) {
        draw_main_screen(&F, msg);
        msg[0] = 0;
        int k = t_key(-1);
        switch (k) {
        case K_RESIZE: t_redraw(); break;
        case K_F1: ui_msg("Film Maker - help", HELP); break;
        case K_LEFT: case ',': if (F.cur > 0) F.cur--; break;
        case K_RIGHT: case '.': if (F.cur < F.n - 1) F.cur++; break;
        case K_HOME: F.cur = 0; break;
        case K_END: F.cur = F.n - 1; break;
        case K_MOUSE:
            if (!M_REL && M_B == 0 && M_Y == T_H - 2) {
                int vis = T_W / 5, first = F.cur - vis / 2;
                if (first > F.n - vis) first = F.n - vis;
                if (first < 0) first = 0;
                int i = first + M_X / 5;
                if (i < F.n) F.cur = i;
            } else if (!M_REL && M_B == 0 && M_Y > 0 && M_Y < T_H - 2) goto edit;
            else if (M_B == 4 && F.cur > 0) F.cur--;
            else if (M_B == 5 && F.cur < F.n - 1) F.cur++;
            break;
        case K_ENTER: case 'e':
        edit: {
            char title[64]; snprintf(title, sizeof title, "Frame %d/%d", F.cur + 1, F.n);
            EdCtx ctx = { title, NULL, F.cur > 0 ? F.f[F.cur - 1] : NULL, 1, 0 };
            Canvas *c = F.f[F.cur];
            t_redraw();
            editor(&c, &ctx);
            F.f[F.cur] = c;
            if (ctx.dirty) F.dirty = 1;
            t_redraw();
        } break;
        case 'a': if (!insert(&F, F.cur + 1, cv_new(F.w, F.h), F.ms[F.cur])) F.cur++; else strcpy(msg, " Too many frames"); break;
        case 'd': if (!insert(&F, F.cur + 1, cv_dup(F.f[F.cur]), F.ms[F.cur])) F.cur++; else strcpy(msg, " Too many frames"); break;
        case 'x': case K_DEL:
            if (F.n == 1) { cv_clear(F.f[0], AT(7, 0)); F.dirty = 1; break; }
            if (ui_ask("Delete this frame? (y/n)", "yn") == 'y') {
                cv_free(F.f[F.cur]);
                memmove(F.f + F.cur, F.f + F.cur + 1, sizeof(Canvas *) * (F.n - F.cur - 1));
                memmove(F.ms + F.cur, F.ms + F.cur + 1, sizeof(int) * (F.n - F.cur - 1));
                F.n--; if (F.cur >= F.n) F.cur = F.n - 1; F.dirty = 1;
            }
            break;
        case '<': if (F.cur > 0) { Canvas *c = F.f[F.cur]; int m = F.ms[F.cur]; F.f[F.cur] = F.f[F.cur - 1]; F.ms[F.cur] = F.ms[F.cur - 1]; F.f[F.cur - 1] = c; F.ms[F.cur - 1] = m; F.cur--; F.dirty = 1; } break;
        case '>': if (F.cur < F.n - 1) { Canvas *c = F.f[F.cur]; int m = F.ms[F.cur]; F.f[F.cur] = F.f[F.cur + 1]; F.ms[F.cur] = F.ms[F.cur + 1]; F.f[F.cur + 1] = c; F.ms[F.cur + 1] = m; F.cur++; F.dirty = 1; } break;
        case 't': case 'T': {
            char b[16]; snprintf(b, sizeof b, "%d", F.ms[F.cur]);
            if (ui_input(k == 't' ? "Time of this frame (ms, 1000 = 1 second): " : "Time of every frame (ms): ", b, sizeof b)) {
                int v = atoi(b);
                if (v < 10 || v > 60000) strcpy(msg, " Time must be 10..60000 ms");
                else if (k == 't') { F.ms[F.cur] = v; F.dirty = 1; }
                else { for (int i = 0; i < F.n; i++) F.ms[i] = v; F.deftime = v; F.dirty = 1; }
            }
        } break;
        case ' ': case 'p': play(&F); break;
        case 's': case K_CTRL('s'): ask_save(&F, msg); break;
        case 'o': case 'n': case 'q': case K_ESC: case K_CTRL('q'): {
            if (F.dirty) {
                int a = ui_ask("Save the film first? (y/n, Esc = cancel)", "yn");
                if (!a) break;
                if (a == 'y' && ask_save(&F, msg)) break;
            }
            if (k == 'o') {
                char name[1024];
                if (ui_pick_file("Film Maker - open a film", "hvf mp4", name, sizeof name) && open_film(&F, name, err))
                    snprintf(msg, sizeof msg, " %s", err);
            } else if (k == 'n') {
                char sz[32]; snprintf(sz, sizeof sz, "%dx%d", T_W, T_H - 3);
                if (ui_input("New film size (columns x rows): ", sz, sizeof sz)) {
                    int w = 0, h = 0;
                    if (sscanf(sz, "%dx%d", &w, &h) == 2 && w > 0 && h > 0 && w <= 255 && h <= 255) film_new(&F, w, h);
                    else strcpy(msg, " Size must look like 80x22");
                }
            } else { film_free(&F); t_end(); return 0; }
            t_redraw();
        } break;
        }
    }
}
