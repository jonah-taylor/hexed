#pragma once

#include "xmem.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline int
writeToClipboard(char *str)
{
    FILE *f;
    char *copy_pipe;
#if defined(__APPLE__)
    copy_pipe = "pbcopy";
#else
    copy_pipe = getenv("WAYLAND_DISPLAY")
            ? "wl-copy" : "xclip -selection clipboard";
#endif
    f = popen(copy_pipe, "w");
    if (!f) return 0;
    fwrite(str, 1, strlen(str), f);
    return pclose(f) == 0;
}

static inline int
readClipboardInto(char **str, int *cap)
{
    FILE *f;
    char *paste_pipe, buf[2048];
    int i, n, len;
#if defined(__APPLE__)
    paste_pipe = "pbpaste";
#else
    paste_pipe = getenv("WAYLAND_DISPLAY")
            ? "wl-paste -n" : "xclip -selection clipboard -o";
#endif
    f = popen(paste_pipe, "r");
    if (!f) return 0;

    len = 0;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        for (i = 0; i < n; i++) {
            while (len + 1 >= *cap)
                *str = xrealloc(*str, cap, sizeof(char));
            (*str)[len++] = buf[i];
        }
    }
    if (*cap > 0) (*str)[len] = '\0';

    return pclose(f) == 0 ? len : 0;
}


