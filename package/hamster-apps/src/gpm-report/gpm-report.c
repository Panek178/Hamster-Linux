/*
 * hamster-gpm-report - mouse clicks for text programs on the bare console.
 *
 * gpm draws the pointer on the Linux console but does not pass clicks to
 * programs that ask for xterm mouse reports (ESC [ ? 1000 h).  This tiny gpm
 * client takes button presses/releases for one virtual console and hands them
 * to the kernel (TIOCLINUX / TIOCL_SELMOUSEREPORT), which turns them into
 * ESC [ M b x y reports - only while the program on that console has mouse
 * reporting switched on.  Used by the Hamster Linux login screen.
 *
 * usage: hamster-gpm-report VC        (must run as root)
 *
 * Built without libc (raw i386 system calls), works on i486.
 */
typedef unsigned short u16;

#define SYS_exit     1
#define SYS_read     3
#define SYS_write    4
#define SYS_open     5
#define SYS_close    6
#define SYS_getpid  20
#define SYS_ioctl   54
#define SYS_nanosleep 162
#define SYS_socketcall 102

static long sc(long n, long a, long b, long c)
{
    long r;
    __asm__ volatile ("int $0x80" : "=a"(r) : "0"(n), "b"(a), "c"(b), "d"(c) : "memory");
    return r;
}

struct gpm_connect { u16 eventMask, defaultMask, minMod, maxMod; int pid; int vc; };
struct gpm_event {
    unsigned char buttons, modifiers;
    u16 vc;
    short dx, dy, x, y;
    int type, clicks, margin;
    short wdx, wdy;
};

#define GPM_MOVE 1
#define GPM_DRAG 2
#define GPM_DOWN 4
#define GPM_UP   8
#define GPM_HARD 256
#define GPM_B_RIGHT  1
#define GPM_B_MIDDLE 2
#define GPM_B_LEFT   4

static int readn(int fd, void *buf, int n)
{
    char *p = buf; int got = 0;
    while (got < n) {
        long r = sc(SYS_read, fd, (long)(p + got), n - got);
        if (r <= 0) return -1;
        got += r;
    }
    return got;
}

static void report(int tty, int butt, int x, int y)
{
    unsigned char b[1 + 10];
    u16 v[5];
    int i;
    v[0] = x; v[1] = y; v[2] = x; v[3] = y; v[4] = 16 + butt;   /* TIOCL_SELMOUSEREPORT */
    b[0] = 2;                                                    /* TIOCL_SETSEL */
    for (i = 0; i < 10; i++) b[1 + i] = ((unsigned char *)v)[i];
    sc(SYS_ioctl, tty, 0x541C /* TIOCLINUX */, (long)b);
}

static int connect_gpm(int vc)
{
    struct { u16 family; char path[108]; } sa;
    const char *p = "/dev/gpmctl";
    long args[3];
    struct gpm_connect c;
    int fd, i;

    args[0] = 1; args[1] = 1; args[2] = 0;                       /* AF_UNIX, SOCK_STREAM */
    fd = sc(SYS_socketcall, 1 /* SOCKET */, (long)args, 0);
    if (fd < 0) return -1;
    sa.family = 1;
    for (i = 0; p[i]; i++) sa.path[i] = p[i];
    sa.path[i] = 0;
    args[0] = fd; args[1] = (long)&sa; args[2] = 2 + i + 1;
    if (sc(SYS_socketcall, 3 /* CONNECT */, (long)args, 0) < 0) { sc(SYS_close, fd, 0, 0); return -1; }
    c.eventMask = GPM_DOWN | GPM_UP;
    c.defaultMask = GPM_MOVE | GPM_HARD;    /* gpm keeps drawing the pointer */
    c.minMod = 0; c.maxMod = 0xffff;
    c.pid = sc(SYS_getpid, 0, 0, 0);
    c.vc = vc;
    if (sc(SYS_write, fd, (long)&c, sizeof c) != sizeof c) { sc(SYS_close, fd, 0, 0); return -1; }
    return fd;
}

void _start_c(int argc, char **argv)
{
    char dev[16] = "/dev/tty";
    int vc = 0, i, tty, fd;
    struct gpm_event e;
    struct { long s, ns; } ts = { 1, 0 };

    if (argc < 2) sc(SYS_exit, 2, 0, 0);
    for (i = 0; argv[1][i] >= '0' && argv[1][i] <= '9'; i++) vc = vc * 10 + argv[1][i] - '0';
    if (vc < 1 || vc > 63) sc(SYS_exit, 2, 0, 0);
    for (i = 0; argv[1][i] && i < 3; i++) dev[8 + i] = argv[1][i];
    dev[8 + i] = 0;
    tty = sc(SYS_open, (long)dev, 2 /* O_RDWR */ | 0400 /* O_NOCTTY */, 0);
    if (tty < 0) sc(SYS_exit, 1, 0, 0);

    for (;;) {
        /* gpm can be restarted (new screen size) - reconnect */
        while ((fd = connect_gpm(vc)) < 0) sc(SYS_nanosleep, (long)&ts, 0, 0);
        while (readn(fd, &e, sizeof e) == sizeof e) {
            int b;
            if (e.type & GPM_DOWN) {
                if (e.buttons & GPM_B_LEFT) b = 0;
                else if (e.buttons & GPM_B_MIDDLE) b = 1;
                else if (e.buttons & GPM_B_RIGHT) b = 2;
                else continue;
                report(tty, b, e.x, e.y);
            } else if (e.type & GPM_UP) {
                report(tty, 3, e.x, e.y);
            }
        }
        sc(SYS_close, fd, 0, 0);
        sc(SYS_nanosleep, (long)&ts, 0, 0);
    }
}

__asm__(
    ".globl _start\n"
    "_start:\n"
    "  xorl %ebp, %ebp\n"
    "  movl (%esp), %eax\n"
    "  leal 4(%esp), %ecx\n"
    "  andl $-16, %esp\n"
    "  subl $8, %esp\n"
    "  pushl %ecx\n"
    "  pushl %eax\n"
    "  call _start_c\n"
    "  hlt\n");
