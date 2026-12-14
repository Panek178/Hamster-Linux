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

/*
 * Klasyczny ekran logowania Hamster Linux (wpisywanie nazwy i hasla).
 * Domyslnie /usr/sbin/hamster-login (nakladka) pokazuje ekran z kafelkami
 * uzytkownikow (hamster-greeter); ten program jest uzywany w stylu "classic"
 * (Personalize > Login screen) albo gdy ekran z kafelkami sie nie uruchomi.
 * Tytul i podpowiedz pochodza z /etc/hamster/login.conf (TITLE=, HINT=;
 * pusta wartosc ukrywa tekst), kolory ustawia nakladka przez palete konsoli.
 */
#ifndef LOGIN_CONF
#define LOGIN_CONF "/etc/hamster/login.conf"
#endif
#define DEF_TITLE "HAMSTER LINUX 1.1 (i486)"
#define DEF_HINT "Default login: root (no password)"

/* ostatnia wartosc KLUCZ= z login.conf; 1 = znaleziono (takze pusta) */
static int conf_get(const char *key, char *out, size_t max) {
    FILE *f = fopen(LOGIN_CONF, "r");
    char line[256];
    size_t kl = strlen(key);
    int found = 0;
    if (!f) return 0;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, key, kl) == 0 && line[kl] == '=') {
            char *v = line + kl + 1;
            v[strcspn(v, "\r\n")] = '\0';
            snprintf(out, max, "%s", v);
            found = 1;
        }
    }
    fclose(f);
    return found;
}

/* tylko drukowalne ASCII, najwyzej max znakow */
static void clean_text(char *s, size_t max) {
    size_t i;
    for (i = 0; s[i]; i++)
        if ((unsigned char)s[i] < 32 || (unsigned char)s[i] > 126) s[i] = '?';
    if (strlen(s) > max) s[max] = '\0';
}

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
    char title[64] = DEF_TITLE, hint[64] = DEF_HINT;
    conf_get("TITLE", title, sizeof(title));
    conf_get("HINT", hint, sizeof(hint));
    clean_text(title, 40);
    clean_text(hint, 33);
    int pad = (42 - (int)strlen(title)) / 2;

    printf("\033[?25l\033[0m\033[44m\033[2J\033[H");
    printf("\033[1;33m");
    printf("\033[5;19H+------------------------------------------+");
    printf("\033[6;19H|%*s%-*s|", pad, "", 42 - pad, title);
    printf("\033[7;19H+------------------------------------------+");
    printf("\033[0;37;44m");
    printf("\033[8;19H|                                          |");
    printf("\033[9;19H|  Username:   [                    ]      |");
    printf("\033[10;19H|  Password:   [                    ]      |");
    printf("\033[11;19H|                                          |");
    printf("\033[12;19H|  %-38s  |", msg);
    printf("\033[13;19H+------------------------------------------+");
    if (hint[0])
        printf("\033[15;%dH\033[1;36m%s\033[0;37;44m", 40 - (int)strlen(hint) / 2, hint);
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
    /* Zrestartuj gpm jako root (urzadzenie myszy z /etc/hamster-mouse.conf,
     * zapisuje je instalator) i nadaj pelny dostep do socketu i konsoli */
    system("/etc/init.d/S45gpm restart >/dev/null 2>&1");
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
