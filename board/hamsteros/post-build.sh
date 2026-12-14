#!/bin/sh
EXT_DIR="$(dirname "$0")"

# Klasyczny ekran logowania (hamster-login.c) jako hamster-login.bin; /usr/sbin/hamster-login
# z rootfs-overlay to nakladka, ktora domyslnie pokazuje ekran z kafelkami (hamster-greeter)
mkdir -p "${TARGET_DIR}/usr/sbin"
${HOST_DIR}/bin/i486-buildroot-linux-uclibc-gcc -O2 -s "${EXT_DIR}/hamster-login.c" -lcrypt -o "${TARGET_DIR}/usr/sbin/hamster-login.bin"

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

# --- Hamster Linux 2.0: system --------------------------------------------------
# Wersja systemu (Buildroot generuje usr/lib/os-release z wlasnymi danymi)
cp -f etc/os-release usr/lib/os-release

# Grupa "input" (mysz /dev/input/*) - instalator dopisuje do niej uzytkownikow
grep -q '^input:' etc/group || echo 'input:x:24:' >> etc/group

# Zamykanie systemu: najpierw pulpit, potem czytelny komunikat. Jadro nie ma APM/ACPI,
# wiec nie wylaczy zasilania samo ("System halted instead").
if ! grep -q 'killall twin_server' etc/inittab; then
    sed -i '0,/^::shutdown:/s//# Najpierw zamknij pulpit, zeby komunikaty zamykania systemu byly widoczne na ekranie\n::shutdown:\/usr\/bin\/killall twin_server\n::shutdown:\/bin\/sh -c '"'"'sleep 1; clear'"'"'\n&/' etc/inittab
    cat >> etc/inittab << 'INITTAB'
# Jadro bez APM/ACPI nie wylaczy zasilania samo ("System halted instead") - informacja dla uzytkownika
::shutdown:/bin/sh -c 'echo; echo "Hamster Linux: system is down."; echo "If the computer does not power off, it is now safe to switch it off."'
INITTAB
fi

# /root/.profile ze starszych wersji uruchamial gpm i twin drugi raz (obok /etc/profile)
printf '%s\n' '# Pulpit (twin), tryb tekstowy i kreator instalacji obsluguje /etc/profile.' \
    '# Tutaj tylko ustawienia osobiste roota.' > root/.profile

# Katalogi, ktorych git nie przechowuje, i uprawnienia (git zna tylko bit "x")
mkdir -p home etc/hamster
chmod 0440 etc/sudoers.d/hamster
chmod 0755 usr/local/bin/hamster-* usr/local/sbin/hamster-* usr/sbin/hamster-login sbin/hamster-liveinit \
    usr/bin/neofetch etc/init.d/S10devpts etc/init.d/S45gpm 2>/dev/null
chmod 0644 usr/local/lib/hamster/*.sh

# Przyklady dla Media / Draw / Film Maker w katalogu domowym
ln -sfn /usr/share/hamster/samples etc/skel/Samples
ln -sfn /usr/share/hamster/samples root/Samples

# Twin: skrypty z #!/bin/bash (brak basha) i domyslne okno terminala z system.twinrc
# (okno powitalne otwiera ~/.twinrc - blok hamster-theme z Personalize)
for f in usr/bin/twstart usr/lib/twin/system.twenvrc.sh; do
    [ -f "$f" ] && sed -i '1s|^#!/bin/bash|#!/bin/sh|' "$f"
done
[ -f usr/bin/twstart ] && sed -i 's/\${ARG:7}/\${ARG#--twin@}/; s/\${ARG:6}/\${ARG#-twin@}/' usr/bin/twstart
[ -f usr/lib/twin/system.twinrc ] && sed -i 's|^ExecTty "" ; Wait "Twin Term" ; Maximize$|# Hamster Linux: okno powitalne uruchamia ~/.twinrc (blok hamster-theme, Personalize)|' usr/lib/twin/system.twinrc

# Lynx: lokalna strona startowa i certyfikaty (pakiet ca-certificates)
if [ -f etc/lynx.cfg ]; then
    sed -i 's|^STARTFILE:.*|STARTFILE:file://localhost/usr/share/hamster/start.html|' etc/lynx.cfg
    sed -i 's|^#SSL_CERT_FILE:/etc/ssl/certs/ca-certificates.crt|SSL_CERT_FILE:/etc/ssl/certs/ca-certificates.crt|' etc/lynx.cfg
fi
[ -f etc/ssl/certs/ca-certificates.crt ] && ln -sf certs/ca-certificates.crt etc/ssl/cert.pem

# mc: Enter na .bmp/.hpf/.hvf/.mp4 otwiera Media, F4 - Draw / Film Maker
if [ -f etc/mc/mc.ext.ini ] && ! grep -q '^\[hamster-picture\]' etc/mc/mc.ext.ini; then
    awk -v add="${EXT_DIR}/mc-hamster.ext.ini" '
        !done && /^\[/ && !/^\[mc.ext.ini\]/ { while ((getline l < add) > 0) print l; print ""; done = 1 }
        { print }' etc/mc/mc.ext.ini > etc/mc/mc.ext.ini.tmp && mv etc/mc/mc.ext.ini.tmp etc/mc/mc.ext.ini
fi

# --- Bootloader dla instalatora ----------------------------------------------
# Instalator zapisuje na dysk gotowa partycje FAT z SYSLINUX-em (bootpart.img.gz)
# i standardowy MBR (mbr.bin) - nie potrzebuje extlinux na docelowym systemie.
rm -f sbin/extlinux
for MBR in "${BINARIES_DIR}/syslinux/mbr.bin" "${HOST_DIR}/usr/share/syslinux/mbr.bin" "${HOST_DIR}/share/syslinux/mbr.bin"; do
    if [ -f "$MBR" ]; then
        install -D -m 0644 "$MBR" usr/share/syslinux/mbr.bin
        break
    fi
done
sh "${EXT_DIR}/make-bootpart.sh" "${TARGET_DIR}/usr/share/hamster/bootpart.img.gz"
