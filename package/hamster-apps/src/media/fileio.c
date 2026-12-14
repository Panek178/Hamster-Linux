/* Pliki: BMP (odczyt 1/4/8/16/24/32 bit, zapis 24 bit), HPF i HVF.
 *
 * HPF - Hamster Photo Format (obraz z komorek tekstowych):
 *   0  "HPF1"
 *   4  u16 szerokosc (komorki), u16 wysokosc     (little endian)
 *   8  u8 flagi: bit0 = RLE,  u8 0
 *   10 dane: komorki wierszami; komorka = znak CP437 + atrybut (tekst | tlo<<4)
 *      RLE: powtarzane [n 1..255][znak][atrybut]
 *
 * HVF - Hamster Video Format (film z komorek):
 *   0  "HVF1", u16 szer, u16 wys, u16 czas klatki ms (domyslny), u16 0, u32 liczba klatek
 *   16 klatki: u8 typ, u8 0, u16 czas ms (0 = domyslny), u32 dlugosc, dane
 *      typ 0: pelna klatka RLE jak w HPF
 *      typ 1: zmiany wzgledem poprzedniej: [pomin 0..255][ile 0..255] + ile komorek, az do konca ekranu
 */
#include "hm.h"
#include <stdlib.h>
#include <string.h>

static int rd16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr16(uint8_t *p, int v) { p[0] = v; p[1] = v >> 8; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

/* ===================== BMP ===================== */
typedef struct {
    int w, h, bpp, comp, top, stride, ncol;
    uint32_t off, mask[3];
    double par;
    uint8_t pal[256][3];
} BmpH;

static int bmp_head(FILE *f, BmpH *b, char *err)
{
    uint8_t h[138];
    memset(b, 0, sizeof *b);
    if (fread(h, 1, 18, f) != 18 || h[0] != 'B' || h[1] != 'M') { strcpy(err, "Not a BMP file"); return -1; }
    b->off = rd32(h + 10);
    uint32_t hs = rd32(h + 14);
    if (hs > 124 || hs < 12) { strcpy(err, "Unknown BMP header"); return -1; }
    if (fread(h + 18, 1, hs - 4, f) != hs - 4) { strcpy(err, "BMP file is truncated"); return -1; }
    int32_t hh;
    if (hs == 12) {
        b->w = rd16(h + 18); hh = (int16_t)rd16(h + 20); b->bpp = rd16(h + 24); b->comp = 0;
    } else {
        b->w = (int32_t)rd32(h + 18); hh = (int32_t)rd32(h + 22); b->bpp = rd16(h + 28); b->comp = rd32(h + 30);
        b->ncol = rd32(h + 46);
        int32_t xp = rd32(h + 38), yp = rd32(h + 42);
        b->par = (xp > 0 && yp > 0) ? (double)xp / yp : 1.0;
    }
    if (!b->par) b->par = 1.0;
    b->top = hh < 0; b->h = hh < 0 ? -hh : hh;
    if (b->w <= 0 || b->h <= 0 || b->w > 30000 || b->h > 30000) { strcpy(err, "Bad BMP size"); return -1; }
    if (b->comp != 0 && b->comp != 3) { strcpy(err, "Compressed BMP files are not supported"); return -1; }
    if (b->bpp != 1 && b->bpp != 4 && b->bpp != 8 && b->bpp != 16 && b->bpp != 24 && b->bpp != 32) { strcpy(err, "Unsupported BMP color depth"); return -1; }
    if (b->bpp == 16) { b->mask[0] = 0x7c00; b->mask[1] = 0x3e0; b->mask[2] = 0x1f; }
    if (b->bpp == 32) { b->mask[0] = 0xff0000; b->mask[1] = 0xff00; b->mask[2] = 0xff; }
    if (b->comp == 3) {
        if (hs >= 52) { b->mask[0] = rd32(h + 54); b->mask[1] = rd32(h + 58); b->mask[2] = rd32(h + 62); }
        else { uint8_t m[12]; if (fread(m, 1, 12, f) != 12) { strcpy(err, "BMP file is truncated"); return -1; }
               b->mask[0] = rd32(m); b->mask[1] = rd32(m + 4); b->mask[2] = rd32(m + 8); }
    }
    if (b->bpp <= 8) {
        int n = b->ncol ? b->ncol : 1 << b->bpp, es = hs == 12 ? 3 : 4;
        if (n > 256) n = 256;
        fseek(f, 14 + hs, SEEK_SET);
        for (int i = 0; i < n; i++) {
            uint8_t e[4];
            if (fread(e, 1, es, f) != (size_t)es) break;
            b->pal[i][0] = e[2]; b->pal[i][1] = e[1]; b->pal[i][2] = e[0];
        }
    }
    b->stride = ((b->w * b->bpp + 31) / 32) * 4;
    return 0;
}

static int mshift(uint32_t m, int *bits)
{
    int s = 0, n = 0;
    if (!m) { *bits = 0; return 0; }
    while (!(m & 1)) { m >>= 1; s++; }
    while (m & 1) { m >>= 1; n++; }
    *bits = n; return s;
}
static int mget(uint32_t v, uint32_t m)
{
    int n, s = mshift(m, &n);
    if (!n) return 0;
    uint32_t x = (v & m) >> s;
    return n >= 8 ? (int)(x >> (n - 8)) : (int)(x * 255 / ((1u << n) - 1));
}

static void bmp_row(const BmpH *b, const uint8_t *in, uint8_t *out)
{
    for (int x = 0; x < b->w; x++) {
        uint8_t *o = out + x * 3;
        switch (b->bpp) {
        case 1: { int i = (in[x >> 3] >> (7 - (x & 7))) & 1; memcpy(o, b->pal[i], 3); } break;
        case 4: { int i = (in[x >> 1] >> ((x & 1) ? 0 : 4)) & 15; memcpy(o, b->pal[i], 3); } break;
        case 8: memcpy(o, b->pal[in[x]], 3); break;
        case 24: o[0] = in[x * 3 + 2]; o[1] = in[x * 3 + 1]; o[2] = in[x * 3]; break;
        case 16: { uint32_t v = rd16(in + x * 2); o[0] = mget(v, b->mask[0]); o[1] = mget(v, b->mask[1]); o[2] = mget(v, b->mask[2]); } break;
        case 32: {
            if (b->comp == 0) { o[0] = in[x * 4 + 2]; o[1] = in[x * 4 + 1]; o[2] = in[x * 4]; }
            else { uint32_t v = rd32(in + x * 4); o[0] = mget(v, b->mask[0]); o[1] = mget(v, b->mask[1]); o[2] = mget(v, b->mask[2]); }
        } break;
        }
    }
}

int bmp_info(const char *path, int *w, int *h, double *par, char *err)
{
    FILE *f = fopen(path, "rb");
    BmpH b;
    if (!f) { strcpy(err, "Cannot open the file"); return -1; }
    int r = bmp_head(f, &b, err);
    fclose(f);
    if (r) return r;
    *w = b.w; *h = b.h; *par = b.par;
    return 0;
}

Rgb *bmp_load_fit(const char *path, int maxw, int maxh, int fill, char *err)
{
    FILE *f = fopen(path, "rb");
    BmpH b;
    if (!f) { strcpy(err, "Cannot open the file"); return NULL; }
    if (bmp_head(f, &b, err)) { fclose(f); return NULL; }
    int dw, dh;
    fit_size(b.w, b.h, b.par, maxw, maxh, fill, &dw, &dh);
    Scaler *s = sc_new(b.w, b.h, dw, dh);
    uint8_t *in = malloc(b.stride), *row = malloc((size_t)b.w * 3);
    Rgb *r = NULL;
    if (!s || !in || !row) { strcpy(err, "Not enough memory"); goto out; }
    int rstep = b.h / dh / 4; if (rstep < 1) rstep = 1;
    for (int y = 0; y < b.h; y += rstep) {
        long pos = b.off + (long)(b.top ? y : b.h - 1 - y) * b.stride;
        if (fseek(f, pos, SEEK_SET) || fread(in, 1, b.stride, f) != (size_t)b.stride) {
            if (y == 0) { strcpy(err, "BMP file is truncated"); goto out; }
            break;
        }
        bmp_row(&b, in, row);
        sc_row(s, y, row);
    }
    r = sc_finish(s, NULL);
    if (!r) strcpy(err, "Not enough memory");
out:
    sc_free(s); free(in); free(row); fclose(f);
    return r;
}

int bmp_save(const char *path, const Rgb *img, double par, char *err)
{
    FILE *f = fopen(path, "wb");
    if (!f) { strcpy(err, "Cannot create the file"); return -1; }
    int stride = (img->w * 3 + 3) & ~3;
    uint8_t h[54] = { 'B', 'M' };
    wr32(h + 2, 54 + stride * img->h); wr32(h + 10, 54); wr32(h + 14, 40);
    wr32(h + 18, img->w); wr32(h + 22, img->h); wr16(h + 26, 1); wr16(h + 28, 24);
    wr32(h + 34, stride * img->h);
    wr32(h + 38, 2835); wr32(h + 42, (uint32_t)(2835 / (par > 0 ? par : 1) + 0.5));
    fwrite(h, 1, 54, f);
    uint8_t *row = calloc(1, stride);
    for (int y = img->h - 1; y >= 0; y--) {
        const uint8_t *p = img->p + (size_t)y * img->w * 3;
        for (int x = 0; x < img->w; x++) { row[x * 3] = p[x * 3 + 2]; row[x * 3 + 1] = p[x * 3 + 1]; row[x * 3 + 2] = p[x * 3]; }
        fwrite(row, 1, stride, f);
    }
    free(row);
    if (fclose(f)) { strcpy(err, "Write error (disk full?)"); return -1; }
    return 0;
}

/* ===================== RLE komorek ===================== */
static int rle_encode(const Cell *c, int n, uint8_t *out)
{
    int o = 0;
    for (int i = 0; i < n;) {
        int k = 1;
        while (i + k < n && k < 255 && c[i + k].ch == c[i].ch && c[i + k].at == c[i].at) k++;
        out[o++] = k; out[o++] = c[i].ch; out[o++] = c[i].at;
        i += k;
    }
    return o;
}
static int rle_decode(const uint8_t *in, int len, Cell *c, int n)
{
    int p = 0, i = 0;
    while (i < n && p + 3 <= len) {
        int k = in[p];
        if (!k) return -1;
        for (int j = 0; j < k && i < n; j++) c[i++] = (Cell){ in[p + 1], in[p + 2] };
        p += 3;
    }
    return i == n ? 0 : -1;
}

/* ===================== HPF ===================== */
Canvas *hpf_load(const char *path, char *err)
{
    FILE *f = fopen(path, "rb");
    uint8_t h[10];
    if (!f) { strcpy(err, "Cannot open the file"); return NULL; }
    if (fread(h, 1, 10, f) != 10 || memcmp(h, "HPF1", 4)) { fclose(f); strcpy(err, "Not a Hamster Photo (.hpf) file"); return NULL; }
    int w = rd16(h + 4), hh = rd16(h + 6), fl = h[8];
    if (!w || !hh || w > 1000 || hh > 1000) { fclose(f); strcpy(err, "Bad picture size"); return NULL; }
    Canvas *c = cv_new(w, hh);
    if (!c) { fclose(f); strcpy(err, "Not enough memory"); return NULL; }
    if (fl & 1) {
        fseek(f, 0, SEEK_END); long len = ftell(f) - 10; fseek(f, 10, SEEK_SET);
        uint8_t *d = malloc(len > 0 ? len : 1);
        if (!d || fread(d, 1, len, f) != (size_t)len || rle_decode(d, len, c->c, w * hh)) {
            free(d); cv_free(c); fclose(f); strcpy(err, "The .hpf file is damaged"); return NULL;
        }
        free(d);
    } else {
        if (fread(c->c, 2, (size_t)w * hh, f) != (size_t)w * hh) { cv_free(c); fclose(f); strcpy(err, "The .hpf file is truncated"); return NULL; }
    }
    fclose(f);
    return c;
}

int hpf_save(const char *path, const Canvas *c, char *err)
{
    FILE *f = fopen(path, "wb");
    if (!f) { strcpy(err, "Cannot create the file"); return -1; }
    uint8_t h[10] = { 'H', 'P', 'F', '1' };
    wr16(h + 4, c->w); wr16(h + 6, c->h); h[8] = 1;
    uint8_t *d = malloc((size_t)c->w * c->h * 3);
    int n = rle_encode(c->c, c->w * c->h, d);
    fwrite(h, 1, 10, f); fwrite(d, 1, n, f);
    free(d);
    if (fclose(f)) { strcpy(err, "Write error (disk full?)"); return -1; }
    return 0;
}

/* ===================== HVF ===================== */
HvfReader *hvf_open(const char *path, char *err)
{
    FILE *f = fopen(path, "rb");
    uint8_t h[16];
    if (!f) { strcpy(err, "Cannot open the file"); return NULL; }
    if (fread(h, 1, 16, f) != 16 || memcmp(h, "HVF1", 4)) { fclose(f); strcpy(err, "Not a Hamster Video (.hvf) file"); return NULL; }
    HvfReader *r = calloc(1, sizeof *r);
    r->f = f; r->w = rd16(h + 4); r->h = rd16(h + 6); r->deftime = rd16(h + 8); r->nframes = rd32(h + 12);
    if (!r->deftime) r->deftime = 100;
    if (!r->w || !r->h || r->w > 1000 || r->h > 1000) { fclose(f); free(r); strcpy(err, "Bad video size"); return NULL; }
    r->cv = cv_new(r->w, r->h);
    r->first = 16;
    return r;
}

int hvf_next(HvfReader *r, int *ms)
{
    uint8_t h[8];
    if (r->cur >= r->nframes) return 0;
    if (fread(h, 1, 8, r->f) != 8) return 0;
    int type = h[0], len = rd32(h + 4);
    *ms = rd16(h + 2) ? rd16(h + 2) : r->deftime;
    if (len < 0 || len > 4000000) return -1;
    if (len > r->bufsz) { free(r->buf); r->buf = malloc(len); r->bufsz = r->buf ? len : 0; if (!r->buf) return -1; }
    if (fread(r->buf, 1, len, r->f) != (size_t)len) return -1;
    int n = r->w * r->h;
    if (type == 0) {
        if (rle_decode(r->buf, len, r->cv->c, n)) return -1;
    } else if (type == 1) {
        int p = 0, i = 0;
        while (i < n) {
            if (p + 2 > len) return -1;
            int skip = r->buf[p], cnt = r->buf[p + 1];
            p += 2;
            if (!skip && !cnt) return -1;
            i += skip;
            if (i + cnt > n || p + cnt * 2 > len) return -1;
            for (int j = 0; j < cnt; j++, i++, p += 2) r->cv->c[i] = (Cell){ r->buf[p], r->buf[p + 1] };
        }
    } else return -1;
    r->cur++;
    return 1;
}
void hvf_rewind(HvfReader *r) { fseek(r->f, r->first, SEEK_SET); r->cur = 0; cv_clear(r->cv, AT(7, 0)); }
void hvf_close(HvfReader *r) { if (!r) return; fclose(r->f); cv_free(r->cv); free(r->buf); free(r); }

HvfWriter *hvf_create(const char *path, int w, int h, int deftime, char *err)
{
    FILE *f = fopen(path, "wb");
    if (!f) { strcpy(err, "Cannot create the file"); return NULL; }
    uint8_t hd[16] = { 'H', 'V', 'F', '1' };
    wr16(hd + 4, w); wr16(hd + 6, h); wr16(hd + 8, deftime);
    fwrite(hd, 1, 16, f);
    HvfWriter *wr = calloc(1, sizeof *wr);
    wr->f = f; wr->w = w; wr->h = h; wr->countpos = 12;
    return wr;
}

int hvf_add(HvfWriter *wr, const Canvas *c, int ms)
{
    int n = wr->w * wr->h;
    uint8_t *full = malloc((size_t)n * 3), *dl = NULL;
    int fl = rle_encode(c->c, n, full), dlen = -1;
    if (wr->prev) {
        dl = malloc((size_t)n * 3 + 1024);
        int i = 0; dlen = 0;
        while (i < n) {
            int skip = 0;
            while (i < n && skip < 255 && c->c[i].ch == wr->prev->c[i].ch && c->c[i].at == wr->prev->c[i].at) { i++; skip++; }
            int cnt = 0, st = i;
            while (i < n && cnt < 255 && !(c->c[i].ch == wr->prev->c[i].ch && c->c[i].at == wr->prev->c[i].at)) { i++; cnt++; }
            if (!skip && !cnt) break;
            dl[dlen++] = skip; dl[dlen++] = cnt;
            for (int j = 0; j < cnt; j++) { dl[dlen++] = c->c[st + j].ch; dl[dlen++] = c->c[st + j].at; }
        }
    }
    uint8_t h[8] = { 0 };
    int use_d = dl && dlen >= 0 && dlen < fl;
    h[0] = use_d ? 1 : 0; wr16(h + 2, ms); wr32(h + 4, use_d ? dlen : fl);
    fwrite(h, 1, 8, wr->f);
    fwrite(use_d ? dl : full, 1, use_d ? dlen : fl, wr->f);
    free(full); free(dl);
    if (!wr->prev) wr->prev = cv_dup(c); else cv_copy(wr->prev, c);
    wr->n++;
    return ferror(wr->f) ? -1 : 0;
}

int hvf_finish(HvfWriter *wr, char *err)
{
    uint8_t b[4];
    wr32(b, wr->n);
    fseek(wr->f, wr->countpos, SEEK_SET);
    fwrite(b, 1, 4, wr->f);
    int bad = ferror(wr->f);
    if (fclose(wr->f)) bad = 1;
    cv_free(wr->prev); free(wr);
    if (bad) { strcpy(err, "Write error (disk full?)"); return -1; }
    return 0;
}
