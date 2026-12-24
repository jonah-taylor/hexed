#include "buf.h"

#include "utils/list.h"
#include "utils/xmem.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/file.h>

#define MIN(a,b) ((a) < (b) ? (a) : (b))

static Dif* newDifOnChng(Buf *buf, Cursor *curs);
static void freeDif(Dif *dif);
static void freeLDifContents(LDif *ldif);
static int lnEq(LCh *a, LCh *b);
static void wipeBufLns(Buf *buf);
static void updateSnapshot(Buf *buf);
static char *lnsToXStr(LLCh *lns);
static void fillLnsFromFile(Buf *buf, FILE *fp);

Buf*
initBuf(const char *tmp_name)
{
    Buf *buf;

    buf = xmalloc(sizeof(Buf));
    *buf = (Buf){
        .name = xstrdup(tmp_name),
        .saved = true,
        .lns = initLLCh(),
        .snapshot = initLLCh(),
        .undo = initLDif(),
        .redo = initLDif(),
    };
    llchPush(buf->lns, initLCh());
    llchPush(buf->snapshot, initLCh());
    updateSnapshot(buf);

    return buf;
}

void
freeBuf(Buf *buf)
{
    int i;

    free(buf->name);
    for (i = 0; i < buf->lns->len; i++)
        freeLCh(buf->lns->items[i]);
    freeLLCh(buf->lns);

    for (i = 0; i < buf->snapshot->len; i++)
        freeLCh(buf->snapshot->items[i]);
    freeLLCh(buf->snapshot);

    freeLDifContents(buf->undo);
    freeLDif(buf->undo);
    freeLDifContents(buf->redo);
    freeLDif(buf->redo);

    free(buf);
}

void
loadFile(Buf *buf, char *fname)
{
    FILE *fp;

    fp = fopen(fname, "r");
    if (fp == NULL) return;

    free(buf->name);
    buf->name = xstrdup(fname);

    wipeBufLns(buf);
    fillLnsFromFile(buf, fp);

    fclose(fp);
    updateSnapshot(buf);
}

void
loadBufList(Buf *buf, LBuf *lbufs)
{
    int buf_i, b_nm_i;
    Buf *lbuf;
    char *bname;

    wipeBufLns(buf);

    if (lbufs->len <= 1) {
        llchPush(buf->lns, initLCh());
        return;
    }

    for (buf_i = 1; buf_i < lbufs->len; buf_i++) {
        llchPush(buf->lns, initLCh());
        lbuf = lbufs->items[buf_i];
        bname = lbuf->name;

        if (!lbuf->saved) {
            lchPush(buf->lns->items[buf_i - 1], '[');
            lchPush(buf->lns->items[buf_i - 1], 'u');
            lchPush(buf->lns->items[buf_i - 1], 'n');
            lchPush(buf->lns->items[buf_i - 1], 's');
            lchPush(buf->lns->items[buf_i - 1], 'a');
            lchPush(buf->lns->items[buf_i - 1], 'v');
            lchPush(buf->lns->items[buf_i - 1], 'e');
            lchPush(buf->lns->items[buf_i - 1], 'd');
            lchPush(buf->lns->items[buf_i - 1], ']');
            lchPush(buf->lns->items[buf_i - 1], ' ');
        }
        for (b_nm_i = 0; b_nm_i < (int)strlen(bname); b_nm_i++)
            lchPush(buf->lns->items[buf_i - 1], bname[b_nm_i]);
    }

}

void
pushUndo(Buf *buf, Cursor *curs, int clear_redo)
{
    Dif *dif;

    // returns on no changes
    if ((dif = newDifOnChng(buf, curs)) == 0)
        return;

    // if the undo isn't pushed from a popped redo
    if (clear_redo)
        clearRedo(buf);

    updateSnapshot(buf);
    ldPush(buf->undo, dif);
}

void
popUndo(Buf *buf, Cursor *curs)
{
    Dif *dif;
    int ln_i, ch_i;

    pushUndo(buf, curs, 1);

    if (buf->undo->len == 0) return;

    dif = ldPop(buf->undo);

    // destroy new lines
    for (ln_i = dif->ln_eidx; ln_i >= dif->ln_sidx; ln_i--) {
        freeLCh(buf->lns->items[ln_i]);
        llchRm(buf->lns, ln_i);
    }

    // replace with old lines
    for (ln_i = 0; ln_i < dif->lns->len; ln_i++) {
        llchIns(buf->lns, dif->ln_sidx + ln_i, initLCh());
        for (ch_i = 0;
                ch_i < dif->lns->items[ln_i]->len;
                ch_i++) {
            lchPush(buf->lns->items[dif->ln_sidx + ln_i],
                    dif->lns->items[ln_i]->items[ch_i]);
        }
    }

    ldPush(buf->redo, newDifOnChng(buf, dif->curs));
    *curs = *dif->curs;
    updateSnapshot(buf);
    freeDif(dif);
}

void
popRedo(Buf *buf, Cursor *curs)
{
    Dif *dif;
    int ln_i, ch_i;

    if (buf->redo->len == 0) return;

    dif = ldPop(buf->redo);

    // destroy new lines
    for (ln_i = dif->ln_eidx; ln_i >= dif->ln_sidx; ln_i--) {
        freeLCh(buf->lns->items[ln_i]);
        llchRm(buf->lns, ln_i);
    }

    // replace with old lines
    for (ln_i = 0; ln_i < dif->lns->len; ln_i++) {
        llchIns(buf->lns, dif->ln_sidx + ln_i, initLCh());
        for (ch_i = 0;
                ch_i < dif->lns->items[ln_i]->len;
                ch_i++) {
            lchPush(buf->lns->items[dif->ln_sidx + ln_i],
                    dif->lns->items[ln_i]->items[ch_i]);
        }
    }

    *curs = *dif->curs;
    pushUndo(buf, curs, 0);
    updateSnapshot(buf);
    freeDif(dif);
}

void
clearRedo(Buf *buf)
{
    freeLDifContents(buf->redo);
    buf->redo->len = 0;
}

void
saveBufWithSpaces(Buf *buf)
{
    FILE *fp;
    char *contents;

    contents = lnsToXStr(buf->lns);
    fp = fopen(buf->name, "w");
    fputs(contents, fp);
    free(contents);
    fclose(fp);
    buf->saved = true;
}

void
saveBufWithTabs(Buf *buf)
{
    FILE *fp;
    char *contents;

    LLCh *tablns;
    LCh *ln, *tabln;
    int ln_i, ch_i;

    // convert spaces into tabs
    tablns = initLLCh();
    for (ln_i = 0; ln_i < buf->lns->len; ln_i++) {

        ln = buf->lns->items[ln_i];
        tabln = initLCh();
        for (ch_i = ln->len - 1; ch_i >= 0; ch_i--) {

            // replace up to 4 spaces with a tab
            if (ch_i % 4 == 3
                    && ch_i >= 1
                    && ln->items[ch_i] == ' '
                    && ln->items[ch_i - 1] == ' ') {

                for (; ch_i > ch_i - 4
                        && ch_i >= 0
                        && ln->items[ch_i] == ' ';
                        ch_i--) {}
                ch_i++;

                lchIns(tabln, 0, '\t');

            } else {
                lchIns(tabln, 0, ln->items[ch_i]);
            }

        }
        llchPush(tablns, tabln);

    }

    contents = lnsToXStr(tablns);

    for (ln_i = 0; ln_i < tablns->len; ln_i++)
        freeLCh(tablns->items[ln_i]);
    freeLLCh(tablns);

    fp = fopen(buf->name, "w");
    fputs(contents, fp);
    free(contents);
    fclose(fp);
    buf->saved = true;
}

void
runCmdOnBuf(Buf *buf, char *cmd)
{
    int pid, in[2], out[2];
    char *msg;
    FILE *fp;

    pipe(in);
    pipe(out);

    switch(pid = fork()) {
    case 0:
        dup2(in[0], STDIN_FILENO);
        dup2(out[1], STDOUT_FILENO);

        close(in[0]);
        close(in[1]);
        close(out[0]);
        close(out[1]);

        if (execl("/bin/sh", "sh", "-c", cmd, NULL) == -1)
            exit(1);
        exit(0);

    default:
        close(in[0]);
        close(out[1]);

        msg = lnsToXStr(buf->lns);
        write(in[1], msg, strlen(msg));
        close(in[1]);

        fp = fdopen(out[0], "r");
        wipeBufLns(buf);
        fillLnsFromFile(buf, fp);

        free(msg);
        close(out[0]);
        waitpid(pid, NULL, 0);
    }
}

static Dif*
newDifOnChng(Buf *buf, Cursor *curs)
{
    Dif *dif;
    int eidx_dif, ch_i, ln_i;

    dif = xmalloc(sizeof(Dif));
    dif->ln_sidx = 0;
    dif->ln_eidx = buf->lns->len - 1;
    eidx_dif = buf->snapshot->len - buf->lns->len;

    for (dif->ln_sidx = 0;
            dif->ln_sidx < MIN(buf->lns->len, buf->snapshot->len);
            dif->ln_sidx++) {

        if (!lnEq(buf->lns->items[dif->ln_sidx],
                buf->snapshot->items[dif->ln_sidx]))
            break;
    }
    // if nothing changed there's no dif
    if (dif->ln_sidx == buf->lns->len && dif->ln_sidx == buf->snapshot->len) {
        free(dif);
        return 0;
    }

    for (dif->ln_eidx = buf->lns->len - 1;
            dif->ln_eidx >= dif->ln_sidx
            && dif->ln_eidx + eidx_dif >= dif->ln_sidx;
            dif->ln_eidx--) {
        if (!lnEq(buf->lns->items[dif->ln_eidx],
                buf->snapshot->items[dif->ln_eidx + eidx_dif]))
            break;
    }

    dif->lns = initLLCh();
    for (ln_i = dif->ln_sidx; ln_i <= dif->ln_eidx + eidx_dif; ln_i++) {
        llchPush(dif->lns, initLCh());
        for (ch_i = 0; ch_i < buf->snapshot->items[ln_i]->len; ch_i++) {
            lchPush(dif->lns->items[ln_i - dif->ln_sidx],
                    buf->snapshot->items[ln_i]->items[ch_i]);
        }
    }

    dif->curs = xmalloc(sizeof(Cursor));
    *dif->curs = *curs;

    return dif;
}

static void
freeDif(Dif *dif)
{
    int i;

    for (i = 0; i < dif->lns->len; i++)
        freeLCh(dif->lns->items[i]);
    free(dif->curs);
    freeLLCh(dif->lns);
    free(dif);
}

static void
freeLDifContents(LDif *ldif)
{
    int i;

    for (i = 0; i < ldif->len; i++) {
        freeDif(ldif->items[i]);
    }
}

static int
lnEq(LCh *a, LCh *b)
{
    if (a->len != b->len) return 0;
    return memcmp(a->items, b->items, a->len) == 0;
}

static void
updateSnapshot(Buf *buf)
{
    int ln_i, ch_i;

    for (ln_i = 0; ln_i < buf->snapshot->len; ln_i++)
        freeLCh(buf->snapshot->items[ln_i]);
    freeLLCh(buf->snapshot);

    buf->snapshot = initLLCh();
    for (ln_i = 0; ln_i < buf->lns->len; ln_i++) {
        llchPush(buf->snapshot, initLCh());
        for (ch_i = 0; ch_i < buf->lns->items[ln_i]->len; ch_i++) {
            lchPush(buf->snapshot->items[ln_i], buf->lns->items[ln_i]->items[ch_i]);
        }
    }
}

static void
wipeBufLns(Buf *buf)
{
    int i;

    for (i = 0; i < buf->lns->len; i++)
        freeLCh(buf->lns->items[i]);
    freeLLCh(buf->lns);

    buf->lns = initLLCh();
}

static char*
lnsToXStr(LLCh *lns)
{
    LCh *ln;
    char *str;
    int ln_i, len, cap;

    cap = 32;
    len = 0;
    str = malloc(cap * sizeof(char));

    for (ln_i = 0; ln_i < lns->len; ln_i++) {
        ln = lns->items[ln_i];
        while (len + ln->len + 1 >= cap)
            str = xrealloc(str, &cap, sizeof(char));
        memcpy(str + len, ln->items, ln->len);
        len += ln->len;
        str[len++] = '\n';
    }
    if (len + 1 >= cap)
        str = xrealloc(str, &cap, sizeof(char));
    str[len] = '\0';

    return str;
}

static void
fillLnsFromFile(Buf *buf, FILE *fp)
{
    int row, ch, i;

    row = 0;
    for (;;) {
        ch = fgetc(fp);
        if (ch == EOF) break;

        llchPush(buf->lns, initLCh());

        while (ch != '\n') {
            if (ch == '\t') {
                lchPush(buf->lns->items[row], ' ');
                lchPush(buf->lns->items[row], ' ');
                for (i = 0; i < 4 && buf->lns->items[row]->len % 4 != 0; i++)
                    lchPush(buf->lns->items[row], ' ');
            } else {
                lchPush(buf->lns->items[row], ch);
            }

            ch = fgetc(fp);
            if (ch == EOF) break;
        }

        if (ch == EOF) break;
        row++;
    }

    if (buf->lns->len == 0)
        llchPush(buf->lns, initLCh());
}
