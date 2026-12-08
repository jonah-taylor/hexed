#pragma once

#include <stdbool.h>

typedef struct Cmd Cmd;
struct Cmd {
    int num;
    char keys[256];
    int klen;
};

typedef struct CmdGen CmdGen;
struct CmdGen {
    Cmd prev;
    Cmd curr;
    bool raw_input;
};

CmdGen *initCmdGen();
void freeCmdGen(CmdGen *cg);

void getchForCmd(CmdGen *cg, bool is_typing_mode);
void shiftKeysLeft(CmdGen *cg, int i);
void usedCmd(CmdGen *cg);
