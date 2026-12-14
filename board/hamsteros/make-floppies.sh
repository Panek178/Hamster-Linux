#!/bin/sh
set -e

TARGET_DIR="output/target"
OUT_DIR="output/images/floppies"
TMP_DIR="/tmp/hamster-floppy-build"

if [ ! -d "$TARGET_DIR" ]; then
    echo "Blad: Brak katalogu $TARGET_DIR. Najpierw uruchom 'make'."
    exit 1
fi

rm -rf "$OUT_DIR" "$TMP_DIR"
mkdir -p "$OUT_DIR" "$TMP_DIR"

echo "Pakowanie systemu do tar.gz..."
# boot/ (jadro) przychodzi z dyskietek jadra, isolinux/ jest tylko na plycie
(cd "$TARGET_DIR" && tar --numeric-owner --sort=name --exclude=./boot --exclude=./isolinux -cf - .) \
    | gzip -9 > "$TMP_DIR/system.tar.gz"

echo "Dzielenie na czesci po 1400 KB (format FAT12 1.44MB)..."
split -b 1400k -d "$TMP_DIR/system.tar.gz" "$TMP_DIR/hamster.part"

DISK_NUM=2
PARTS=$(ls "$TMP_DIR"/hamster.part* | sort)
TOTAL=$(echo "$PARTS" | wc -l)
IDX=0

for PART in $PARTS; do
    IDX=$((IDX + 1))
    IMG="$OUT_DIR/floppy${DISK_NUM}.img"
    dd if=/dev/zero of="$IMG" bs=1024 count=1440 >/dev/null 2>&1
    mkfs.vfat -F 12 -n "HAMSTER_D${DISK_NUM}" "$IMG" >/dev/null 2>&1
    mcopy -i "$IMG" "$PART" ::/
    # numer dyskietki - instalator sprawdza kolejnosc (hamster-install-floppy-helper)
    printf '%s' "$DISK_NUM" > "$TMP_DIR/DISK.NUM"
    mcopy -o -i "$IMG" "$TMP_DIR/DISK.NUM" ::/DISK.NUM
    if [ "$IDX" -eq "$TOTAL" ]; then
        touch "$TMP_DIR/LAST.FLOPPY"
        mcopy -i "$IMG" "$TMP_DIR/LAST.FLOPPY" ::/
    fi
    echo "Utworzono: $IMG (Czesc $IDX z $TOTAL)"
    DISK_NUM=$((DISK_NUM + 1))
done

rm -rf "$TMP_DIR"
echo "Gotowe! Obrazy dyskietek znajduja sie w $OUT_DIR"
