/* GOG's offline installer of the game unpacked into a folder: gog-unpack SETUP.exe FOLDER
 * (tools/mac-app.sh builds and calls it). The launcher does the same by itself. */
#include <stdio.h>

#include "../runtime/inno.h"

static void progress(uint64_t done, uint64_t total)
{
    static int last = -1;
    int now = total ? (int)(done * 100 / total) : 0;
    if (now != last)
        printf("\r%3d %%", last = now), fflush(stdout);
}

int main(int argc, char **argv)
{
    char err[600] = "";
    if (argc != 3) {
        fprintf(stderr, "usage: gog-unpack SETUP.exe FOLDER\n");
        return 2;
    }
    if (!inno_unpack(argv[1], argv[2], progress, err, sizeof err)) {
        fprintf(stderr, "\n%s\n", err);
        return 1;
    }
    puts("");
    return 0;
}
