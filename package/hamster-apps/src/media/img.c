/* Obrazy: paleta VGA, plotno z komorek, zamiana pikseli na kolorowe kratki,
 * zmniejszanie, czcionka CP437 do rysowania liter w BMP/MP4. */
#include "hm.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

const uint8_t VGA_RGB[16][3] = {
    {0,0,0},{0,0,170},{0,170,0},{0,170,170},{170,0,0},{170,0,170},{170,85,0},{170,170,170},
    {85,85,85},{85,85,255},{85,255,85},{85,255,255},{255,85,85},{255,85,255},{255,255,85},{255,255,255}
};

/* ---------- plotno ---------- */
Canvas *cv_new(int w, int h)
{
    Canvas *c = malloc(sizeof *c);
    if (!c) return NULL;
    c->w = w; c->h = h;
    c->c = malloc((size_t)w * h * sizeof(Cell));
    if (!c->c) { free(c); return NULL; }
    cv_clear(c, AT(7, 0));
    return c;
}
Canvas *cv_dup(const Canvas *s)
{
    Canvas *c = cv_new(s->w, s->h);
    if (c) memcpy(c->c, s->c, (size_t)s->w * s->h * sizeof(Cell));
    return c;
}
void cv_copy(Canvas *d, const Canvas *s) { memcpy(d->c, s->c, (size_t)s->w * s->h * sizeof(Cell)); }
void cv_free(Canvas *c) { if (c) { free(c->c); free(c); } }
void cv_clear(Canvas *c, uint8_t at)
{
    for (int i = 0; i < c->w * c->h; i++) c->c[i] = (Cell){ ' ', at };
}

void cell_halves(Cell c, int *top, int *bot)
{
    switch (c.ch) {
    case CH_UPPER: *top = FG(c.at); *bot = BG(c.at); break;
    case CH_LOWER: *top = BG(c.at); *bot = FG(c.at); break;
    case CH_FULL:  *top = *bot = FG(c.at); break;
    default:       *top = *bot = BG(c.at); break;   /* spacja i litery: tlo */
    }
}

static int dark_of(int c)
{
    static int8_t t[16] = { -1 };
    if (t[0] < 0) {
        for (int i = 0; i < 16; i++) {
            int best = 0, bd = 1 << 30;
            for (int j = 0; j < 8; j++) {
                int d = 0;
                for (int k = 0; k < 3; k++) { int e = VGA_RGB[i][k] - VGA_RGB[j][k]; d += e * e; }
                if (d < bd) { bd = d; best = j; }
            }
            t[i] = best;
        }
    }
    return t[c];
}

Cell cell_from_halves(int a, int b)
{
    if (a == b) return a < 8 ? (Cell){ ' ', AT(7, a) } : (Cell){ CH_FULL, AT(a, 0) };
    if (b < 8) return (Cell){ CH_UPPER, AT(a, b) };
    if (a < 8) return (Cell){ CH_LOWER, AT(b, a) };
    return (Cell){ CH_UPPER, AT(a, dark_of(b)) };   /* dwa jasne kolory: dol przyciemniony */
}

int cv_getpx(const Canvas *c, int x, int y)
{
    if (x < 0 || y < 0 || x >= c->w || y >= c->h * 2) return -1;
    int t, b;
    cell_halves(c->c[(y / 2) * c->w + x], &t, &b);
    return (y & 1) ? b : t;
}
void cv_setpx(Canvas *c, int x, int y, int col)
{
    if (x < 0 || y < 0 || x >= c->w || y >= c->h * 2) return;
    Cell *k = &c->c[(y / 2) * c->w + x];
    int t, b;
    cell_halves(*k, &t, &b);
    if (y & 1) b = col; else t = col;
    *k = cell_from_halves(t, b);
}

/* ---------- RGB ---------- */
Rgb *rgb_new(int w, int h)
{
    Rgb *r = malloc(sizeof *r);
    if (!r) return NULL;
    r->w = w; r->h = h; r->p = calloc((size_t)w * h, 3);
    if (!r->p) { free(r); return NULL; }
    return r;
}
void rgb_free(Rgb *r) { if (r) { free(r->p); free(r); } }

static int nearest(int r, int g, int b, int lim, int alsoc)
{
    int best = 0, bd = 1 << 30;
    for (int i = 0; i < 16; i++) {
        if (lim && i >= 8 && i != alsoc) continue;
        int dr = r - VGA_RGB[i][0], dg = g - VGA_RGB[i][1], db = b - VGA_RGB[i][2];
        int d = 3 * dr * dr + 4 * dg * dg + 2 * db * db;   /* oko jest czulsze na zielen */
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static const int BAYER[4][4] = { {0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5} };

/* Kazda komorka = 2 piksele (gora/dol). Gora moze miec dowolny z 16 kolorow,
 * dol musi pasowac do ograniczen terminala (tlo tylko 0-7), wiec przy jasnej
 * gorze dol wybierany jest z kolorow ciemnych albo takiego samego jak gora. */
void rgb_to_canvas(const Rgb *src, Canvas *dst, int dither)
{
    int w = dst->w, h2 = dst->h * 2;
    int *err = NULL;
    if (dither == DITHER_FS) err = calloc((size_t)(w + 2) * 2 * 3, sizeof(int));
    uint8_t *rowtop = malloc(w);
    for (int y = 0; y < h2; y++) {
        int *e0 = err ? err + ((y & 1) * (w + 2) * 3) : NULL;
        int *e1 = err ? err + (((y + 1) & 1) * (w + 2) * 3) : NULL;
        if (e1) memset(e1, 0, (w + 2) * 3 * sizeof(int));
        for (int x = 0; x < w; x++) {
            int r = 0, g = 0, b = 0;
            if (y < src->h && x < src->w) {
                const uint8_t *p = src->p + ((size_t)y * src->w + x) * 3;
                r = p[0]; g = p[1]; b = p[2];
            }
            if (dither == DITHER_ORDERED) {
                int t = (BAYER[y & 3][x & 3] - 8) * 6;
                r += t; g += t; b += t;
            } else if (e0) {
                r += e0[(x + 1) * 3] / 16; g += e0[(x + 1) * 3 + 1] / 16; b += e0[(x + 1) * 3 + 2] / 16;
            }
            if (r < 0) r = 0; if (r > 255) r = 255;
            if (g < 0) g = 0; if (g > 255) g = 255;
            if (b < 0) b = 0; if (b > 255) b = 255;
            int c;
            if (y & 1) {
                int t = rowtop[x];
                c = nearest(r, g, b, t >= 8, t);
                dst->c[(y / 2) * w + x] = cell_from_halves(t, c);
            } else {
                c = nearest(r, g, b, 0, 0);
                rowtop[x] = c;
                if (y + 1 >= h2) dst->c[(y / 2) * w + x] = cell_from_halves(c, c);
            }
            if (e0) {
                int er = (r - VGA_RGB[c][0]) * 3 / 4, eg = (g - VGA_RGB[c][1]) * 3 / 4, eb = (b - VGA_RGB[c][2]) * 3 / 4;
                int *n = e0 + (x + 2) * 3;          /* prawo 7/16 */
                n[0] += er * 7; n[1] += eg * 7; n[2] += eb * 7;
                int *d = e1 + x * 3;               /* dol: 3,5,1 */
                d[0] += er * 3; d[1] += eg * 3; d[2] += eb * 3;
                d[3] += er * 5; d[4] += eg * 5; d[5] += eb * 5;
                d[6] += er;     d[7] += eg;     d[8] += eb;
            }
        }
    }
    free(err); free(rowtop);
}

Rgb *canvas_to_rgb(const Canvas *c, int scale)
{
    if (scale <= 1) {
        Rgb *r = rgb_new(c->w, c->h * 2);
        if (!r) return NULL;
        for (int y = 0; y < c->h * 2; y++)
            for (int x = 0; x < c->w; x++) {
                int k = cv_getpx(c, x, y);
                memcpy(r->p + ((size_t)y * c->w + x) * 3, VGA_RGB[k], 3);
            }
        return r;
    }
    Rgb *r = rgb_new(c->w * 8, c->h * 16);
    if (!r) return NULL;
    for (int cy = 0; cy < c->h; cy++)
        for (int cx = 0; cx < c->w; cx++) {
            Cell k = c->c[cy * c->w + cx];
            const uint8_t *g = font_glyph(k.ch);
            for (int j = 0; j < 16; j++)
                for (int i = 0; i < 8; i++) {
                    int col = (g[j] & (0x80 >> i)) ? FG(k.at) : BG(k.at);
                    memcpy(r->p + ((size_t)(cy * 16 + j) * r->w + cx * 8 + i) * 3, VGA_RGB[col], 3);
                }
        }
    return r;
}

/* ---------- zmniejszanie ---------- */
Scaler *sc_new(int sw, int sh, int dw, int dh)
{
    Scaler *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->sw = sw; s->sh = sh; s->dw = dw; s->dh = dh;
    s->acc = calloc((size_t)dw * dh * 3, sizeof(uint32_t));
    s->cnt = calloc((size_t)dw * dh, sizeof(uint16_t));
    if (!s->acc || !s->cnt) { sc_free(s); return NULL; }
    return s;
}
void sc_reset(Scaler *s)
{
    memset(s->acc, 0, (size_t)s->dw * s->dh * 3 * sizeof(uint32_t));
    memset(s->cnt, 0, (size_t)s->dw * s->dh * sizeof(uint16_t));
}
void sc_free(Scaler *s) { if (s) { free(s->acc); free(s->cnt); free(s); } }
void sc_row(Scaler *s, int y, const uint8_t *row)
{
    int dy = (int)((int64_t)y * s->dh / s->sh);
    if (dy >= s->dh) dy = s->dh - 1;
    uint32_t *a = s->acc + (size_t)dy * s->dw * 3;
    uint16_t *n = s->cnt + (size_t)dy * s->dw;
    /* przy duzym zmniejszeniu wystarczy co ktorys piksel (szybciej na 486) */
    int step = s->sw / s->dw / 4; if (step < 1) step = 1;
    for (int x = 0; x < s->sw; x += step) {
        int dx = (int)((int64_t)x * s->dw / s->sw);
        if (dx >= s->dw) dx = s->dw - 1;
        a[dx * 3] += row[x * 3]; a[dx * 3 + 1] += row[x * 3 + 1]; a[dx * 3 + 2] += row[x * 3 + 2];
        if (n[dx] < 65000) n[dx]++;
        else { a[dx * 3] -= a[dx * 3] / n[dx]; a[dx * 3 + 1] -= a[dx * 3 + 1] / n[dx]; a[dx * 3 + 2] -= a[dx * 3 + 2] / n[dx]; }
    }
}
Rgb *sc_finish(Scaler *s, Rgb *r)
{
    if (!r || r->w != s->dw || r->h != s->dh) { rgb_free(r); r = rgb_new(s->dw, s->dh); }
    if (!r) return NULL;
    for (int i = 0; i < s->dw * s->dh; i++) {
        int n = s->cnt[i];
        if (!n && i >= s->dw) { memcpy(r->p + i * 3, r->p + (i - s->dw) * 3, 3); continue; }  /* zmniejszanie w pionie < 1 wiersz */
        if (!n) n = 1;
        r->p[i * 3] = s->acc[i * 3] / n; r->p[i * 3 + 1] = s->acc[i * 3 + 1] / n; r->p[i * 3 + 2] = s->acc[i * 3 + 2] / n;
    }
    return r;
}

/* ---------- proporcje ekranu ---------- */
static int read_font_height(void)
{
    const char *home = getenv("HOME");
    char p[512]; int f = 16;
    if (!home) return 16;
    snprintf(p, sizeof p, "%s/.hamster/display", home);
    FILE *fp = fopen(p, "r");
    if (!fp) return 16;
    char line[128];
    while (fgets(line, sizeof line, fp)) if (!strncmp(line, "FONT=", 5)) f = atoi(line + 5);
    fclose(fp);
    return (f == 8 || f == 14 || f == 16) ? f : 16;
}
static int scanlines(void)
{
    FILE *fp = fopen("/proc/cmdline", "r");
    char b[1024] = "";
    if (fp) { if (!fgets(b, sizeof b, fp)) b[0] = 0; fclose(fp); }
    return strstr(b, "vga=0x0f05") || strstr(b, "vga=3845") ? 480 : 400;
}
int screen_rows(void) { return scanlines() / read_font_height(); }
double screen_par(void)
{
    /* ekran 4:3, 80 kolumn; polowka komorki = font/2 linii */
    double col = 4.0 / 80.0, half = (read_font_height() / 2.0) * 3.0 / scanlines();
    return half / col;
}

void fit_size(int sw, int sh, double spar, int maxw, int maxh, int fill, int *dw, int *dh)
{
    double par = screen_par();
    /* rozmiar "naturalny": 1 piksel obrazu = 1 kolumna, wysokosc poprawiona o proporcje */
    double nw = sw, nh = sh * spar / par;
    if (nh < 1) nh = 1;
    double k = 1.0;
    if (nw > maxw || nh > maxh || fill) {
        double kx = maxw / nw, ky = maxh / nh;
        k = kx < ky ? kx : ky;
    }
    *dw = (int)(nw * k + 0.5); *dh = (int)(nh * k + 0.5);
    if (*dw < 1) *dw = 1; if (*dh < 1) *dh = 1;
    if (*dw > maxw) *dw = maxw; if (*dh > maxh) *dh = maxh;
}

/* ---------- czcionka ---------- */
static uint8_t FONT[256][16];
static int font_ok;
const uint8_t *font_glyph(int ch)
{
    if (!font_ok) {
        static const char *paths[] = { "/usr/share/consolefonts/cp437-8x16.psf", "/usr/share/hamster/fonts/cp437-8x16.psf",
                                       "/usr/share/kbd/consolefonts/cp437-8x16.psf", NULL };
        font_ok = 1;
        for (int i = 0; paths[i]; i++) {
            FILE *f = fopen(paths[i], "rb");
            if (!f) continue;
            uint8_t h[4];
            if (fread(h, 1, 4, f) == 4 && h[0] == 0x36 && h[1] == 0x04 && h[3] == 16) {
                if (fread(FONT, 16, 256, f) == 256) { fclose(f); return FONT[ch & 255]; }
            }
            fclose(f);
        }
        /* awaryjnie: tylko klocki */
        for (int j = 0; j < 16; j++) { FONT[CH_FULL][j] = 0xff; FONT[CH_UPPER][j] = j < 8 ? 0xff : 0; FONT[CH_LOWER][j] = j >= 8 ? 0xff : 0; }
        for (int c = 33; c < 127; c++) for (int j = 4; j < 12; j++) FONT[c][j] = 0x3c;
    }
    return FONT[ch & 255];
}

const char *file_ext(const char *path)
{
    static char e[16];
    const char *d = strrchr(path, '.'), *s = strrchr(path, '/');
    if (!d || (s && d < s)) return "";
    int i;
    for (i = 0; d[i + 1] && i < 15; i++) e[i] = (d[i + 1] >= 'A' && d[i + 1] <= 'Z') ? d[i + 1] + 32 : d[i + 1];
    e[i] = 0;
    return e;
}
