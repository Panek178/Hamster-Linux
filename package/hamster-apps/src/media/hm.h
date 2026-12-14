/* Hamster Media / Draw / Film Maker - wspolne definicje */
#ifndef HM_H
#define HM_H
#include <stdint.h>
#include <stdio.h>

/* ---------- komorka ekranu: znak CP437 + atrybut VGA (tlo<<4 | tekst) ---------- */
typedef struct { uint8_t ch, at; } Cell;
#define AT(fg, bg) ((uint8_t)(((bg) << 4) | ((fg) & 15)))
#define FG(a) ((a) & 15)
#define BG(a) (((a) >> 4) & 15)

#define CH_UPPER 0xDF   /* polowa gorna  - kolor tekstu = gora, tlo = dol */
#define CH_LOWER 0xDC   /* polowa dolna */
#define CH_FULL  0xDB

/* ---------- plotno z komorek ---------- */
typedef struct { int w, h; Cell *c; } Canvas;
Canvas *cv_new(int w, int h);
Canvas *cv_dup(const Canvas *s);
void cv_copy(Canvas *d, const Canvas *s);
void cv_free(Canvas *c);
void cv_clear(Canvas *c, uint8_t at);
/* piksele (polowki komorek): w x 2h */
int  cv_getpx(const Canvas *c, int x, int y);
void cv_setpx(Canvas *c, int x, int y, int col);
void cell_halves(Cell c, int *top, int *bot);
Cell cell_from_halves(int top, int bot);

/* ---------- paleta i obraz RGB ---------- */
extern const uint8_t VGA_RGB[16][3];
typedef struct { int w, h; uint8_t *p; } Rgb;     /* 3 bajty na piksel */
Rgb *rgb_new(int w, int h);
void rgb_free(Rgb *r);
enum { DITHER_NONE, DITHER_ORDERED, DITHER_FS };
/* RGB (w x 2h pikseli) -> plotno w x h z kolorowymi kratkami (polbloki) */
void rgb_to_canvas(const Rgb *src, Canvas *dst, int dither);
/* plotno -> RGB: scale 1 = 1 piksel na polowke komorki, scale 8 = komorka 8x16 z czcionka */
Rgb *canvas_to_rgb(const Canvas *c, int scale);

/* zmniejszanie "w locie" (srednia z obszaru) */
typedef struct { int sw, sh, dw, dh; uint32_t *acc; uint16_t *cnt; } Scaler;
Scaler *sc_new(int sw, int sh, int dw, int dh);
void sc_row(Scaler *s, int y, const uint8_t *rgbrow);
Rgb *sc_finish(Scaler *s, Rgb *reuse);
void sc_free(Scaler *s);
void sc_reset(Scaler *s);

/* proporcje: wysokosc polowki komorki / szerokosc kolumny na fizycznym ekranie */
double screen_par(void);
int screen_rows(void);
/* rozmiar docelowy (w kratkach-pikselach) dla obrazu sw x sh o proporcji piksela spar */
void fit_size(int sw, int sh, double spar, int maxw, int maxh, int fill, int *dw, int *dh);

/* ---------- czcionka CP437 8x16 (z dysku) ---------- */
const uint8_t *font_glyph(int ch);   /* 16 bajtow */

/* ---------- pliki ---------- */
const char *file_ext(const char *path);   /* "bmp", "hpf"... malymi literami */
/* BMP */
int bmp_info(const char *path, int *w, int *h, double *par, char *err);
Rgb *bmp_load_fit(const char *path, int maxw, int maxh, int fill, char *err);  /* juz zmniejszony */
int bmp_save(const char *path, const Rgb *img, double par, char *err);
/* HPF - Hamster Photo Format */
Canvas *hpf_load(const char *path, char *err);
int hpf_save(const char *path, const Canvas *c, char *err);
/* HVF - Hamster Video Format */
typedef struct {
    FILE *f; int w, h, deftime, nframes, cur; long first;
    Canvas *cv;  /* aktualna klatka */
    uint8_t *buf; int bufsz;
} HvfReader;
HvfReader *hvf_open(const char *path, char *err);
int hvf_next(HvfReader *r, int *ms);      /* 1 = jest klatka, 0 = koniec, -1 blad */
void hvf_rewind(HvfReader *r);
void hvf_close(HvfReader *r);
typedef struct { FILE *f; int w, h, n; Canvas *prev; long countpos; } HvfWriter;
HvfWriter *hvf_create(const char *path, int w, int h, int deftime, char *err);
int hvf_add(HvfWriter *wr, const Canvas *c, int ms);
int hvf_finish(HvfWriter *wr, char *err);

/* ---------- wideo MP4 (FFmpeg) ---------- */
int video_available(void);
typedef struct Video Video;
Video *video_open(const char *path, char *err);
void video_size(Video *v, int *w, int *h, double *par, double *fps, double *dur);
/* dekoduje nastepna klatke i zmniejsza do dw x dh; zwraca 1, 0 = koniec, -1 blad */
int video_next(Video *v, int dw, int dh, Rgb **out, double *pts, int fast);
int video_seek(Video *v, double t);
void video_close(Video *v);
typedef struct VEnc VEnc;
VEnc *venc_open(const char *path, int w, int h, char *err);
int venc_frame(VEnc *e, const Rgb *img, int64_t ms);
int venc_close(VEnc *e, int64_t endms, char *err);

/* ---------- terminal ---------- */
extern const uint16_t CP437_UNI[256];
extern int T_UTF8;             /* 1 = wysylaj UTF-8 (zwykla konsola, ssh), 0 = surowe CP437 (twterm) */
int utf8_put(char *out, unsigned cp);
enum {
    K_UP = 0x100, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_END, K_PGUP, K_PGDN, K_INS, K_DEL,
    K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10,
    K_ESC, K_MOUSE, K_RESIZE, K_BS, K_ENTER, K_TAB, K_BTAB
};
#define K_CTRL(c) ((c) & 0x1f)
extern int T_W, T_H;            /* rozmiar okna */
extern int M_B, M_X, M_Y, M_REL; /* mysz: przycisk 0 lewy 1 srodkowy 2 prawy, 4/5 kolko; REL = puszczenie */
void t_init(void);
void t_end(void);
void t_size(void);
int  t_key(int timeout_ms);      /* 0 = brak klawisza */
void t_put(int x, int y, uint8_t ch, uint8_t at);
void t_text(int x, int y, const char *s, uint8_t at);
void t_fill(int x, int y, int w, int h, uint8_t ch, uint8_t at);
void t_textf(int x, int y, uint8_t at, const char *fmt, ...);
void t_canvas(const Canvas *c, int sx, int sy, int x, int y, int w, int h);
void t_flush(void);
void t_redraw(void);              /* przy nastepnym flush narysuj wszystko */
void t_cursor(int x, int y);      /* -1 = ukryj */
/* proste okna dialogowe w ostatniej linii / na srodku */
int  ui_input(const char *prompt, char *buf, int max);  /* 1 = OK */
int  ui_ask(const char *msg, const char *keys);          /* zwraca wcisniety klawisz z keys lub 0 (Esc) */
void ui_msg(const char *title, const char *msg);
int  ui_pick_file(const char *title, const char *exts, char *out, int max); /* przegladarka plikow */
#define UI_BAR  AT(0, 7)
#define UI_KEY  AT(4, 7)
#define UI_SEL  AT(15, 2)
#define UI_BOX  AT(0, 7)
#define UI_ERR  AT(15, 4)

/* ---------- programy ---------- */
int media_main(int argc, char **argv);
int draw_main(int argc, char **argv);
int hfm_main(int argc, char **argv);
int cli_main(int argc, char **argv);   /* --render, --ansi, --pattern, --pick */
/* edytor wspolny dla Draw i Film Makera */
typedef struct {
    const char *title;     /* np. "Draw" albo "Film Maker - frame 3/10" */
    char *path;            /* NULL w trybie filmu */
    const Canvas *onion;   /* poprzednia klatka (podglad) */
    int film;              /* 1 = Esc konczy edycje klatki */
    int dirty;
} EdCtx;
int editor(Canvas **cv, EdCtx *ctx);   /* zwraca 0 */
Canvas *load_picture(const char *path, int maxw, int maxh, char *err);
int save_picture(const char *path, const Canvas *c, char *err);

#endif
