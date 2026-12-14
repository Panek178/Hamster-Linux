#!/bin/sh
EXT_DIR="$(dirname "$0")"

# Skompiluj hamster-login podczas budowania (biblioteki po pliku zrodlowym)
mkdir -p "${TARGET_DIR}/usr/sbin"
${HOST_DIR}/bin/i486-buildroot-linux-uclibc-gcc -O2 -s "${EXT_DIR}/hamster-login.c" -lcrypt -o "${TARGET_DIR}/usr/sbin/hamster-login"

# Dodaj 1s opoznienia po rcS i umiesc kopie jadra dla instalatora
grep -q "sleep 1" "${TARGET_DIR}/etc/inittab" || sed -i '/rcS/a ::wait:/bin/sleep 1' "${TARGET_DIR}/etc/inittab"
mkdir -p "${TARGET_DIR}/boot"
[ -f "${BINARIES_DIR}/bzImage" ] && cp -f "${BINARIES_DIR}/bzImage" "${TARGET_DIR}/boot/bzImage"

# --- Odchudzanie (RAM) -------------------------------------------------------
# Na Live CD caly rootfs siedzi w RAM, wiec kazdy usuniety MB to MB wolnej pamieci.
cd "${TARGET_DIR}" || exit 1

# mc potrzebuje tylko libglib - reszta GLib i jej narzedzia nie sa uzywane (~3.5 MB)
rm -f usr/lib/libgio-2.0.so* usr/lib/libgobject-2.0.so* usr/lib/libgirepository-2.0.so* \
      usr/bin/gapplication usr/bin/gdbus usr/bin/gio usr/bin/gio-querymodules \
      usr/bin/gresource usr/bin/gsettings usr/bin/gi-compile-repository \
      usr/bin/gi-decompile-typelib usr/bin/gi-inspect-typelib
rm -rf usr/share/glib-2.0 usr/lib/girepository-1.0

# Narzedzia testowe i konwertery, ktorych nic nie wywoluje
rm -f usr/bin/pcre2grep usr/bin/pcre2test usr/bin/iconv usr/bin/cvtsudoers

# Pliki dla pulpitow graficznych (brak X11)
rm -rf usr/share/gettext usr/share/icons usr/share/applications usr/share/pixmaps

# Uslugi, ktore na tak malym systemie tylko zajmuja pamiec (syslogd, klogd, crond)
rm -f etc/init.d/S01syslogd etc/init.d/S02klogd etc/init.d/S50crond

# --- Bootloader dla instalatora ----------------------------------------------
# Buildroot buduje extlinux kompilatorem docelowym (i486), ale instaluje go do
# HOST_DIR. Kopiujemy go do rootfs razem z mbr.bin, zeby hamster-install mogl
# zainstalowac bootloader na dysku (inaczej dysk po instalacji nie startuje).
cd "${TARGET_DIR}" || exit 1
if [ -x "${HOST_DIR}/sbin/extlinux" ]; then
    install -D -m 0755 "${HOST_DIR}/sbin/extlinux" sbin/extlinux
fi
for MBR in "${BINARIES_DIR}/syslinux/mbr.bin" "${HOST_DIR}/usr/share/syslinux/mbr.bin"; do
    if [ -f "$MBR" ]; then
        install -D -m 0644 "$MBR" usr/share/syslinux/mbr.bin
        break
    fi
done
