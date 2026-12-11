#!/bin/sh
EXT_DIR="$(dirname "$0")"

# Skompiluj hamster-login podczas budowania
mkdir -p "${TARGET_DIR}/usr/sbin"
${HOST_DIR}/bin/i486-buildroot-linux-uclibc-gcc -O2 -s -lcrypt "${EXT_DIR}/hamster-login.c" -o "${TARGET_DIR}/usr/sbin/hamster-login"

# Dodaj 1s opoznienia po rcS i umiesc kopie jadra dla instalatora
grep -q "sleep 1" "${TARGET_DIR}/etc/inittab" || sed -i '/rcS/a ::wait:/bin/sleep 1' "${TARGET_DIR}/etc/inittab"
mkdir -p "${TARGET_DIR}/boot"
[ -f "${BINARIES_DIR}/bzImage" ] && cp -f "${BINARIES_DIR}/bzImage" "${TARGET_DIR}/boot/bzImage"
