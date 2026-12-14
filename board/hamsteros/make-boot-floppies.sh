#!/bin/sh
set -e

export PATH="/sbin:/usr/sbin:$PATH"
OUT_DIR="output/images/floppies"
TMP_DIR="/tmp/hamster-bootfloppy"
INITRD_DIR="$TMP_DIR/initrd_root"

rm -rf "$TMP_DIR"
mkdir -p "$OUT_DIR" "$TMP_DIR" "$INITRD_DIR/bin" "$INITRD_DIR/sbin" "$INITRD_DIR/lib" \
         "$INITRD_DIR/usr/bin" "$INITRD_DIR/usr/sbin" "$INITRD_DIR/usr/local/bin" \
         "$INITRD_DIR/usr/share/syslinux" "$INITRD_DIR/etc" "$INITRD_DIR/dev" \
         "$INITRD_DIR/proc" "$INITRD_DIR/sys" "$INITRD_DIR/mnt" "$INITRD_DIR/tmp"

echo "[1/3] Tworzenie miniaturowego initrd dla dyskietki instalacyjnej..."
cp -a output/target/bin/busybox "$INITRD_DIR/bin/"

# Instalator zapisuje gotowa partycje rozruchowa FAT z SYSLINUX-em (post-build.sh)
mkdir -p "$INITRD_DIR/usr/share/hamster"
cp -a output/target/usr/share/hamster/bootpart.img.gz "$INITRD_DIR/usr/share/hamster/"

MBR_BIN=$(find output/target output/images -name mbr.bin -type f | head -n 1)
[ -n "$MBR_BIN" ] && cp -a "$MBR_BIN" "$INITRD_DIR/usr/share/syslinux/mbr.bin"

for lib in ld-uClibc* libc.so* libuClibc*; do
    cp -a output/target/lib/$lib "$INITRD_DIR/lib/" 2>/dev/null || true
done

# Wszystkie aplety busyboksa z systemu (instalator i jego pomocnik uzywaja wielu z nich)
for l in $(find output/target/bin output/target/sbin output/target/usr/bin output/target/usr/sbin \
              -maxdepth 1 -lname '*busybox' 2>/dev/null); do
    ln -sf /bin/busybox "$INITRD_DIR/bin/$(basename "$l")"
done

cp -a board/hamsteros/rootfs-overlay/usr/local/bin/hamster-install* "$INITRD_DIR/usr/local/bin/"
chmod 755 "$INITRD_DIR/usr/local/bin/"*

cat << 'INITEOF' > "$INITRD_DIR/init"
#!/bin/sh
export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/usr/local/bin
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev 2>/dev/null || mdev -s
echo 1 > /proc/sys/kernel/printk
/usr/local/bin/hamster-install </dev/tty1 >/dev/tty1 2>&1
reboot -f
INITEOF
chmod 755 "$INITRD_DIR/init"

# XZ ze slownikiem 1 MiB (jak w make-linux-bootfloppy.sh) - initrd z obrazem partycji
# rozruchowej musi zmiescic sie na dyskietce; nazwa initrd.gz zostaje (szuka jej loader)
(cd "$INITRD_DIR" && find . | sort | cpio -H newc -o -R 0:0 --quiet | xz --check=crc32 --lzma2=preset=9e,dict=1MiB > "$TMP_DIR/initrd.gz")
ls -lh "$TMP_DIR/initrd.gz"

dd if=/dev/zero of="$OUT_DIR/floppy1_initrd.img" bs=1024 count=1440 >/dev/null 2>&1
mkfs.vfat -F 12 -I -n "HAMSTER_RD" "$OUT_DIR/floppy1_initrd.img" >/dev/null 2>&1
mcopy -i "$OUT_DIR/floppy1_initrd.img" "$TMP_DIR/initrd.gz" ::/

echo "[2/3] Dzielenie jadra bzImage na dyskietki po 1400 KB..."
split -b 1400k -d output/images/bzImage "$TMP_DIR/bzimage."
KNUM=1
KTOTAL=$(ls "$TMP_DIR"/bzimage.* | wc -l)
touch "$TMP_DIR/LAST.KERNEL"
for KPART in $(ls "$TMP_DIR"/bzimage.* | sort); do
    KIMG="$OUT_DIR/floppy0_kernel${KNUM}.img"
    dd if=/dev/zero of="$KIMG" bs=1024 count=1440 >/dev/null 2>&1
    mkfs.vfat -F 12 -I -n "HAMSTER_K${KNUM}" "$KIMG" >/dev/null 2>&1
    mcopy -i "$KIMG" "$KPART" ::/
    # Znacznik ostatniej dyskietki jadra - instalator nie zgaduje ich liczby
    [ "$KNUM" -eq "$KTOTAL" ] && mcopy -i "$KIMG" "$TMP_DIR/LAST.KERNEL" ::/
    echo "Utworzono: $KIMG (czesc $KNUM z $KTOTAL)"
    KNUM=$((KNUM + 1))
done

rm -rf "$TMP_DIR"
echo "[3/3] Gotowe! Obrazy dyskietek zapisane w $OUT_DIR"
