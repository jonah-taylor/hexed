#pragma once

#include <stdbool.h>

#include "cmd.h"
#include "frame.h"
#include "tiler.h"

#include "types/mode.h"

typedef struct App App;
struct App {
    Mode mode;
    int refr_bufs;
    int fd;
    int port;
    bool raw_cmd;
    bool search_all;
    char *search_str;

    CmdGen *cg;
    Frame *frame;
    LBuf *lbufs;
    Tiler *tiler;
};
