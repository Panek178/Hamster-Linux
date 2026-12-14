/* Draw - rysowanie obrazkow z kolorowych kratek (.hpf, .bmp) i edytor klatek
 * dla Hamster Film Makera. Piksel = polowka komorki tekstowej (gora/dol). */
#include "hm.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { T_PEN, T_LINE, T_BOX, T_SOLID, T_FILL, T_TEXT, T_PICK, T_COUNT };
static const char *TNAME[T_COUNT] = { "Pen", "Line", "Box", "Solid", "Fill", "Text", "Pick" };
static const char TKEY[T_COUNT] = { 'p', 'l', 'b', 's', 'f', 't', 'i' };

#define UNDO_MAX 12
typedef struct {
    Canvas *cv;
    int tool, fg, bg, cx, cy, vx, vy, mark, mx, my, pendown, onion, tx0;
    Canvas *undo[UNDO_MAX]; int nundo;
    int tbx[T_COUNT], palx;   /* pozycje na pasku */
    char msg[160];
} Ed;

static int dark(int c) { return c < 8 ? c : (c == 8 ? 0 : c - 8); }

static void push_undo(Ed *e)
{
    if (e->nundo == UNDO_MAX) { cv_free(e->undo[0]); memmove(e->undo, e->undo + 1, sizeof(Canvas *) * (UNDO_MAX - 1)); e->nundo--; }
    e->undo[e->nundo++] = cv_dup(e->cv);
}
static void pop_undo(Ed *e)
{
    if (!e->nundo) { strcpy(e->msg, "Nothing to undo"); return; }
    Canvas *u = e->undo[--e->nundo];
    if (u->w == e->cv->w && u->h == e->cv->h) cv_copy(e->cv, u);
    cv_free(u);
}
static void clear_undo(Ed *e) { while (e->nundo) cv_free(e->undo[--e->nundo]); }

/* ---------- operacje na pikselach (bh = wysokosc pedzla: 1 klawiatura, 2 mysz) ---------- */
static void plot(Ed *e, int x, int y, int c, int bh)
{
    cv_setpx(e->cv, x, y, c);
    if (bh > 1) cv_setpx(e->cv, x, y + 1, c);
}
static void line(Ed *e, int x0, int y0, int x1, int y1, int c, int bh)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, er = dx + dy;
    for (;;) {
        plot(e, x0, y0, c, bh);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * er;
        if (e2 >= dy) { er += dy; x0 += sx; }
        if (e2 <= dx) { er += dx; y0 += sy; }
    }
}
static void box(Ed *e, int x0, int y0, int x1, int y1, int c, int solid, int bh)
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    y1 += bh - 1;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (solid || y == y0 || y == y1 || x == x0 || x == x1) cv_setpx(e->cv, x, y, c);
}
static void fill(Ed *e, int x, int y, int c)
{
    int w = e->cv->w, h = e->cv->h * 2, old = cv_getpx(e->cv, x, y);
    if (old < 0 || old == c) return;
    int *st = malloc(sizeof(int) * (w * h + 4)), n = 0;
    if (!st) return;
    st[n++] = y * w + x;
    while (n) {
        int p = st[--n], px = p % w, py = p / w;
        if (cv_getpx(e->cv, px, py) != old) continue;
        /* cala linia w lewo i w prawo */
        int l = px, r = px;
        while (l > 0 && cv_getpx(e->cv, l - 1, py) == old) l--;
        while (r < w - 1 && cv_getpx(e->cv, r + 1, py) == old) r++;
        for (int i = l; i <= r; i++) {
            cv_setpx(e->cv, i, py, c);
            if (py > 0 && cv_getpx(e->cv, i, py - 1) == old && n < w * h) st[n++] = (py - 1) * w + i;
            if (py < h - 1 && cv_getpx(e->cv, i, py + 1) == old && n < w * h) st[n++] = (py + 1) * w + i;
        }
    }
    free(st);
}

/* ---------- rysowanie ekranu ---------- */
static void view_geom(Ed *e, int *x0, int *y0, int *vw, int *vh)
{
    *vw = T_W; *vh = T_H - 2;
    if (e->vx > e->cv->w - *vw) e->vx = e->cv->w - *vw;
    if (e->vy > e->cv->h - *vh) e->vy = e->cv->h - *vh;
    if (e->vx < 0) e->vx = 0;
    if (e->vy < 0) e->vy = 0;
    *x0 = e->cv->w < *vw ? (*vw - e->cv->w) / 2 : 0;
    *y0 = 1 + (e->cv->h < *vh ? (*vh - e->cv->h) / 2 : 0);
}

static void draw_screen(Ed *e, EdCtx *ctx)
{
    int x0, y0, vw, vh;
    view_geom(e, &x0, &y0, &vw, &vh);
    /* pasek narzedzi */
    t_fill(0, 0, T_W, 1, ' ', UI_BAR);
    int x = 0;
    for (int i = 0; i < T_COUNT; i++) {
        e->tbx[i] = x;
        t_textf(x, 0, i == e->tool ? UI_SEL : UI_BAR, " %s ", TNAME[i]);
        t_put(x + 1, 0, TNAME[i][0], i == e->tool ? AT(14, 2) : UI_KEY);
        x += strlen(TNAME[i]) + 2;
    }
    x++;
    e->palx = x;
    if (x + 32 + 8 <= T_W) {
        for (int c = 0; c < 16; c++) { t_put(x + c * 2, 0, CH_FULL, AT(c, 7)); t_put(x + c * 2 + 1, 0, CH_FULL, AT(c, 7)); }
        x += 33;
    } else {
        for (int c = 0; c < 16; c++) t_put(x + c, 0, CH_FULL, AT(c, 7));
        x += 17;
    }
    t_put(x, 0, CH_FULL, AT(e->fg, 7)); t_put(x + 1, 0, CH_FULL, AT(e->fg, 7));
    t_put(x + 2, 0, CH_FULL, AT(e->bg, 7)); t_put(x + 3, 0, CH_FULL, AT(e->bg, 7));
    /* tlo poza plotnem */
    t_fill(0, 1, T_W, T_H - 2, 0xB0, AT(8, 0));
    int dw = e->cv->w < vw ? e->cv->w : vw, dh = e->cv->h < vh ? e->cv->h : vh;
    for (int j = 0; j < dh; j++)
        for (int i = 0; i < dw; i++) {
            int cx = e->vx + i, cy = e->vy + j;
            Cell k = e->cv->c[cy * e->cv->w + cx];
            if (e->onion && ctx->onion && k.ch == ' ' && BG(k.at) == 0 && ctx->onion->w == e->cv->w && ctx->onion->h == e->cv->h) {
                Cell o = ctx->onion->c[cy * e->cv->w + cx];
                int t, b; cell_halves(o, &t, &b);
                if ((o.ch != ' ' && o.ch != CH_UPPER && o.ch != CH_LOWER && o.ch != CH_FULL) || t || b) k = (Cell){ 0xB0, AT(8, 0) };
            }
            /* znacznik kursora (piksel) i poczatku linii */
            if (e->tool != T_TEXT) {
                int t, b; cell_halves(k, &t, &b);
                int hit = 0;
                if (cx == e->cx && cy == e->cy / 2) { int c = (e->cy & 1) ? b : t; c = (c >= 7 && c != 8) ? 0 : 15; if (e->cy & 1) b = c; else t = c; hit = 1; }
                if (e->mark && cx == e->mx && cy == e->my / 2) { int c = 14; if (e->my & 1) b = c; else t = c; hit = 1; }
                if (hit) k = cell_from_halves(t, b);
            }
            t_put(x0 + i, y0 + j, k.ch, k.at);
        }
    /* pasek stanu */
    t_fill(0, T_H - 1, T_W, 1, ' ', UI_BAR);
    if (e->msg[0]) { t_text(0, T_H - 1, e->msg, AT(15, 4)); e->msg[0] = 0; }
    else {
        const char *nm = ctx->path && ctx->path[0] ? strrchr(ctx->path, '/') : NULL;
        nm = nm ? nm + 1 : (ctx->path && ctx->path[0] ? ctx->path : "untitled");
        char hint[96];
        if (e->tool == T_TEXT) snprintf(hint, sizeof hint, "type text  F2 symbols  Esc stop typing");
        else if (e->tool == T_LINE || e->tool == T_BOX || e->tool == T_SOLID)
            snprintf(hint, sizeof hint, e->mark ? "Space: finish here" : "Space: start here (or drag with mouse)");
        else snprintf(hint, sizeof hint, "%s", e->pendown ? "PEN DOWN (Enter lifts)" : "Space paint, Enter pen down");
        const char *r = ctx->film ? "F1 help  Esc back " : "F1 help  ^S save  ^O open  q quit ";
        char l[300];
        snprintf(l, sizeof l, " %s%s  %d,%d  %s", ctx->film ? ctx->title : nm, (!ctx->film && ctx->dirty) ? "*" : "", e->cx, e->cy, hint);
        int room = T_W - (int)strlen(r) - 1;
        if (room < 0) room = 0;
        if (room < (int)sizeof l) l[room] = 0;
        t_text(0, T_H - 1, l, UI_BAR);
        t_text(T_W - strlen(r), T_H - 1, r, UI_KEY);
    }
    if (e->tool == T_TEXT) {
        int sx = x0 + e->cx - e->vx, sy = y0 + e->cy / 2 - e->vy;
        t_cursor(sx, sy);
    } else t_cursor(-1, -1);
    t_flush();
}

static void ensure_visible(Ed *e)
{
    int vw = T_W, vh = T_H - 2, cy = e->cy / 2;
    if (e->cx < e->vx) e->vx = e->cx;
    if (e->cx >= e->vx + vw) e->vx = e->cx - vw + 1;
    if (cy < e->vy) e->vy = cy;
    if (cy >= e->vy + vh) e->vy = cy - vh + 1;
}

static int pick_char(void)
{
    int sel = 'A';
    int w = 36, h = 20, x = (T_W - w) / 2, y = (T_H - h) / 2;
    if (y < 0) y = 0;
    for (;;) {
        t_fill(x, y, w, h, ' ', UI_BOX);
        t_text(x + 2, y, " Symbols - Enter insert ", AT(15, 7));
        for (int c = 0; c < 256; c++) {
            int cx = x + 2 + (c % 16) * 2, cy = y + 2 + c / 16;
            t_put(cx, cy, c, c == sel ? UI_SEL : UI_BOX);
        }
        t_textf(x + 2, y + h - 1, AT(1, 7), " code %3d  arrows/mouse  Esc ", sel);
        t_flush();
        int k = t_key(-1);
        switch (k) {
        case K_LEFT: sel = (sel + 255) % 256; break;
        case K_RIGHT: sel = (sel + 1) % 256; break;
        case K_UP: sel = (sel + 240) % 256; break;
        case K_DOWN: sel = (sel + 16) % 256; break;
        case K_ENTER: case ' ': t_redraw(); return sel;
        case K_ESC: t_redraw(); return -1;
        case K_MOUSE:
            if (M_REL || M_B) break;
            if (M_Y >= y + 2 && M_Y < y + 18 && M_X >= x + 2 && M_X < x + 34) {
                int c = (M_Y - y - 2) * 16 + (M_X - x - 2) / 2;
                if (c == sel) { t_redraw(); return sel; }
                sel = c;
            }
            break;
        }
    }
}

static void put_text(Ed *e, int ch)
{
    if (e->cx >= e->cv->w) { e->cx = e->tx0; e->cy += 2; }
    if (e->cy / 2 >= e->cv->h) return;
    e->cv->c[(e->cy / 2) * e->cv->w + e->cx] = (Cell){ (uint8_t)ch, AT(e->fg, dark(e->bg)) };
    e->cx++;
    if (e->cx >= e->cv->w) { e->cx = e->tx0; if (e->cy / 2 + 1 < e->cv->h) e->cy += 2; else e->cx = e->cv->w - 1; }
}

static const char *HELP =
    "Tools (keys or click on the top bar):\n"
    "  p Pen   l Line   b Box   s Solid box   f Fill   t Text   i Pick color\n"
    "Arrows move the cursor (one pixel = half a character).\n"
    "Space uses the tool, Enter = pen down (paint while moving).\n"
    "Mouse: left = color 1, right = color 2. Press and release\n"
    "  at another place to draw a line/box (or a stroke with Pen).\n"
    "Colors: click the palette (left/right), or [ ] color 1, { } color 2, x swap\n"
    "Text: type letters, F2 = symbols (all 256 characters), Esc = stop typing\n"
    "u or ^Z undo    ^E clear picture    o onion skin (film)\n"
    "^S save  ^A save as (.hpf keeps letters, .bmp = pixels)  ^O open  ^N new  q quit";

int editor(Canvas **cvp, EdCtx *ctx)
{
    Ed E, *e = &E;
    memset(e, 0, sizeof E);
    /* narzedzie i kolory zostaja miedzy klatkami filmu */
    static int s_tool = T_PEN, s_fg = 15, s_bg = 0, s_onion = 1;
    e->cv = *cvp; e->tool = s_tool == T_TEXT ? T_PEN : s_tool; e->fg = s_fg; e->bg = s_bg; e->onion = s_onion;
    int press = 0, px = 0, py = 0, pb = 0;
    for (;;) {
        if (e->cx >= e->cv->w) e->cx = e->cv->w - 1;
        if (e->cy >= e->cv->h * 2) e->cy = e->cv->h * 2 - 1;
        if (e->cx < 0) e->cx = 0;
        if (e->cy < 0) e->cy = 0;
        ensure_visible(e);
        draw_screen(e, ctx);
        int k = t_key(-1), x0, y0, vw, vh;
        view_geom(e, &x0, &y0, &vw, &vh);
        if (k == K_RESIZE) { t_redraw(); continue; }
        if (k == K_F1) { ui_msg("Draw - help", HELP); continue; }
        if (k == K_CTRL('z') || (k == 'u' && e->tool != T_TEXT)) { pop_undo(e); ctx->dirty = 1; continue; }
        if (k == K_CTRL('e')) {
            if (ui_ask("Clear the whole picture? (y/n)", "yn") == 'y') { push_undo(e); cv_clear(e->cv, AT(7, 0)); ctx->dirty = 1; }
            t_redraw(); continue;
        }
        if (k == K_CTRL('s') || k == K_CTRL('a') || k == K_CTRL('o') || k == K_CTRL('n')) {
            if (ctx->film) { strcpy(e->msg, "In Film Maker: Esc goes back, then S saves the film"); continue; }
            char err[160] = "";
            if (k == K_CTRL('s') || k == K_CTRL('a')) {
                char name[1024]; snprintf(name, sizeof name, "%s", ctx->path[0] ? ctx->path : "picture.hpf");
                if (!ctx->path[0] || k == K_CTRL('a')) { if (!ui_input("Save as (.hpf or .bmp): ", name, sizeof name) || !name[0]) { t_redraw(); continue; } }
                if (!*file_ext(name)) strncat(name, ".hpf", sizeof name - strlen(name) - 1);
                if (save_picture(name, e->cv, err)) snprintf(e->msg, sizeof e->msg, " %s", err);
                else { snprintf(ctx->path, 1024, "%s", name); ctx->dirty = 0; snprintf(e->msg, sizeof e->msg, " Saved %s", name); }
            } else {
                if (ctx->dirty && ui_ask("Discard unsaved changes? (y/n)", "yn") != 'y') { t_redraw(); continue; }
                if (k == K_CTRL('o')) {
                    char name[1024];
                    if (ui_pick_file("Draw - open a picture", "hpf bmp", name, sizeof name)) {
                        Canvas *n = load_picture(name, T_W, T_H - 2, err);
                        if (!n) snprintf(e->msg, sizeof e->msg, " %s", err);
                        else { cv_free(e->cv); e->cv = *cvp = n; clear_undo(e); snprintf(ctx->path, 1024, "%s", name); ctx->dirty = 0; e->cx = e->cy = 0; }
                    }
                } else {
                    char sz[32]; snprintf(sz, sizeof sz, "%dx%d", T_W, T_H - 2);
                    if (ui_input("New picture size (columns x rows): ", sz, sizeof sz)) {
                        int w = 0, h = 0;
                        if (sscanf(sz, "%dx%d", &w, &h) == 2 && w > 0 && h > 0 && w <= 255 && h <= 255) {
                            cv_free(e->cv); e->cv = *cvp = cv_new(w, h); clear_undo(e); ctx->path[0] = 0; ctx->dirty = 0; e->cx = e->cy = 0;
                        } else strcpy(e->msg, " Size must look like 80x23 (max 255x255)");
                    }
                }
            }
            t_redraw(); continue;
        }
        /* ---- mysz ---- */
        if (k == K_MOUSE) {
            if (M_B >= 4) { e->vy += M_B == 4 ? -3 : 3; continue; }
            if (M_Y == 0 && !M_REL) {   /* pasek narzedzi */
                for (int i = 0; i < T_COUNT; i++) if (M_X >= e->tbx[i] && M_X < e->tbx[i] + (int)strlen(TNAME[i]) + 2) { e->tool = i; e->mark = 0; }
                int wide = e->palx + 32 + 8 <= T_W, c = (M_X - e->palx) / (wide ? 2 : 1);
                if (M_X >= e->palx && c < 16) { if (M_B == 2) e->bg = c; else e->fg = c; }
                continue;
            }
            int cx = e->vx + M_X - x0, cy = e->vy + M_Y - y0;
            int in = cx >= 0 && cy >= 0 && cx < e->cv->w && cy < e->cv->h && M_Y >= 1 && M_Y < T_H - 1;
            if (!M_REL) {
                if (!in) continue;
                press = 1; px = cx; py = cy * 2; pb = M_B;
                e->cx = cx; e->cy = cy * 2;
                int col = pb == 2 ? e->bg : e->fg;
                switch (e->tool) {
                case T_PEN: push_undo(e); plot(e, px, py, col, 2); ctx->dirty = 1; break;
                case T_FILL: push_undo(e); fill(e, px, py, col); ctx->dirty = 1; press = 0; break;
                case T_PICK: { int c = cv_getpx(e->cv, px, py); if (pb == 2) e->bg = c; else e->fg = c; press = 0; } break;
                case T_TEXT: e->tx0 = cx; press = 0; break;
                default: e->mark = 1; e->mx = px; e->my = py; break;
                }
            } else if (press) {
                press = 0;
                if (cx < 0) cx = 0; if (cy < 0) cy = 0;
                if (cx >= e->cv->w) cx = e->cv->w - 1; if (cy >= e->cv->h) cy = e->cv->h - 1;
                int col = pb == 2 ? e->bg : e->fg;
                if (e->tool == T_PEN && (cx != px || cy * 2 != py)) line(e, px, py, cx, cy * 2, col, 2);
                else if (e->tool == T_LINE) { push_undo(e); line(e, px, py, cx, cy * 2, col, 2); ctx->dirty = 1; }
                else if (e->tool == T_BOX || e->tool == T_SOLID) { push_undo(e); box(e, px, py, cx, cy * 2, col, e->tool == T_SOLID, 2); ctx->dirty = 1; }
                e->mark = 0; e->cx = cx; e->cy = cy * 2;
            }
            continue;
        }
        /* ---- tryb tekstu ---- */
        if (e->tool == T_TEXT) {
            if (k == K_ESC) { e->tool = T_PEN; continue; }
            if (k == K_F2) { int c = pick_char(); if (c >= 0) { push_undo(e); put_text(e, c); ctx->dirty = 1; } continue; }
            if (k == K_ENTER) { e->cx = e->tx0; if (e->cy / 2 + 1 < e->cv->h) e->cy = (e->cy / 2 + 1) * 2; continue; }
            if (k == K_BS) { if (e->cx > 0) { e->cx--; push_undo(e); e->cv->c[(e->cy / 2) * e->cv->w + e->cx] = (Cell){ ' ', AT(e->fg, dark(e->bg)) }; ctx->dirty = 1; } continue; }
            if (k == K_LEFT) { e->cx--; continue; } if (k == K_RIGHT) { e->cx++; continue; }
            if (k == K_UP) { e->cy = (e->cy / 2 - 1) * 2; continue; } if (k == K_DOWN) { e->cy = (e->cy / 2 + 1) * 2; continue; }
            if (k == K_HOME) { e->cx = 0; e->tx0 = 0; continue; }
            if (k == K_TAB) { e->tool = (e->tool + 1) % T_COUNT; continue; }
            if (k >= 32 && k < 256) { push_undo(e); put_text(e, k); ctx->dirty = 1; }
            continue;
        }
        /* ---- pozostale narzedzia ---- */
        int moved = 0;
        switch (k) {
        case K_LEFT: e->cx--; moved = 1; break;
        case K_RIGHT: e->cx++; moved = 1; break;
        case K_UP: e->cy--; moved = 1; break;
        case K_DOWN: e->cy++; moved = 1; break;
        case K_HOME: e->cx = 0; break;
        case K_END: e->cx = e->cv->w - 1; break;
        case K_PGUP: e->cy -= 2 * (T_H - 2); break;
        case K_PGDN: e->cy += 2 * (T_H - 2); break;
        case K_TAB: e->tool = (e->tool + 1) % T_COUNT; e->mark = 0; e->pendown = 0; if (e->tool == T_TEXT) { e->cy &= ~1; e->tx0 = e->cx; } break;
        case K_BTAB: e->tool = (e->tool + T_COUNT - 1) % T_COUNT; e->mark = 0; e->pendown = 0; if (e->tool == T_TEXT) { e->cy &= ~1; e->tx0 = e->cx; } break;
        case '[': e->fg = (e->fg + 15) % 16; break;
        case ']': e->fg = (e->fg + 1) % 16; break;
        case '{': e->bg = (e->bg + 15) % 16; break;
        case '}': e->bg = (e->bg + 1) % 16; break;
        case 'x': { int t = e->fg; e->fg = e->bg; e->bg = t; } break;
        case 'o': e->onion = !e->onion; if (!ctx->onion) strcpy(e->msg, " Onion skin shows the previous film frame"); break;
        case K_ENTER: if (e->tool == T_PEN) { e->pendown = !e->pendown; if (e->pendown) { push_undo(e); plot(e, e->cx, e->cy, e->fg, 1); ctx->dirty = 1; } } break;
        case ' ':
            switch (e->tool) {
            case T_PEN: push_undo(e); plot(e, e->cx, e->cy, e->fg, 1); ctx->dirty = 1; break;
            case T_FILL: push_undo(e); fill(e, e->cx, e->cy, e->fg); ctx->dirty = 1; break;
            case T_PICK: e->fg = cv_getpx(e->cv, e->cx, e->cy); break;
            case T_LINE: case T_BOX: case T_SOLID:
                if (!e->mark) { e->mark = 1; e->mx = e->cx; e->my = e->cy; }
                else {
                    push_undo(e);
                    if (e->tool == T_LINE) line(e, e->mx, e->my, e->cx, e->cy, e->fg, 1);
                    else box(e, e->mx, e->my, e->cx, e->cy, e->fg, e->tool == T_SOLID, 1);
                    e->mark = 0; ctx->dirty = 1;
                }
                break;
            }
            break;
        case K_ESC:
            if (e->mark) { e->mark = 0; break; }
            if (e->pendown) { e->pendown = 0; break; }
            /* fallthrough */
        case 'q': case K_CTRL('q'):
            s_tool = e->tool; s_fg = e->fg; s_bg = e->bg; s_onion = e->onion;
            if (ctx->film) { clear_undo(e); *cvp = e->cv; return 0; }
            if (ctx->dirty) {
                int a = ui_ask("Save changes before quitting? (y/n, Esc = stay)", "yn");
                t_redraw();
                if (!a) break;
                if (a == 'y') {
                    char name[1024], err[160] = "";
                    snprintf(name, sizeof name, "%s", ctx->path[0] ? ctx->path : "picture.hpf");
                    if (!ctx->path[0] && (!ui_input("Save as (.hpf or .bmp): ", name, sizeof name) || !name[0])) { t_redraw(); break; }
                    if (!*file_ext(name)) strncat(name, ".hpf", sizeof name - strlen(name) - 1);
                    if (save_picture(name, e->cv, err)) { snprintf(e->msg, sizeof e->msg, " %s", err); break; }
                }
            }
            clear_undo(e); *cvp = e->cv; return 0;
        default:
            for (int i = 0; i < T_COUNT; i++) if (k == TKEY[i]) {
                e->tool = i; e->mark = 0; e->pendown = 0;
                if (i == T_TEXT) { e->cy &= ~1; e->tx0 = e->cx; }
            }
        }
        if (moved && e->pendown && e->tool == T_PEN) {
            if (e->cx >= 0 && e->cy >= 0 && e->cx < e->cv->w && e->cy < e->cv->h * 2) { plot(e, e->cx, e->cy, e->fg, 1); ctx->dirty = 1; }
        }
    }
}

/* ---------- wczytywanie / zapis obrazka ---------- */
Canvas *load_picture(const char *path, int maxw, int maxh, char *err)
{
    const char *e = file_ext(path);
    if (!strcmp(e, "hpf")) return hpf_load(path, err);
    if (!strcmp(e, "bmp")) {
        Rgb *r = bmp_load_fit(path, maxw, maxh * 2, 0, err);
        if (!r) return NULL;
        Canvas *c = cv_new(r->w, (r->h + 1) / 2);
        if (c) rgb_to_canvas(r, c, DITHER_FS);
        rgb_free(r);
        return c;
    }
    strcpy(err, "Draw opens .hpf and .bmp pictures");
    return NULL;
}

int save_picture(const char *path, const Canvas *c, char *err)
{
    const char *e = file_ext(path);
    if (!strcmp(e, "hpf")) return hpf_save(path, c, err);
    if (!strcmp(e, "bmp")) {
        int letters = 0;
        for (int i = 0; i < c->w * c->h; i++) {
            uint8_t ch = c->c[i].ch;
            if (ch != ' ' && ch != CH_UPPER && ch != CH_LOWER && ch != CH_FULL && ch != 0) { letters = 1; break; }
        }
        char q[160];
        snprintf(q, sizeof q, "BMP size: 1 = %dx%d (squares only%s)  8 = %dx%d (with letters)", c->w, c->h * 2,
                 letters ? ", letters lost" : "", c->w * 8, c->h * 16);
        int a = ui_ask(q, "18");
        t_redraw();
        if (!a) { strcpy(err, "Not saved"); return -1; }
        Rgb *r = canvas_to_rgb(c, a == '8' ? 8 : 1);
        if (!r) { strcpy(err, "Not enough memory"); return -1; }
        int res = bmp_save(path, r, screen_par(), err);
        rgb_free(r);
        return res;
    }
    snprintf(err, 160, "Unknown format .%s - use .hpf or .bmp", e);
    return -1;
}

int draw_main(int argc, char **argv)
{
    static char path[1024];
    char err[160] = "";
    Canvas *cv = NULL;
    if (argc > 1 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
        printf("Usage: draw [FILE.hpf|FILE.bmp]\nDraw pictures from colored squares and letters. F1 inside shows the keys.\n");
        return 0;
    }
    t_init();
    if (argc > 1) {
        snprintf(path, sizeof path, "%s", argv[1]);
        if (access(path, F_OK) == 0) {
            cv = load_picture(path, T_W, T_H - 2, err);
            if (!cv) { t_end(); fprintf(stderr, "draw: %s: %s\n", path, err); return 1; }
        }
    }
    if (!cv) cv = cv_new(T_W, T_H - 2);
    EdCtx ctx = { "Draw", path, NULL, 0, 0 };
    editor(&cv, &ctx);
    cv_free(cv);
    t_end();
    return 0;
}
