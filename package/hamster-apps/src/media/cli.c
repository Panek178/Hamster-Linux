/* Polecenia bez interfejsu, uzywane przez tapete pulpitu i ekran logowania:
 *   hamster-media --render ZRODLO WYJSCIE.hpf KOLUMNY WIERSZE TRYB ATRYBUT
 *        ZRODLO: .bmp .hpf .hvf .mp4 (pierwsza klatka) albo wzor:NAZWA:TEKST:TLO
 *        TRYB:   fit (zmniejsz, zachowaj proporcje), fill (wypelnij, przytnij),
 *                center (bez powiekszania), tile (powtarzaj)
 *        ATRYBUT: kolor reszty ekranu, liczba 0-255 (tekst | tlo << 4)
 *   hamster-media --ansi PLIK.hpf      - wypisz obraz jako sekwencje terminala
 *   hamster-media --pick "bmp hpf"     - wybierz plik (sciezka na stdout)
 * Wzory: solid light medium dark dots hamster grid bricks */
#include "hm.h"
#include <stdlib.h>
#include <string.h>

static Canvas *pattern(const char *name, int fg, int bg)
{
    uint8_t at = AT(fg, bg & 7);
    static const char *ham[] = { "                    ", "      (\\_/)         ", "     (='.'=)        ",
                                 "     (\")_(\")        ", "                    ", "                    " };
    Canvas *c;
    if (!strcmp(name, "hamster")) {
        c = cv_new(20, 6);
        for (int y = 0; y < 6; y++) for (int x = 0; x < 20; x++) c->c[y * 20 + x] = (Cell){ (uint8_t)ham[y][x], at };
    } else if (!strcmp(name, "dots")) {
        c = cv_new(4, 2); cv_clear(c, at);
        c->c[0].ch = 0xFA; c->c[6].ch = 0xFA;
    } else if (!strcmp(name, "grid")) {
        c = cv_new(4, 2); cv_clear(c, at);
        for (int x = 0; x < 4; x++) c->c[4 + x].ch = 0xC4;
        c->c[0].ch = 0xB3; c->c[4].ch = 0xC5;
    } else if (!strcmp(name, "bricks")) {
        static const char *b[] = { "\xdf\xdf\xdf\xdf\xdf\xdf\xdc", "\xdf\xdf\xdc\xdf\xdf\xdf\xdf" };
        c = cv_new(7, 2);
        for (int y = 0; y < 2; y++) for (int x = 0; x < 7; x++) c->c[y * 7 + x] = (Cell){ (uint8_t)b[y][x], at };
    } else {
        c = cv_new(1, 1); cv_clear(c, at);
        if (!strcmp(name, "light")) c->c[0].ch = 0xB0;
        else if (!strcmp(name, "medium")) c->c[0].ch = 0xB1;
        else if (!strcmp(name, "dark")) c->c[0].ch = 0xB2;
    }
    return c;
}

/* wklej obrazek src na srodek dst (przytnij, jesli wiekszy) */
static void paste_center(Canvas *dst, const Canvas *src)
{
    int ox = (dst->w - src->w) / 2, oy = (dst->h - src->h) / 2;
    for (int y = 0; y < src->h; y++)
        for (int x = 0; x < src->w; x++) {
            int dx = ox + x, dy = oy + y;
            if (dx >= 0 && dy >= 0 && dx < dst->w && dy < dst->h) dst->c[dy * dst->w + dx] = src->c[y * src->w + x];
        }
}

/* obraz z pikseli (bmp/mp4) dopasowany do ekranu */
static Canvas *render_pixels(const char *path, int cols, int rows, const char *mode, char *err)
{
    const char *e = file_ext(path);
    int sw, sh, dw, dh; double spar = 1;
    Video *v = NULL;
    if (!strcmp(e, "bmp")) { if (bmp_info(path, &sw, &sh, &spar, err)) return NULL; }
    else {
        double fps, dur;
        v = video_open(path, err);
        if (!v) return NULL;
        video_size(v, &sw, &sh, &spar, &fps, &dur);
    }
    int maxw = cols, maxh = rows * 2;
    if (!strcmp(mode, "fill")) {
        double par = screen_par(), nw = sw, nh = sh * spar / par;
        double k = maxw / nw > maxh / nh ? maxw / nw : maxh / nh;
        dw = (int)(nw * k + 0.5); dh = (int)(nh * k + 0.5);
    } else fit_size(sw, sh, spar, maxw, maxh, !strcmp(mode, "fit"), &dw, &dh);
    if (dw < 1) dw = 1; if (dh < 1) dh = 1;
    Rgb *img = NULL;
    if (v) {
        double pts; int r = video_next(v, dw, dh, &img, &pts, 0);
        video_close(v);
        if (r <= 0) { strcpy(err, "Cannot decode the video"); rgb_free(img); return NULL; }
    } else {
        /* bmp_load_fit dopasowuje do (dw, dh) - przy "fill" wiekszego niz ekran */
        img = bmp_load_fit(path, dw, dh, 1, err);
        if (!img) return NULL;
    }
    Canvas *c = cv_new(img->w, (img->h + 1) / 2);
    rgb_to_canvas(img, c, DITHER_FS);
    rgb_free(img);
    return c;
}

static Canvas *load_any(const char *src, int cols, int rows, const char *mode, char *err)
{
    if (!strncmp(src, "pattern:", 8)) {
        char name[32] = "solid"; int fg = 7, bg = 1;
        sscanf(src + 8, "%31[^:]:%d:%d", name, &fg, &bg);
        return pattern(name, fg, bg);
    }
    const char *e = file_ext(src);
    if (!strcmp(e, "hpf")) return hpf_load(src, err);
    if (!strcmp(e, "hvf")) {
        HvfReader *r = hvf_open(src, err);
        if (!r) return NULL;
        int ms; Canvas *c = NULL;
        if (hvf_next(r, &ms) > 0) c = cv_dup(r->cv); else strcpy(err, "The film is empty");
        hvf_close(r);
        return c;
    }
    if (!strcmp(e, "bmp") || !strcmp(e, "mp4") || !strcmp(e, "m4v") || !strcmp(e, "mov"))
        return render_pixels(src, cols, rows, strcmp(mode, "tile") ? mode : "center", err);
    strcpy(err, "Unknown picture type");
    return NULL;
}

static int do_render(int argc, char **argv)
{
    if (argc < 8) { fprintf(stderr, "usage: --render SRC OUT.hpf COLS ROWS fit|fill|center|tile ATTR\n"); return 2; }
    const char *src = argv[2], *out = argv[3], *mode = argv[6];
    int cols = atoi(argv[4]), rows = atoi(argv[5]), at = atoi(argv[7]);
    char err[160] = "";
    if (cols < 1 || rows < 1 || cols > 255 || rows > 255) { fprintf(stderr, "bad size\n"); return 2; }
    Canvas *img = load_any(src, cols, rows, mode, err);
    if (!img) { fprintf(stderr, "%s: %s\n", src, err); return 1; }
    Canvas *scr = cv_new(cols, rows);
    cv_clear(scr, (uint8_t)at);
    if (!strcmp(mode, "tile")) {
        for (int y = 0; y < rows; y++)
            for (int x = 0; x < cols; x++) scr->c[y * cols + x] = img->c[(y % img->h) * img->w + x % img->w];
    } else paste_center(scr, img);
    int r = hpf_save(out, scr, err);
    if (r) fprintf(stderr, "%s: %s\n", out, err);
    cv_free(img); cv_free(scr);
    return r ? 1 : 0;
}

static int do_ansi(int argc, char **argv)
{
    char err[160];
    if (argc < 3) return 2;
    Canvas *c = hpf_load(argv[2], err);
    if (!c) { fprintf(stderr, "%s: %s\n", argv[2], err); return 1; }
    static const char A[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };
    int utf = getenv("TWDISPLAY") == NULL && !getenv("HAMSTER_RAW");
    int last = -1;
    if (!utf) fputs("\033(U", stdout);
    for (int y = 0; y < c->h; y++) {
        printf("\033[%d;1H", y + 1);
        for (int x = 0; x < c->w; x++) {
            Cell k = c->c[y * c->w + x];
            if (k.at != last) {
                int f = FG(k.at), b = BG(k.at) & 7;
                printf(f >= 8 ? "\033[0;1;%d;%dm" : "\033[0;%d;%dm", 30 + A[f & 7], 40 + A[b]);
                last = k.at;
            }
            if (utf) { char u[4]; fwrite(u, 1, utf8_put(u, CP437_UNI[k.ch]), stdout); }
            else putchar(k.ch < 32 || k.ch == 127 || k.ch == 0x9b ? ' ' : k.ch);
        }
    }
    fputs(utf ? "\033[0m" : "\033[0m\033(K", stdout);
    cv_free(c);
    return 0;
}

static int do_pick(int argc, char **argv)
{
    char out[1024];
    t_init();
    int ok = ui_pick_file(argc > 3 ? argv[3] : "Choose a picture", argc > 2 ? argv[2] : "bmp hpf hvf mp4", out, sizeof out);
    t_end();
    if (!ok) return 1;
    printf("%s\n", out);
    return 0;
}

int cli_main(int argc, char **argv)
{
    if (!strcmp(argv[1], "--render")) return do_render(argc, argv);
    if (!strcmp(argv[1], "--ansi")) return do_ansi(argc, argv);
    if (!strcmp(argv[1], "--pick")) return do_pick(argc, argv);
    fprintf(stderr, "unknown option %s\n", argv[1]);
    return 2;
}
