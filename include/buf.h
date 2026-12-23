#pragma once

#include "cursor.h"
#include "utils/list.h"

#include <stdbool.h>

#define BUF_OF_BUFS_NM "BUFFERS"

DEF_LIST(LCh, char, lch)
DEF_LIST(LLCh, LCh*, llch)

typedef struct Dif Dif;
struct Dif {
    int ln_sidx;
    int ln_eidx;
    LLCh *lns;
    Cursor *curs;
};

DEF_LIST(LDif, Dif*, ld)

typedef struct Buf Buf;
struct Buf {
    char *name;
    bool saved;
    LLCh *lns;
    LLCh *snapshot;
    LDif *undo;
    LDif *redo;
};

DEF_LIST(LBuf, Buf*, lb)

Buf* initBuf(const char *name);
void freeBuf(Buf *buf);

void loadFile(Buf *buf, char *fname);
void loadBufList(Buf *buf, LBuf *lbuf);

void pushUndo(Buf *buf, Cursor *curs, int clear_redo);
void popUndo(Buf *buf, Cursor *curs);

void popRedo(Buf *buf, Cursor *curs);
void clearRedo(Buf *buf);

void saveBufWithSpaces(Buf *buf);
void saveBufWithTabs(Buf *buf);

void runCmdOnBuf(Buf *buf, char *cmd);