# Hamster-Linux

<img width="718" height="397" alt="Zrzut ekranu_20261210_193324" src="https://github.com/user-attachments/assets/2c952469-b166-4689-9fd1-301fa5110042" />

Hamster Linux is an ultra-lightweight Linux distribution built with Buildroot, designed specifically for vintage and low-end x86 computers (i486, Pentium, K6, Athlon, and i686).
The goal of this project is to provide a fast, usable, and nostalgic text-mode graphical environment on hardware from the 1990s and early 2000s, complete with a custom TUI login screen, window manager, networking support, and an interactive hard drive installer that works from both CD-ROM and 1.44 MB floppy disks.

[!CAUTION] This is an early release of Hamster Linux (2.0) - expect rough edges, missing features, and potential bugs.

# CHANGELOG

## New features

### Login screen
- New login screen with **user buttons**. Each button shows a profile picture (hamster, cat or owl in a chosen color); selecting an account opens a password field that shows stars.
- **Other user…**, **Restart** and **Shut down** buttons (restart and shut down ask for confirmation).
- Works with **mouse and keyboard**. On the plain console, clicks are passed on by a small helper program, `hamster-gpm-report`.
- A locked account (no password set) shows a clear message instead of *"Wrong password"*.
- The *"Default login: root (no password)"* hint disappears once root has a password.
- Customizable in **Personalize → Login screen** (root only):
  - **Themes:** Classic blue, Night, Forest, Hamsters, Red bricks, Purple grid, Sunset, Hamster meadow
  - **Background:** solid color, a pattern (with background and font color) or a picture (`.bmp`, `.hpf`, `.hvf`, `.mp4`) with a position option
  - Title, hint, and panel / title / text / hint colors
  - **Classic** style: the previous login screen where you type your user name

### Desktop
- **Right-click desktop menu:**
  - Open Terminal Here, Open Files (mc) Here
  - New Folder, New Text File
  - Cut, Copy, Paste
  - Change Location, Personalize, Display Settings
- **Personalize:**
  - Wallpaper: color, pattern, pattern font color, or a **picture from a file** (fit / fill / center / tile); changes show immediately
  - Windows: title bar buttons, shadows, colors
  - Menus: auto-hiding menu bar, desktop menu position
  - Interface colors: selection, menu background, shortcut letters, frames, window titles, window buttons
  - Profile picture, welcome window, restore defaults
- **Display Settings:**
  - Resolution: 80×25, 28, 30, 34, 50 or 60 rows
  - Refresh rate: 60 or 70 Hz (on systems installed to disk)
  - Color palettes: vga, soft, gray, green, amber, contrast
- Media, Draw and Film Maker windows open full screen at every resolution.

### Media, Draw and Film Maker

| App | Command | What it does |
|---|---|---|
| **Media** | `media` | Shows `.bmp` and `.mp4` (H.264, MPEG-4) as colored squares, plays `.hvf` films and shows `.hpf` pictures |
| **Draw** | `draw` | Draw `.hpf` and `.bmp` pictures with the mouse or keyboard |
| **Film Maker** | `hfm` | Make stop-motion films frame by frame, save as `.hvf` or `.mp4` |

**Media**
- 16 colors, each character cell is two pixels
- Pictures too big for the screen are scaled down to fit, keeping their proportions
- Film playback with pause, seeking and skipping of late frames
- Selectable dithering and a fit-to-window option
- Checks free memory before opening a film and refuses it instead of hanging the system on 16 MB RAM

**Draw**
- Tools: pen, line, box, filled box, fill, text (all 256 characters), color picker
- Undo
- Mouse (two colors) and keyboard support

**Film Maker**
- Add, copy, delete and reorder frames, and set each frame's time
- The previous frame shows faintly while you draw
- Saves to `.hvf` and `.mp4`, and can import frames from `.mp4`

**New Hamster formats**
- **`.hpf`** (Hamster Photo Format): a picture made of colored squares and letters
- **`.hvf`** (Hamster Video Format): a film made of such frames; each frame after the first stores only what changed

**Also**
- Sample files in `~/Samples`, format description in `FORMATS.txt`
- Midnight Commander opens these files in Media (**Enter**) and in Draw or Film Maker (**F4**)
- Media also works outside the desktop, in text mode (UTF-8 on the plain console)

### Other
- Lynx has a local start page and certificates for https sites.
- Shutting down shows a clear message. The kernel has no APM/ACPI, so it cannot switch the power off by itself.

## Fixes

**Desktop**
- twin always starts in **UTF-8** mode. Before, it could fall back to ASCII and show `#`, `"` and `_` instead of squares (wallpapers, Media, window frames).
- The keyboard buffer is cleared before the desktop starts.

**Mouse**
- After changing the resolution, the pointer is no longer stuck in the area of the old resolution.
- The mouse device chosen in the installer is stored in `/etc/hamster-mouse.conf` instead of being written into the login program.

**Login and session**
- Every logout now returns to the user buttons screen (before, every other logout showed the old login screen).
- If the desktop fails to start, the system drops to text mode instead of logging the user out.
- Lynx no longer quits immediately on start.

**Installer**
- New partition layout: FAT boot partition with SYSLINUX and the kernel, optional swap, ext2 root
- Checks the disk size and stops with a clear message if any step fails
- Runs from the floppy set without asking for the installation source
- Adds new users to the `tty` and `input` groups correctly
- `/boot` is mounted from `fstab`; fixed `devpts`, `/dev/shm` and `/run` entries
- The summary shows option names instead of numbers

**Floppy set**
- The kernel is started with `kexec --real-mode`
- The installer initrd has all busybox applets, the boot partition image and XZ compression
- System floppies check that they are inserted in the right order (`DISK.NUM` file)
- Better mount retries and detection of damaged or wrong floppies

**Other**
- twin scripts no longer need bash
- Version **2.0** in `os-release`, the installer, neofetch and the login screen

## For builders

- New Buildroot package **`package/hamster-apps`**: Media, Draw, Film Maker, `hamster-setbg` and `hamster-gpm-report`. MP4 support comes from a minimal FFmpeg build (H.264 and MPEG-4 only).
- `hamster-login.c` reads its title and hint from `/etc/hamster/login.conf` instead of patching the compiled binary.
- New `make-bootpart.sh` builds the installer's boot partition image. The build machine needs `syslinux`, `mtools` and `dosfstools`.
- The defconfig adds `BR2_PACKAGE_HAMSTER_APPS`, `BR2_PACKAGE_CA_CERTIFICATES` and a minimal FFmpeg configuration.
- The set has one more system floppy (**floppy2–floppy9**), mostly because of the FFmpeg libraries.

## Known limitations

- No USB support (unchanged).
- In text mode the background can only use 8 colors, and the mouse in twin only reports clicks, so there is no dragging.
- With 16 MB RAM, films up to about 320×240 work best.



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
	
• Hamster Linux 2.0 additions:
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
