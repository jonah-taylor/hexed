#pragma once

#include <signal.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include "types/rect.h"
#include "types/tab.h"

#define PERC_DENOM 1024
#define INC 32

static struct termios orig;
static int is_raw;

static inline void
clearScreen()
{
    printf("\x1b[2J");
    fflush(stdout);
}

static inline int
getch()
{
    unsigned char ch;
    if(read(STDIN_FILENO, &ch, 1) != 1)
        return -1;

    return ch;
}

static inline void
showCurs()
{
    printf("\x1b[?25h");
}

static inline void
hideCurs()
{
    printf("\x1b[?25l");
}

static inline void
setCursBar()
{
    printf("\x1b[5 q");
}

static inline void
setCursSolidBar()
{
    printf("\x1b[6 q");
}

static inline void
setCursBlock()
{
    printf("\x1b[1 q");
}

static inline void
saveCursPos()
{
    printf("\x1b[s");
}

static inline void
loadCursPos()
{
    printf("\x1b[u");
}

static inline void
enterAltScreen()
{
    printf("\x1b[?1049h");
    fflush(stdout);
}

static inline void
exitAltScreen()
{
    printf("\x1b[?1049l");
    fflush(stdout);
}

static inline void
setColors(int fg, int bg)
{
    if (fg <= 0 || bg <= 0)
        printf("\x1b[0m");
    if (fg > 0)
        printf("\033[38;5;%dm", fg);
    if (bg > 0)
        printf("\033[48;5;%dm", bg);
}

static inline void
moveCursTo(int row, int col)
{
    printf("\x1b[%d;%dH", row + 1, col + 1);
}

static inline void
drawStrAtLoc(int row, int col, const char *str)
{
    printf("\x1b[%d;%dH%s", row + 1, col + 1, str);
}

static inline Tab
getTermSz()
{
    struct winsize ws;
    // TIO (terminal io) GC (get) WINSZ (window size)
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws)
            || ws.ws_col == 0
            || ws.ws_row == 0)
        return (Tab){0, 0};

    return (Tab){ws.ws_row, ws.ws_col};
}

static inline void
disableRaw()
{
    if (!is_raw) return;

    // TC (terminal ctrl) S (set) A (attributes)
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig);
    is_raw = 0;
}

static inline void
handleDeath(int sig)
{
    // resets colors, moves back to main screen, etc
    static const char seq[] = "\x1b[0m\x1b[?25h\x1b[0 q\x1b[?1049l";

    disableRaw();
    // keep it syncronous with a single seq
    write(STDOUT_FILENO, seq, sizeof seq - 1);

    signal(sig, SIG_DFL);
    raise(sig);
}

static inline int
enableRaw()
{
    static int registered = 0;

    if (is_raw) return 0;
    if (tcgetattr(STDIN_FILENO, &orig) == -1)
        return -1;

    struct termios raw = orig;

    /*
        disable typical breaking,
        parity checking,
        stripping 8th bit,
        ctrl+s/q
        convert \r into \n before being read
    */
    raw.c_iflag &= ~(BRKINT | INPCK | ISTRIP | IXON);
    raw.c_iflag |= ICRNL;

    // disable transforming output characters like \n to \r\n
    raw.c_oflag &= ~(OPOST);

    // use 8 bit chars
    raw.c_cflag |= CS8;

    /*
        disable echo typing,
        input by lines (doesn't wait for enter/ reads each char),
        extra input processing ctrl+o/v for literal input,
        ctrl+c/z
    */
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);


    // no read timeout
    raw.c_cc[VTIME] = 0;
    // wait for minimum of 1 byte
    raw.c_cc[VMIN] = 1;

    // TC (terminal ctrl) S (set) A (attributes)
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1)
        return -1;

    is_raw = 1;

    if (!registered) {
        atexit(disableRaw);
        signal(SIGTERM, handleDeath);
        signal(SIGHUP, handleDeath);
        registered = 1;
    }
    return 0;
}

static inline int
fixedFromPercX(int x)
{
    return x * getTermSz().cols / PERC_DENOM;
}

static inline int
fixedFromPercY(int y)
{
    return y * getTermSz().rows / PERC_DENOM;
}

static inline Rect
fixedFromPercRect(Rect rect)
{
    return (Rect){
        .x1 = fixedFromPercX(rect.x1),
        .y1 = fixedFromPercY(rect.y1),
        .x2 = fixedFromPercX(rect.x2),
        .y2 = fixedFromPercY(rect.y2),
    };
}

static inline int
percFromFixedX(int x)
{
    Tab sz = getTermSz();
    if (sz.cols == 0) return 0;

    return x * PERC_DENOM / sz.cols;
}

static inline int
percFromFixedY(int y)
{
    Tab sz = getTermSz();
    if (sz.rows == 0) return 0;
    return y * PERC_DENOM / sz.rows;
}

