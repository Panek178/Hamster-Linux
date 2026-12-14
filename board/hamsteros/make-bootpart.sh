#!/bin/sh
# Partycja rozruchowa dla instalatora: FAT16 12 MB z zainstalowanym SYSLINUX-em.
# Instalator (hamster-install) wgrywa ja na pierwsza partycje dysku, poprawia pole
# "hidden sectors" w BPB, kopiuje jadro (/bzImage) i pisze syslinux.cfg.
# Uzycie: make-bootpart.sh WYJSCIE.img.gz
# Wymaga na komputerze budujacym: mkfs.fat (dosfstools), mtools i syslinux
# (ten sam, ktorego uzywa make-linux-bootfloppy.sh). Gdy ich brak, uzywa
# gotowego obrazu board/hamsteros/bootpart.img.gz.
set -e
OUT="$1"
EXT_DIR="$(dirname "$0")"
PATH="/sbin:/usr/sbin:$PATH:${HOST_DIR:+$HOST_DIR/bin:$HOST_DIR/sbin}"
mkdir -p "$(dirname "$OUT")"

if command -v mkfs.fat >/dev/null 2>&1 && command -v syslinux >/dev/null 2>&1 && command -v mcopy >/dev/null 2>&1; then
    TMP=$(mktemp -d)
    IMG="$TMP/bootpart.img"
    # 12 MB, geometria 255/63 (BIOS bez LBA), 63 sektory ukryte (instalator wpisuje prawdziwy poczatek partycji)
    mkfs.fat -F 16 -n HAMBOOT -h 63 -g 255/63 -C "$IMG" 12288 >/dev/null
    syslinux --install "$IMG"
    printf 'DEFAULT hamster\nPROMPT 0\nTIMEOUT 30\n\nLABEL hamster\n    KERNEL /bzImage\n    APPEND root=/dev/sda2 rw quiet loglevel=1\n' > "$TMP/syslinux.cfg"
    mcopy -o -i "$IMG" "$TMP/syslinux.cfg" ::/syslinux.cfg
    gzip -9 -c "$IMG" > "$OUT"
    rm -rf "$TMP"
    echo "make-bootpart: $OUT"
else
    echo "make-bootpart: brak mkfs.fat/syslinux/mtools - uzywam gotowego bootpart.img.gz" >&2
    cp -f "$EXT_DIR/bootpart.img.gz" "$OUT"
fi
