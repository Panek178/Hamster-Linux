#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <pwd.h>
#include <shadow.h>
#include <crypt.h>

void setup_tty(void) {
    int fd = open("/dev/tty1", O_RDWR);
    if (fd >= 0) {
        dup2(fd, STDIN_FILENO);
        dup2(fd, STDOUT_FILENO);
        dup2(fd, STDERR_FILENO);
        if (fd > 2) close(fd);
    }
    setsid();
    ioctl(STDIN_FILENO, TIOCSCTTY, 1);

    struct termios t;
    tcgetattr(STDIN_FILENO, &t);
    t.c_iflag = ICRNL | IXON;
    t.c_oflag = OPOST | ONLCR;
    t.c_cflag = CS8 | CREAD | HUPCL | CLOCAL;
    t.c_lflag = ISIG | ICANON | ECHO | ECHOE | ECHOK;
    tcsetattr(STDIN_FILENO, TCSANOW, &t);
}

void draw_ui(const char *msg) {
    printf("\033[?25l\033[0m\033[44m\033[2J\033[H");
    printf("\033[1;33m");
    printf("\033[5;19H+------------------------------------------+");
    printf("\033[6;19H|         HAMSTER LINUX 1.0 (i486)         |");
    printf("\033[7;19H+------------------------------------------+");
    printf("\033[0;37;44m");
    printf("\033[8;19H|                                          |");
    printf("\033[9;19H|  Username:   [                    ]      |");
    printf("\033[10;19H|  Password:   [                    ]      |");
    printf("\033[11;19H|                                          |");
    printf("\033[12;19H|  %-38s  |", msg);
    printf("\033[13;19H+------------------------------------------+");
    printf("\033[15;22H\033[1;36mDefault login: root (no password)\033[0;37;44m");
    printf("\033[?25h");
    fflush(stdout);
}

void read_field(int row, int col, char *buf, size_t max, int masked) {
    struct termios oldt, newt;
    tcgetattr(STDIN_FILENO, &oldt);
    newt = oldt;
    newt.c_lflag &= ~(ECHO | ICANON);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);

    size_t i = 0;
    int ch;
    printf("\033[%d;%dH\033[1;37;44m", row, col);
    fflush(stdout);

    while ((ch = getchar()) != '\n' && ch != '\r' && ch != EOF) {
        if ((ch == 127 || ch == 8) && i > 0) {
            i--;
            printf("\033[%d;%dH \033[%d;%dH", row, col + (int)i, row, col + (int)i);
        } else if (ch >= 32 && ch < 127 && i < max - 1) {
            buf[i++] = (char)ch;
            putchar(masked ? '*' : ch);
        }
        fflush(stdout);
    }
    buf[i] = '\0';
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
}

int check_auth(const char *user, const char *pass) {
    struct passwd *pw = getpwnam(user);
    if (!pw) return 0;

    const char *hash = pw->pw_passwd;
    struct spwd *sp = getspnam(user);
    if (sp && sp->sp_pwdp) {
        hash = sp->sp_pwdp;
    }

    if (!hash || hash[0] == '\0' || hash[0] == '*' || hash[0] == '!' || strcmp(hash, "x") == 0) {
        return (strlen(pass) == 0);
    }

    char *crypted = crypt(pass, hash);
    return (crypted && strcmp(crypted, hash) == 0);
}

void prepare_mouse_for_user(uid_t uid, gid_t gid) {
    /* Zrestartuj gpm jako root i nadaj pelny dostep do socketu i konsoli */
    system("killall gpm 2>/dev/null; gpm -m /dev/input/mice -t imps2 2>/dev/null");
    usleep(200000);
    chmod("/dev/gpmctl", 0666);
    chmod("/dev/tty0", 0666);
    chmod("/dev/tty1", 0666);
    chmod("/dev/vcs1", 0666);
    chmod("/dev/vcsa1", 0666);
    chown("/dev/tty1", uid, gid);
}

int main(void) {
    char user[21], pass[21];
    const char *status = "Enter username and press Enter";

    system("dmesg -n 1 2>/dev/null");
    setup_tty();

    while (1) {
        draw_ui(status);

        read_field(9, 35, user, sizeof(user), 0);
        if (strlen(user) == 0) {
            strcpy(user, "root");
            printf("\033[9;35H\033[1;37;44mroot");
            fflush(stdout);
        }

        read_field(10, 35, pass, sizeof(pass), 1);

        if (check_auth(user, pass)) {
            struct passwd *pw = getpwnam(user);
            prepare_mouse_for_user(pw->pw_uid, pw->pw_gid);

            printf("\033[0m\033[2J\033[H");
            fflush(stdout);

            setenv("HOME", pw->pw_dir, 1);
            setenv("USER", pw->pw_name, 1);
            setenv("SHELL", pw->pw_shell, 1);
            setenv("TERM", "linux", 1);
            setenv("LANG", "C", 1);

            if (chdir(pw->pw_dir) != 0) chdir("/");
            if (setgid(pw->pw_gid) != 0 || setuid(pw->pw_uid) != 0) {
                perror("setuid");
                exit(1);
            }
            execl(pw->pw_shell, "-sh", NULL);
            exit(0);
        }
        status = "Invalid username or password!";
    }
}
