#!/bin/sh
set -e

LINUX_SRC=$(ls -d output/build/linux-* | head -n 1)
CROSS="$(pwd)/output/host/bin/i486-buildroot-linux-uclibc-"
BUILD_DIR="/tmp/linux-floppy-build"
INITRD_DIR="$BUILD_DIR/initrd"
OUT_IMG="output/images/floppies/boot1.img"

rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR" "$INITRD_DIR/sbin" "$INITRD_DIR/lib" \
         "$INITRD_DIR/dev" "$INITRD_DIR/proc" "$INITRD_DIR/sys" "$INITRD_DIR/mnt" "$INITRD_DIR/tmp" \
         "output/images/floppies"

echo "[1/3] Kompilacja ultralekkiego mini-jadra Trampoliny (~820 KB)..."
cp "$LINUX_SRC/.config" "$BUILD_DIR/main_kernel.config"
cp "$LINUX_SRC/arch/x86/boot/bzImage" "$BUILD_DIR/main_bzImage" 2>/dev/null || true
rm -f "$LINUX_SRC/arch/x86/boot/bzImage"

make -C "$LINUX_SRC" ARCH=i386 CROSS_COMPILE="$CROSS" tinyconfig >/dev/null
cat << 'KCFG' >> "$LINUX_SRC/.config"
CONFIG_X86_32=y
CONFIG_M486SX=y
CONFIG_MODIFY_LDT_SYSCALL=y
CONFIG_MATH_EMULATION=y
CONFIG_PRINTK=y
CONFIG_BINFMT_ELF=y
CONFIG_BINFMT_SCRIPT=y
CONFIG_BLOCK=y
CONFIG_BLK_DEV=y
CONFIG_ISA=y
CONFIG_ISA_DMA_API=y
CONFIG_BLK_DEV_FD=y
CONFIG_BLK_DEV_INITRD=y
CONFIG_RD_XZ=y
CONFIG_KEXEC=y
CONFIG_FAT_FS=y
CONFIG_MSDOS_FS=y
CONFIG_VFAT_FS=y
CONFIG_FAT_DEFAULT_CODEPAGE=437
CONFIG_FAT_DEFAULT_IOCHARSET="iso8859-1"
CONFIG_NLS=y
CONFIG_NLS_DEFAULT="iso8859-1"
CONFIG_NLS_CODEPAGE_437=y
CONFIG_NLS_ISO8859_1=y
CONFIG_PROC_FS=y
CONFIG_SYSFS=y
CONFIG_DEVTMPFS=y
CONFIG_DEVTMPFS_MOUNT=y
CONFIG_TMPFS=y
CONFIG_TTY=y
CONFIG_VT=y
CONFIG_VT_CONSOLE=y
CONFIG_HW_CONSOLE=y
CONFIG_VGA_CONSOLE=y
CONFIG_CC_OPTIMIZE_FOR_SIZE=y
CONFIG_KERNEL_XZ=y
# CONFIG_MODULES is not set
# CONFIG_KALLSYMS is not set
# CONFIG_EFI_PARTITION is not set
# CONFIG_MSDOS_PARTITION is not set
# CONFIG_BUG is not set
# Laduj jadro od 1 MiB zamiast 16 MiB - inaczej nie wystartuje przy 16-20 MB RAM
# CONFIG_RELOCATABLE is not set
CONFIG_PHYSICAL_START=0x100000
CONFIG_PHYSICAL_ALIGN=0x100000
# Mniejsze jadro dyskietki (musi zmiescic sie z initrd i syslinuxem na 1.44 MB)
CONFIG_LOG_BUF_SHIFT=12
# CONFIG_RD_GZIP is not set
# CONFIG_RD_BZIP2 is not set
# CONFIG_RD_LZMA is not set
# CONFIG_RD_LZO is not set
# CONFIG_RD_LZ4 is not set
# CONFIG_RD_ZSTD is not set
# CONFIG_XZ_DEC_POWERPC is not set
# CONFIG_XZ_DEC_ARM is not set
# CONFIG_XZ_DEC_ARMTHUMB is not set
# CONFIG_XZ_DEC_ARM64 is not set
# CONFIG_XZ_DEC_SPARC is not set
# CONFIG_XZ_DEC_RISCV is not set
# CONFIG_HID_SUPPORT is not set
# CONFIG_HID is not set
# CONFIG_X86_16BIT is not set
# CONFIG_PERF_EVENTS_INTEL_UNCORE is not set
# CONFIG_PERF_EVENTS_INTEL_RAPL is not set
# CONFIG_PERF_EVENTS_INTEL_CSTATE is not set
KCFG
make -C "$LINUX_SRC" ARCH=i386 CROSS_COMPILE="$CROSS" olddefconfig >/dev/null
make -j$(nproc) -C "$LINUX_SRC" ARCH=i386 CROSS_COMPILE="$CROSS" bzImage >/dev/null
cp "$LINUX_SRC/arch/x86/boot/bzImage" "$BUILD_DIR/floppy_bzImage"

# Przywroc glowny .config i bzImage Buildroota
cp "$BUILD_DIR/main_kernel.config" "$LINUX_SRC/.config"
[ -f "$BUILD_DIR/main_bzImage" ] && cp "$BUILD_DIR/main_bzImage" "$LINUX_SRC/arch/x86/boot/bzImage"

echo "[2/3] Tworzenie miniaturowego initrd (XZ ze slownikiem 1MB -> ~300 KB)..."
# Uwaga: "-9" po "--lzma2=..." nadpisuje slownik na 64 MiB i jadro nie rozpakuje initrd
# ("XZ decompressor ran out of memory"), dlatego preset jest podany wewnatrz --lzma2.
${CROSS}gcc -O2 -s board/hamsteros/floppy-loader.c -o "$INITRD_DIR/init"
chmod 755 "$INITRD_DIR/init"

KEXEC_BIN=$(find output/target -name kexec -type f | head -n 1)
cp -f "$KEXEC_BIN" "$INITRD_DIR/sbin/kexec"

for lib in ld-uClibc* libc.so* libuClibc*; do
    cp -a output/target/lib/$lib "$INITRD_DIR/lib/" 2>/dev/null || true
done

(cd "$INITRD_DIR" && find . | cpio -H newc -o --quiet | xz --check=crc32 --lzma2=preset=9e,dict=1MiB > "$BUILD_DIR/initrd.gz")

echo "[3/3] Weryfikacja rozmiaru i zapisywanie dyskietki ($OUT_IMG)..."
ls -la "$BUILD_DIR/floppy_bzImage" "$BUILD_DIR/initrd.gz"
PATH="/sbin:/usr/sbin:$PATH:$(pwd)/output/host/bin"
dd if=/dev/zero of="$OUT_IMG" bs=512 count=2880 >/dev/null 2>&1
mkfs.vfat -F 12 -I -n "HAMSTERBOOT" "$OUT_IMG" >/dev/null 2>&1
syslinux -i "$OUT_IMG"

cat << 'SYSCFG' > "$BUILD_DIR/syslinux.cfg"
DEFAULT hamster
PROMPT 0
TIMEOUT 10

LABEL hamster
    KERNEL /vmlinuz
    APPEND initrd=/initrd.gz quiet loglevel=1
SYSCFG
# Konfiguracja najpierw (jest malutka), potem jadro i initrd. Dyskietka jest
# prawie pelna - jesli cos sie nie zmiesci, przerwij z czytelnym bledem zamiast
# zostawiac dyskietke bez syslinux.cfg ("No configuration file found").
mcopy -i "$OUT_IMG" "$BUILD_DIR/syslinux.cfg" ::/syslinux.cfg
for F in "floppy_bzImage:vmlinuz" "initrd.gz:initrd.gz"; do
    if ! mcopy -i "$OUT_IMG" "$BUILD_DIR/${F%%:*}" "::/${F##*:}"; then
        echo "BLAD: ${F##*:} nie miesci sie na dyskietce 1.44 MB!" >&2
        ls -la "$BUILD_DIR/floppy_bzImage" "$BUILD_DIR/initrd.gz" >&2
        exit 1
    fi
done

rm -rf "$BUILD_DIR"
mdir -i "$OUT_IMG" ::/
echo "SUKCES! Dyskietka startowa #1 gotowa: $OUT_IMG"
