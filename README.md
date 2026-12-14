# Hamster-Linux

<img width="718" height="397" alt="Zrzut ekranu_20261210_193324" src="https://github.com/user-attachments/assets/2c952469-b166-4689-9fd1-301fa5110042" />

Hamster Linux is an ultra-lightweight Linux distribution built with Buildroot, designed specifically for vintage and low-end x86 computers (i486, Pentium, K6, Athlon, and i686).
The goal of this project is to provide a fast, usable, and nostalgic text-mode graphical environment on hardware from the 1990s and early 2000s, complete with a custom TUI login screen, window manager, networking support, and an interactive hard drive installer that works from both CD-ROM and 1.44 MB floppy disks.

[!CAUTION] This is an early release of Hamster Linux (1.1) - expect rough edges, missing features, and potential bugs.

# MINIMAL SYSTEM REQUIREMENTS

• CPU: At least Intel i486SX or higher<br>
• RAM: 16 MB (Live CD, floppy installer and installed system; a swap partition is recommended)<br>
• Storage: 50 MB free hard disk space (approx. 32 MB installed)<br>
• Boot media: Bootable CD-ROM drive or 1.44 MB 3.5" Floppy Drive<br>
• Peripheals: VGA-compatible graphics card, PS/2, or Serial COM1/COM2 mouse

Note: Hamster Linux does not support USB

<img width="704" height="382" alt="Zrzut ekranu_20261210_193459" src="https://github.com/user-attachments/assets/8b0fa029-b91e-4fe6-9285-bb261f8d451a" />
Hamster Linux login screen

<img width="712" height="396" alt="Zrzut ekranu_20261210_165414" src="https://github.com/user-attachments/assets/044bb313-e955-4656-a1dc-d0290be19165" />
Hamster Linux desktop with nano and htop opened


# INCLUDED PACKAGES & FEATURES

• Desktop & Window Manager:
	• Twin – Text-mode windowing environment with full mouse support, overlapping windows, and a custom Hamster Linux application menu.<br>
	• GPM – Console and desktop mouse server supporting PS/2 and legacy Serial mice.
	
• System Utilities & Applications:
	• Midnight Commander (mc) – Dual-pane visual file manager.<br>
	• GNU Nano (nano) – Simple and lightweight text editor.<br>
	• Lynx (lynx) – Text-based web browser.<br>
	• htop – Interactive process viewer and system monitor.<br>
	• Neofetch – System information display tool.
	
• Hamster Linux 1.1 additions:
	• Login screen with user buttons (profile picture, password field, Restart / Shut down) and a classic mode; themes, patterns or a picture as its background (Personalize > Login screen).<br>
	• Desktop right-click menu: new folder/file, cut/copy/paste, terminal here, Personalize, Display Settings.<br>
	• Personalize: wallpaper color, pattern, font color or a picture; window buttons, shadows, menu position, interface colors.<br>
	• Display Settings: 80x25 / 28 / 30 / 34 / 50 / 60 text modes, 60/70 Hz, color palettes; the mouse follows the new screen size.<br>
	• Media (media) – shows .bmp and .mp4 (H.264 / MPEG-4) as colored squares and the native .hpf / .hvf formats (squares plus colored letters); too big pictures are scaled to what fits on the screen.<br>
	• Draw (draw) – draw .hpf and .bmp pictures with the mouse or keyboard.<br>
	• Film Maker (hfm) – stop-motion films, frame by frame, saved as .hvf or .mp4.<br>
	• Sample files in ~/Samples, format description in /usr/share/hamster/samples/FORMATS.txt.

• Core System & Installer:
	• Custom TUI Login Manager (hamster-login) – Built-in login screen with multi-user support (root and standard user accounts).<br>
	• Step-by-Step Setup Wizard (hamster-install) – Guided TUI installer featuring automatic ext2 + swap partitioning, network setup (DHCP / Static IP / Offline),<br>
	legacy ISA driver selection (NE2000, 3Com 3C509), user creation, and EXTLINUX / GRUB2 bootloader installation.
	• Multi-Floppy Support – Bootable 1.44 MB floppy set using a lightweight kexec trampoline loader (no DOS required).


# DOWNLOAD & QUICK START

Pre-built images are available in the Releases section:

• hamster-linux-1.1-i486.iso – Bootable Live CD image with automatic installer.<br>
• hamster-linux-1.1-floppies.zip – 1.44 MB floppy disk image set for machines without a CD-ROM drive.

Running in QEMU (Example)

```bash
qemu-img create -f raw disk.img 512M
qemu-system-i386 -cpu 486 -m 96 -cdrom hamster-linux-1.1-i486.iso -hda disk.img
```

# BUILDING

Buildroot external tree; the Buildroot output directory is `output/` in this repository
(the floppy scripts are run from the repository root after `make`):

```bash
sh board/hamsteros/make-linux-bootfloppy.sh   # boot floppy (kexec loader)
sh board/hamsteros/make-boot-floppies.sh      # installer initrd + kernel floppies
sh board/hamsteros/make-floppies.sh           # system floppies
```

The build machine needs `syslinux`, `mtools` and `dosfstools` (boot floppy and the
installer's boot partition image, see board/hamsteros/make-bootpart.sh).
Hamster Linux's own C programs are in package/hamster-apps.


# LICENSE

This project is licensed under the GNU General Public License v2.0 (GPL-2.0) – see the LICENSE file for details.

# AI

Yes, AI ware helping me during this project especially with installer and optimalization. Tho it's not "AI slop" it works, it's using low ammount of RAM. You can chceck it! 
