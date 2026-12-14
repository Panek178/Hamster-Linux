/* hamster-media: jeden program, trzy nazwy (media, draw, hfm) */
#include "hm.h"
#include <string.h>
#include <stdlib.h>
#include <signal.h>

static void bye(int s) { t_end(); signal(s, SIG_DFL); raise(s); }

int main(int argc, char **argv)
{
    const char *n = strrchr(argv[0], '/');
    n = n ? n + 1 : argv[0];
    signal(SIGTERM, bye); signal(SIGHUP, bye); signal(SIGSEGV, bye);
    if (argc > 1 && argv[1][0] == '-' && argv[1][1] == '-' && strcmp(argv[1], "--help")) return cli_main(argc, argv);
    if (!strcmp(n, "draw")) return draw_main(argc, argv);
    if (!strcmp(n, "hfm")) return hfm_main(argc, argv);
    if (!strcmp(n, "media")) return media_main(argc, argv);
    if (argc > 1 && !strcmp(argv[1], "draw")) return draw_main(argc - 1, argv + 1);
    if (argc > 1 && !strcmp(argv[1], "hfm")) return hfm_main(argc - 1, argv + 1);
    if (argc > 1 && !strcmp(argv[1], "media")) return media_main(argc - 1, argv + 1);
    return media_main(argc, argv);
}
