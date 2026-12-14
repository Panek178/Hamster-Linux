#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>

int copy_append(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    FILE *out = fopen(dst, "ab");
    if (!out) { fclose(in); return -1; }
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
    fclose(in);
    fclose(out);
    return 0;
}

int main(void) {
    mkdir("/dev", 0755); mkdir("/proc", 0755); mkdir("/sys", 0755);
    mkdir("/mnt", 0755); mkdir("/tmp", 0777);
    mount("proc", "/proc", "proc", 0, "");
    mount("sysfs", "/sys", "sysfs", 0, "");
    mount("devtmpfs", "/dev", "devtmpfs", 0, "");

    /* Upewnij sie, ze /dev/fd0 istnieje (major 2, minor 0) */
    mknod("/dev/fd0", S_IFBLK | 0660, makedev(2, 0));

    FILE *pk = fopen("/proc/sys/kernel/printk", "w");
    if (pk) { fprintf(pk, "1\n"); fclose(pk); }

    printf("\033[2J\033[H==========================================================\n");
    printf("   HAMSTER LINUX 1.1 - FLOPPY BOOT LOADER (NO-DOS MODE)   \n");
    printf("==========================================================\n\n");
    fflush(stdout);

    int knum = 1;
    char line[32];
    while (1) {
        printf("Insert Kernel Floppy #%d (or Installer Initrd Floppy) and press [ENTER]: ", knum);
        fflush(stdout);
        if (!fgets(line, sizeof(line), stdin)) continue;

        if (mount("/dev/fd0", "/mnt", "vfat", MS_RDONLY, "") == 0 ||
            mount("/dev/fd0", "/mnt", "msdos", MS_RDONLY, "") == 0) {
            struct stat st;
            if (stat("/mnt/initrd.gz", &st) == 0) {
                unlink("/tmp/initrd.gz");
                copy_append("/mnt/initrd.gz", "/tmp/initrd.gz");
                printf("  -> Loaded installer initrd.gz!\n");
                umount("/mnt");
                break;
            }
            DIR *d = opendir("/mnt");
            struct dirent *ent;
            int found = 0;
            if (d) {
                while ((ent = readdir(d)) != NULL) {
                    if (strncmp(ent->d_name, "bzimage.", 8) == 0 || strncmp(ent->d_name, "BZIMAGE.", 8) == 0) {
                        char path[256];
                        snprintf(path, sizeof(path), "/mnt/%s", ent->d_name);
                        copy_append(path, "/tmp/bzImage");
                        found = 1;
                    }
                }
                closedir(d);
            }
            umount("/mnt");
            if (found) {
                printf("  -> Loaded kernel part #%d\n", knum++);
            } else {
                printf("  [!] Unrecognized floppy disk. Try again.\n");
            }
        } else {
            printf("  [!] Cannot mount /dev/fd0 (%s). Check floppy disk.\n", strerror(errno));
        }
        fflush(stdout);
    }

    printf("\nBooting full Hamster Linux kernel via kexec...\n");
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        /* --real-mode: jadro startuje przez swoj kod trybu rzeczywistego (setup),
         * tak jak z bootloadera. W obrazach dyskietek 1.1 ta opcja byla wpisana
         * na stale w binarke kexec (real_mode_entry = 1); tu jest jawnym argumentem. */
        execl("/sbin/kexec", "kexec", "-l", "/tmp/bzImage", "--real-mode", "--initrd=/tmp/initrd.gz", "--append=quiet loglevel=1", NULL);
        _exit(1);
    }
    waitpid(pid, NULL, 0);
    execl("/sbin/kexec", "kexec", "-e", NULL);
    while (1) sleep(1);
}
