/* Terminal: tryb surowy, mysz xterm (1000), bufor ekranu z wysylaniem tylko zmian.
 * Znaki wysylane sa w trybie "ESC ( U" (prosto do czcionki CP437), wiec dziala
 * w twterm i na zwyklej konsoli Linuksa. Tlo: tylko 8 kolorow (0-7). */
#include "hm.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <termios.h>
#include <signal.h>
#include <poll.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <fcntl.h>

int T_W = 80, T_H = 25;
int T_UTF8;
static int T_IN = 0, T_OUT = 1;   /* /dev/tty, gdy stdin/stdout sa przekierowane (np. --pick) */

int utf8_put(char *o, unsigned c)
{
    if (c < 0x80) { o[0] = c; return 1; }
    if (c < 0x800) { o[0] = 0xC0 | c >> 6; o[1] = 0x80 | (c & 63); return 2; }
    o[0] = 0xE0 | c >> 12; o[1] = 0x80 | ((c >> 6) & 63); o[2] = 0x80 | (c & 63); return 3;
}
int M_B, M_X, M_Y, M_REL;
static struct termios t_orig;
static int t_on, t_full = 1, t_cx = -1, t_cy = -1;
static Cell *scr, *old;
static volatile sig_atomic_t t_winch;
static char ob[32768];
static int ol;
static uint8_t ibuf[64];
static int ilen;

static void o_flush(void)
{
    int p = 0;
    while (p < ol) { int n = write(T_OUT, ob + p, ol - p); if (n <= 0) break; p += n; }
    ol = 0;
}
static void o_put(const char *s, int n)
{
    if (ol + n > (int)sizeof ob) o_flush();
    memcpy(ob + ol, s, n); ol += n;
}
static void o_str(const char *s) { o_put(s, strlen(s)); }

static void on_winch(int s) { (void)s; t_winch = 1; }

void t_size(void)
{
    struct winsize ws;
    int w = 80, h = 25;
    if (ioctl(T_OUT, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) { w = ws.ws_col; h = ws.ws_row; }
    if (w > 255) w = 255;
    if (h > 255) h = 255;
    if (!scr || w != T_W || h != T_H) {
        T_W = w; T_H = h;
        free(scr); free(old);
        scr = calloc(w * h, sizeof(Cell));
        old = calloc(w * h, sizeof(Cell));
        for (int i = 0; i < w * h; i++) scr[i] = (Cell){ ' ', AT(7, 0) };
    }
    t_full = 1;
}

void t_init(void)
{
    struct termios t;
    if (!isatty(0) || !isatty(1)) {
        int fd = open("/dev/tty", O_RDWR);
        if (fd >= 0) { if (!isatty(0)) T_IN = fd; if (!isatty(1)) T_OUT = fd; }
    }
    /* w twinie (twterm) znaki CP437 idą wprost do czcionki; poza nim konsola/terminal uzywa UTF-8 */
    T_UTF8 = getenv("TWDISPLAY") == NULL;
    if (getenv("HAMSTER_RAW")) T_UTF8 = 0;
    if (tcgetattr(T_IN, &t_orig) == 0) {
        t = t_orig;
        t.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
        t.c_oflag &= ~OPOST;
        t.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
        t.c_cflag |= CS8;
        t.c_cc[VMIN] = 1; t.c_cc[VTIME] = 0;
        tcsetattr(T_IN, TCSANOW, &t);
    }
    signal(SIGWINCH, on_winch);
    t_on = 1;
    t_size();
    o_str(T_UTF8 ? "\033[?25l\033[?1000h\033[0m\033[2J" : "\033(U\033[?25l\033[?1000h\033[0m\033[2J");
    o_flush();
}

void t_end(void)
{
    if (!t_on) return;
    o_str(T_UTF8 ? "\033[?1000l\033[0m\033[2J\033[H\033[?25h" : "\033[?1000l\033[0m\033(K\033[2J\033[H\033[?25h");
    o_flush();
    tcsetattr(T_IN, TCSANOW, &t_orig);
    t_on = 0;
}

void t_redraw(void) { t_full = 1; }

void t_put(int x, int y, uint8_t ch, uint8_t at)
{
    if (x < 0 || y < 0 || x >= T_W || y >= T_H) return;
    scr[y * T_W + x] = (Cell){ ch, at };
}
void t_text(int x, int y, const char *s, uint8_t at)
{
    for (; *s; s++, x++) t_put(x, y, (uint8_t)*s, at);
}
void t_textf(int x, int y, uint8_t at, const char *fmt, ...)
{
    char b[512];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    t_text(x, y, b, at);
}
void t_fill(int x, int y, int w, int h, uint8_t ch, uint8_t at)
{
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) t_put(x + i, y + j, ch, at);
}
void t_canvas(const Canvas *c, int sx, int sy, int x, int y, int w, int h)
{
    for (int j = 0; j < h; j++) {
        if (sy + j < 0 || sy + j >= c->h) continue;
        for (int i = 0; i < w; i++) {
            if (sx + i < 0 || sx + i >= c->w) continue;
            Cell k = c->c[(sy + j) * c->w + sx + i];
            t_put(x + i, y + j, k.ch, k.at);
        }
    }
}
void t_cursor(int x, int y) { t_cx = x; t_cy = y; }

/* znaki, ktorych nie da sie bezpiecznie wyslac do terminala */
static uint8_t safe_ch(uint8_t c)
{
    switch (c) {
    case 0: case 7: case 8: case 9: case 10: case 11: case 12: case 13: case 14: case 15:
    case 24: case 26: case 27: case 127: case 0x9b: return ' ';
    }
    return c;
}

static const char ANSI[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };

void t_flush(void)
{
    char b[32];
    int cx = -1, cy = -1, ca = -1;
    if (t_full) { o_str(T_UTF8 ? "\033[0m\033[2J" : "\033[0m\033(U\033[2J"); }
    for (int y = 0; y < T_H; y++) {
        for (int x = 0; x < T_W; x++) {
            Cell k = scr[y * T_W + x];
            Cell *o = &old[y * T_W + x];
            if (!t_full && o->ch == k.ch && o->at == k.at) continue;
            *o = k;
            if (cx != x || cy != y) { o_put(b, sprintf(b, "\033[%d;%dH", y + 1, x + 1)); }
            if (k.at != ca) {
                int f = FG(k.at), g = BG(k.at) & 7;
                o_put(b, sprintf(b, f >= 8 ? "\033[0;1;%d;%dm" : "\033[0;%d;%dm", 30 + ANSI[f & 7], 40 + ANSI[g]));
                ca = k.at;
            }
            if (T_UTF8) { char u[4]; o_put(u, utf8_put(u, k.ch ? CP437_UNI[k.ch] : ' ')); }
            else { uint8_t c = safe_ch(k.ch); o_put((char *)&c, 1); }
            cx = x + 1; cy = y;
            if (cx >= T_W) cx = -1;
        }
    }
    t_full = 0;
    if (t_cx >= 0 && t_cy >= 0) o_put(b, sprintf(b, "\033[%d;%dH\033[?25h", t_cy + 1, t_cx + 1));
    else o_str("\033[?25l");
    o_flush();
}

/* ---------- klawiatura i mysz ---------- */
static int rd(int ms)
{
    if (ilen > 0) { int c = ibuf[0]; memmove(ibuf, ibuf + 1, --ilen); return c; }
    struct pollfd p = { T_IN, POLLIN, 0 };
    int r = poll(&p, 1, ms);
    if (r <= 0) return -1;
    int n = read(T_IN, ibuf, sizeof ibuf);
    if (n <= 0) return -1;
    ilen = n;
    return rd(0);
}

int t_key(int timeout_ms)
{
    if (t_winch) { t_winch = 0; t_size(); return K_RESIZE; }
    int c = rd(timeout_ms);
    if (c < 0) { if (t_winch) { t_winch = 0; t_size(); return K_RESIZE; } return 0; }
    if (c == 27) {
        int d = rd(60);
        if (d < 0) return K_ESC;
        if (d == 'O') {
            int e = rd(60);
            switch (e) { case 'P': return K_F1; case 'Q': return K_F2; case 'R': return K_F3; case 'S': return K_F4;
                         case 'A': return K_UP; case 'B': return K_DOWN; case 'C': return K_RIGHT; case 'D': return K_LEFT;
                         case 'H': return K_HOME; case 'F': return K_END; }
            return 0;
        }
        if (d != '[') return K_ESC;
        int e = rd(60);
        switch (e) {
        case 'A': return K_UP; case 'B': return K_DOWN; case 'C': return K_RIGHT; case 'D': return K_LEFT;
        case 'H': return K_HOME; case 'F': return K_END; case 'Z': return K_BTAB;
        case 'M': {
            int b = rd(60) - 32, x = rd(60) - 33, y = rd(60) - 33;
            M_REL = (b & 3) == 3;
            M_B = (b & 64) ? 4 + (b & 1) : (b & 3);
            M_X = x; M_Y = y;
            return K_MOUSE;
        }
        case '[': {   /* F1-F5 konsoli Linuksa */
            int f = rd(60);
            if (f >= 'A' && f <= 'E') return K_F1 + f - 'A';
            return 0;
        }
        }
        if (e >= '0' && e <= '9') {
            int n = e - '0', f;
            while ((f = rd(60)) >= '0' && f <= '9') n = n * 10 + f - '0';
            if (f != '~') return 0;
            switch (n) {
            case 1: case 7: return K_HOME; case 4: case 8: return K_END;
            case 2: return K_INS; case 3: return K_DEL; case 5: return K_PGUP; case 6: return K_PGDN;
            case 11: return K_F1; case 12: return K_F2; case 13: return K_F3; case 14: return K_F4; case 15: return K_F5;
            case 17: return K_F6; case 18: return K_F7; case 19: return K_F8; case 20: return K_F9; case 21: return K_F10;
            }
            return 0;
        }
        return 0;
    }
    if (c == 127 || c == 8) return K_BS;
    if (c == 13 || c == 10) return K_ENTER;
    if (c == 9) return K_TAB;
    return c;
}

/* ---------- male okna ---------- */
static void box(int x, int y, int w, int h, const char *title)
{
    t_fill(x, y, w, h, ' ', UI_BOX);
    for (int i = 1; i < w - 1; i++) { t_put(x + i, y, 0xC4, UI_BOX); t_put(x + i, y + h - 1, 0xC4, UI_BOX); }
    for (int j = 1; j < h - 1; j++) { t_put(x, y + j, 0xB3, UI_BOX); t_put(x + w - 1, y + j, 0xB3, UI_BOX); }
    t_put(x, y, 0xDA, UI_BOX); t_put(x + w - 1, y, 0xBF, UI_BOX);
    t_put(x, y + h - 1, 0xC0, UI_BOX); t_put(x + w - 1, y + h - 1, 0xD9, UI_BOX);
    if (title && *title) t_textf(x + 2, y, AT(15, 7), " %s ", title);
}

int ui_input(const char *prompt, char *buf, int max)
{
    int len = strlen(buf), y = T_H - 1;
    for (;;) {
        t_fill(0, y, T_W, 1, ' ', UI_BAR);
        t_text(0, y, prompt, UI_KEY);
        int px = strlen(prompt), room = T_W - px - 1, off = len > room ? len - room : 0;
        t_text(px, y, buf + off, AT(15, 1));
        t_fill(px + len - off, y, room - (len - off) + 1, 1, ' ', AT(15, 1));
        t_cursor(px + len - off, y);
        t_flush();
        int k = t_key(-1);
        if (k == K_ENTER) { t_cursor(-1, -1); return 1; }
        if (k == K_ESC) { t_cursor(-1, -1); return 0; }
        if (k == K_BS) { if (len) buf[--len] = 0; }
        else if (k == K_CTRL('u')) { len = 0; buf[0] = 0; }
        else if (k >= 32 && k < 256 && len < max - 1) { buf[len++] = k; buf[len] = 0; }
    }
}

int ui_ask(const char *msg, const char *keys)
{
    int y = T_H - 1;
    t_fill(0, y, T_W, 1, ' ', UI_BAR);
    t_text(0, y, msg, AT(15, 4));
    t_flush();
    for (;;) {
        int k = t_key(-1);
        if (k == K_ESC) return 0;
        if (k == K_ENTER && strchr(keys, '\r')) return '\r';
        if (k > 0 && k < 256) {
            int l = (k >= 'A' && k <= 'Z') ? k + 32 : k;
            if (strchr(keys, l)) return l;
        }
    }
}

void ui_msg(const char *title, const char *msg)
{
    int lines = 1, wmax = 0, cur = 0;
    for (const char *p = msg; *p; p++) { if (*p == '\n') { lines++; if (cur > wmax) wmax = cur; cur = 0; } else cur++; }
    if (cur > wmax) wmax = cur;
    int w = wmax + 4; if (w < 30) w = 30; if (w > T_W) w = T_W;
    int h = lines + 4; if (h > T_H) h = T_H;
    int x = (T_W - w) / 2, y = (T_H - h) / 2;
    box(x, y, w, h, title);
    int ly = y + 1; const char *s = msg;
    while (*s && ly < y + h - 2) {
        const char *e = strchr(s, '\n'); int n = e ? e - s : (int)strlen(s);
        char line[256]; if (n > w - 4) n = w - 4; if (n > 255) n = 255;
        memcpy(line, s, n); line[n] = 0;
        t_text(x + 2, ly++, line, UI_BOX);
        if (!e) break; s = e + 1;
    }
    t_text(x + w - 8, y + h - 2, "[ OK ]", UI_SEL);
    t_flush();
    for (;;) { int k = t_key(-1); if (k == K_ENTER || k == K_ESC || k == ' ' || (k == K_MOUSE && !M_REL)) break; }
    t_redraw();
}

/* ---------- przegladarka plikow ---------- */
typedef struct { char name[256]; int dir; } Ent;
static int ent_cmp(const void *a, const void *b)
{
    const Ent *x = a, *y = b;
    if (x->dir != y->dir) return y->dir - x->dir;
    return strcmp(x->name, y->name);
}
static int ext_ok(const char *name, const char *exts)
{
    const char *e = file_ext(name);
    if (!*e) return 0;
    char pat[16]; snprintf(pat, sizeof pat, " %s ", e);
    char all[128]; snprintf(all, sizeof all, " %s ", exts);
    return strstr(all, pat) != NULL;
}

int ui_pick_file(const char *title, const char *exts, char *out, int max)
{
    char cwd[1024];
    if (!getcwd(cwd, sizeof cwd)) strcpy(cwd, "/");
    int sel = 0, top = 0;
    for (;;) {
        DIR *d = opendir(cwd);
        Ent *e = NULL; int n = 0, cap = 0;
        if (d) {
            struct dirent *de;
            while ((de = readdir(d))) {
                if (!strcmp(de->d_name, ".")) continue;
                if (de->d_name[0] == '.' && strcmp(de->d_name, "..")) continue;
                char p[1300]; struct stat st;
                snprintf(p, sizeof p, "%s/%s", cwd, de->d_name);
                if (stat(p, &st)) continue;
                int dir = S_ISDIR(st.st_mode);
                if (!dir && !ext_ok(de->d_name, exts)) continue;
                if (n == cap) { cap = cap ? cap * 2 : 64; e = realloc(e, cap * sizeof(Ent)); }
                snprintf(e[n].name, sizeof e[n].name, "%s", de->d_name); e[n].dir = dir; n++;
            }
            closedir(d);
        }
        if (n) qsort(e, n, sizeof(Ent), ent_cmp);
        if (sel >= n) sel = n - 1;
        if (sel < 0) sel = 0;
        int done = 0, w = T_W > 64 ? 60 : T_W - 4, h = T_H - 4, x = (T_W - w) / 2, y = 2, lh = h - 4;
        if (lh < 1) lh = 1;
        while (!done) {
            if (sel < top) top = sel;
            if (sel >= top + lh) top = sel - lh + 1;
            box(x, y, w, h, title);
            char cw[256]; int cl = strlen(cwd);
            snprintf(cw, sizeof cw, "%s", cl > w - 4 ? cwd + cl - (w - 4) : cwd);
            t_text(x + 2, y + 1, cw, AT(1, 7));
            for (int i = 0; i < lh; i++) {
                int k = top + i;
                t_fill(x + 1, y + 2 + i, w - 2, 1, ' ', k == sel ? UI_SEL : UI_BOX);
                if (k < n) {
                    char nm[256]; snprintf(nm, sizeof nm, e[k].dir ? "[%s]" : " %s", e[k].name);
                    nm[w - 4 < 255 ? w - 4 : 255] = 0;
                    t_text(x + 2, y + 2 + i, nm, k == sel ? UI_SEL : (e[k].dir ? AT(1, 7) : UI_BOX));
                }
            }
            t_text(x + 2, y + h - 2, "Enter open  Esc cancel  Tab type a name", AT(8, 7));
            t_flush();
            int k = t_key(-1);
            switch (k) {
            case K_UP: sel--; if (sel < 0) sel = 0; break;
            case K_DOWN: if (sel < n - 1) sel++; break;
            case K_PGUP: sel -= lh; if (sel < 0) sel = 0; break;
            case K_PGDN: sel += lh; if (sel > n - 1) sel = n - 1; break;
            case K_HOME: sel = 0; break;
            case K_END: sel = n - 1; break;
            case K_ESC: free(e); t_redraw(); return 0;
            case K_TAB: {
                char b[1024] = "";
                free(e); t_redraw();
                if (!ui_input("File name: ", b, sizeof b) || !*b) return 0;
                if (b[0] == '/') snprintf(out, max, "%s", b); else snprintf(out, max, "%s/%s", cwd, b);
                return 1;
            }
            case K_MOUSE:
                if (M_REL || M_B != 0) break;
                if (M_Y >= y + 2 && M_Y < y + 2 + lh && M_X > x && M_X < x + w - 1) {
                    int k2 = top + M_Y - y - 2;
                    if (k2 < n) { if (k2 == sel) goto open; sel = k2; }
                }
                if (M_B == 4) { sel -= 3; if (sel < 0) sel = 0; }
                if (M_B == 5) { sel += 3; if (sel > n - 1) sel = n - 1; }
                break;
            case K_ENTER:
            open:
                if (n == 0) break;
                if (e[sel].dir) {
                    if (!strcmp(e[sel].name, "..")) { char *s = strrchr(cwd, '/'); if (s && s != cwd) *s = 0; else strcpy(cwd, "/"); }
                    else { int l = strlen(cwd); snprintf(cwd + l, sizeof cwd - l, "%s%s", l > 1 ? "/" : "", e[sel].name); }
                    sel = 0; top = 0; done = 1;
                } else {
                    snprintf(out, max, "%s%s%s", cwd, strlen(cwd) > 1 ? "/" : "", e[sel].name);
                    free(e); t_redraw(); return 1;
                }
                break;
            }
        }
        free(e);
    }
}
