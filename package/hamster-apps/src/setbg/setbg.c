/* hamster-setbg - ustawia obraz .hpf (kratki + litery CP437) jako tlo pulpitu twin.
 * Klient libTw (twin 0.8.x): komorka tla = (kolor << 24) | znak Unicode.
 *   hamster-setbg PLIK.hpf     - obraz (zwykle rozmiaru ekranu, z hamster-media --render)
 *   hamster-setbg --size       - wypisz rozmiar ekranu twina: "kolumny wiersze"
 * Twin powtarza obraz, jesli jest mniejszy od ekranu. Laczy sie przez $TWDISPLAY,
 * probuje do 10 s (przy starcie pulpitu twin moze jeszcze nie przyjmowac polaczen).
 *
 * Funkcje libTw sa zadeklarowane tutaj (zamiast <Tw/Tw.h>), bo potrzebne sa tylko
 * cztery, a ich typy w naglowkach twina zmienialy sie miedzy wersjami. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct s_tw_d *tdisplay;
extern tdisplay Tw_Open(const char *);
extern void Tw_Close(tdisplay);
extern uint32_t Tw_FirstScreen(tdisplay);
extern void Tw_BgImageScreen(tdisplay, uint32_t, short, short, const uint32_t *);
extern short Tw_GetDisplayWidth(tdisplay);
extern short Tw_GetDisplayHeight(tdisplay);
extern unsigned char Tw_Flush(tdisplay);

extern const uint16_t CP437_UNI[256];   /* ../media/cp437.c */

static tdisplay tw_connect(void)
{
    for (int i = 0; i < 10; i++) {
        tdisplay d = Tw_Open(NULL);
        if (d) return d;
        sleep(1);
    }
    fprintf(stderr, "hamster-setbg: cannot connect to the twin desktop\n");
    return NULL;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: hamster-setbg FILE.hpf | --size\n"); return 2; }
    if (!strcmp(argv[1], "--size")) {
        tdisplay d = tw_connect();
        if (!d) return 1;
        printf("%d %d\n", Tw_GetDisplayWidth(d), Tw_GetDisplayHeight(d));
        Tw_Close(d);
        return 0;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    static unsigned char buf[300000];
    size_t len = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (len < 10 || memcmp(buf, "HPF1", 4)) { fprintf(stderr, "hamster-setbg: not a .hpf file\n"); return 1; }
    int w = buf[4] | buf[5] << 8, h = buf[6] | buf[7] << 8, rle = buf[8] & 1;
    if (w < 1 || h < 1 || w > 512 || h > 512) { fprintf(stderr, "hamster-setbg: bad picture size\n"); return 1; }
    uint32_t *img = malloc((size_t)w * h * 4);
    if (!img) return 1;
    int i = 0;
    size_t p = 10;
    while (i < w * h && p + 1 < len) {
        int k = 1, ch, at;
        if (rle) { if (p + 2 >= len) break; k = buf[p++]; }
        ch = buf[p++]; at = buf[p++];
        for (int j = 0; j < k && i < w * h; j++) img[i++] = ((uint32_t)at << 24) | CP437_UNI[ch];
    }
    while (i < w * h) img[i++] = (7u << 24) | ' ';
    tdisplay d = tw_connect();
    if (!d) return 1;
    Tw_BgImageScreen(d, Tw_FirstScreen(d), w, h, img);
    Tw_Flush(d);
    Tw_Close(d);
    return 0;
}
