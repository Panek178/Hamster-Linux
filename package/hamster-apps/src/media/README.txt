hamster-media (media, draw, hfm) - Hamster Linux
=================================================
Jeden program, trzy nazwy (wybor po argv[0]):
  media  - pokazuje .bmp, .mp4, .hpf, .hvf jako kolorowe kratki (polbloki CP437)
  draw   - rysowanie obrazkow .hpf / .bmp
  hfm    - Hamster Film Maker: filmy poklatkowe .hvf / .mp4
Polecenia bez interfejsu (tapeta, ekran logowania): --render, --ansi, --pick (cli.c).
Formaty HPF/HVF: opis w fileio.c i w /usr/share/hamster/samples/FORMATS.txt.

Budowanie: pakiet Buildroot package/hamster-apps. Bez -DHAVE_FFMPEG powstaje wersja
bez MP4 (ok. 100 KB). Z MP4 program jest linkowany z bibliotekami FFmpeg
(LGPL 2.1, licencja w legal-info Buildroota); te zrodla sa na plycie w
/usr/share/hamster/src, wiec program mozna zlinkowac z inna wersja FFmpeg:
  cc -Os -DHAVE_FFMPEG -o hamster-media *.c -lavformat -lavcodec -lavutil -lm

samples.py tworzy przykladowe pliki (hamster.hpf, hamster-run.hvf, sunset.bmp):
  python3 samples.py KATALOG     (wymaga Pillow)
hamster-run.mp4 to hamster-run.hvf zapisany przez hfm jako MP4 i zmniejszony do 320x180.
