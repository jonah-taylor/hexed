#include "app.h"

#include "client.h"
#include "server.h"
#include "utils/clipboard.h"
#include "utils/list.h"
#include "utils/term.h"
#include "utils/xmem.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/ioctl.h>

static void freeApp(App *app);
static int tryCmd(App *app, Cmd *cmd);
static void
drawAllTilesOnFrame(App *app, char *cmd_str);

enum CmdStat {
    USED,
    RERUN,
    INCOMPLETE,
    QUIT,
};
typedef enum CmdStat CmdStat;

int
main(int argc, char *argv[])
{
    App *app;
    char lbufs_name[64];
    char cmd_str[1024];
    CmdStat cmdstat;
    int i, isnum_arg1;

    // if the first arg is a number run the client program
    if (argc > 1) {
        isnum_arg1 = 1;

        for (i = 0; i < (int)strlen(argv[1]); i++) {
            if (!isdigit(argv[1][i]))
                isnum_arg1 = 0;
        }
        if (isnum_arg1) {
            client(
                atoi(argv[1]) + SERVER_BASE_PORT,
                argc - 2,
                (argv + 2)
            );
            return 0;
        }
    }

    app = xmalloc(sizeof(*app));
    *app = (App){
        .mode = EDITING,
        .refr_bufs = 1,
        .fd = -1,
        .port = -1,
        .search_str = xstrdup(""),

        .cg = initCmdGen(),
        .lbufs = initLBuf(),
        .frame = initFrame(),
        .tiler = NULL,
    };

    // fills the fd and port fields
    if (startServer(&app->fd, &app->port) < 0) {
        freeApp(app);
        return 0;
    }

    sprintf(lbufs_name, "BUFFERS");
    lbPush(app->lbufs, initBuf(lbufs_name));

    app->tiler = initTiler(app->lbufs->items[0]);

    // attach extra args as buffers
    if (argc > 1)
        client(app->port, argc - 1, (argv + 1));

    if (enableRaw()) {
        perror("raw mode");
        exit(1);
    }
    enterAltScreen();
    clearScreen();

    for (;;) {
        flushServer(app);

        if (app->refr_bufs) {
            loadBufList(app->lbufs->items[0], app->lbufs);
            app->refr_bufs = 0;
        }

        reszFrame(app->frame, getTermSz());

        if (app->cg->curr.num == 0)
            snprintf(cmd_str, sizeof(cmd_str), "%s", app->cg->curr.keys);
        else
            snprintf(cmd_str, sizeof(cmd_str), "%d%s",
                    app->cg->curr.num, app->cg->curr.keys);

        mvAllCursInBounds(app->tiler);
        drawAllTilesOnFrame(app, cmd_str);
        drawFrame(app->frame);
        updateCurs(getSel(app->tiler));
        fflush(stdout);

        getchForCmd(app->cg, app->mode == TYPING);
        do {
            cmdstat = tryCmd(app, &app->cg->curr);
            if (cmdstat == USED) {
                for (i = 1; i < app->cg->curr.num; i++)
                    cmdstat = tryCmd(app, &app->cg->curr);

                if (app->mode == EDITING)
                    pushUndo(
                        getSel(app->tiler)->buf,
                        getSel(app->tiler)->curs,
                        1
                    );

                usedCmd(app->cg);

            } else if (cmdstat == QUIT)
                goto cleanup;
        } while (cmdstat == RERUN);
    }

cleanup:
    freeApp(app);
    exitAltScreen();
    disableRaw();
    return 0;
}

static int
tryCmd(App *app, Cmd *c)
{
    Cmd cmd_copy;
    Cursor save_curs;
    Tile *tile;
    char key, *str;
    int idx, n, cap;

    tile = getSel(app->tiler);

    if (c->klen == 0) {
        return INCOMPLETE;
    }
    key = c->keys[0];

    // mode agnostic
    switch (key) {

    case '\t':
        app->mode = EDITING;
        setCursBlock();
        return USED;

    case '\x08': // backspace
    case '\x7f':
        if (app->mode == LNHIGHLIGHT || app->mode == CHHIGHLIGHT)
            tryCmd(app, &(Cmd){.keys = "d", .klen = 1, .num = 0});
        else
            typeBksp(tile);
        return USED;

    case '\r':
    case '\n':
        if ((idx = typeEnter(tile)) && idx < app->lbufs->len) {
            saveCursToBkCv(tile);
            tile->buf = app->lbufs->items[idx];
            *tile->curs = getCursFromBkCv(tile);
        }
        return USED;

    case '\x1b': // arrow keys
        if (c->klen < 3)
            return USED;
        key = c->keys[2];
        switch (key) {
        case 'A':
            rmLnIfSpaces(tile);
            mvUp(tile);
            return USED;
        case 'B':
            rmLnIfSpaces(tile);
            mvDown(tile);
            return USED;
        case 'C':
            mvRight(tile);
            return USED;
        case 'D':
            mvLeft(tile);
            return USED;
        case '1': // CTRL+i
            if (c->klen < 8)
                return USED;
            if (strncmp((c->keys + 3), "05;5u", 5) == 0) {
                typeTab(tile);
                return USED;
            }
        }
    }


    // typing
    if (app->mode == TYPING) {
        if (key >= 0x01 && key <= 0x1A) { // ctrl codes
            c->klen = 0;
            return INCOMPLETE;
        }
        typeChar(tile, key);
        *c = (Cmd){0};
        return USED;
    }

    // editing/resizing
    switch(key) {

    case 'a': *c = app->cg->prev; return RERUN;

    case 'b':
        if (c->num == 0)
            app->refr_bufs = 1;
        saveCursToBkCv(tile);
        tile->buf = app->lbufs->items[c->num];
        *tile->curs = getCursFromBkCv(tile);
        return USED;

    case 'c':
        if (app->mode == CHHIGHLIGHT || app->mode == LNHIGHLIGHT) {
            str = strFromHL(tile, app->mode);
            writeToClipboard(str);
            free(str);
            tryCmd(app, &(Cmd){.keys = "d", .klen = 1, .num = 0});
            return USED;
        }

        if (c->klen == 1) return INCOMPLETE;
        key = c->keys[1];
        save_curs = *tile->curs;
        switch (key) {

        case 'c':
            tryCmd(app, &(Cmd){.keys = "V", .klen = 1, .num = 0});
            tryCmd(app, &(Cmd){.keys = "y", .klen = 1, .num = 0});
            break;

        case 'h':
            tryCmd(app, &(Cmd){.keys = "v", .klen = 1, .num = 0});
            tile->curs->ch = 0;
            tryCmd(app, &(Cmd){.keys = "y", .klen = 1, .num = 0});
            break;

        case 'l':
            tryCmd(app, &(Cmd){.keys = "v", .klen = 1, .num = 0});
            tryCmd(app, &(Cmd){.keys = "O", .klen = 1, .num = 0});
            tryCmd(app, &(Cmd){.keys = "y", .klen = 1, .num = 0});
            break;

        case 'j':
            mvDown(tile);
            tryCmd(app, &(Cmd){.keys = "V", .klen = 1, .num = 0});
            tryCmd(app, &(Cmd){.keys = "y", .klen = 1, .num = 0});
            break;

        case 'k':
            mvUp(tile);
            tryCmd(app, &(Cmd){.keys = "V", .klen = 1, .num = 0});
            tryCmd(app, &(Cmd){.keys = "y", .klen = 1, .num = 0});
            break;

        case 'w':
            app->mode = CHHIGHLIGHT;
            tryCmd(app, &(Cmd){.keys = "w", .klen = 1, .num = 0});
            tryCmd(app, &(Cmd){.keys = "y", .klen = 1, .num = 0});
            break;
        }

        *tile->curs = save_curs;

        if (c->keys[1] == 'c')
            c->keys[1] = 'd';
        c->keys[0] = 'd';
        return RERUN;

    case 'C': rotTilesCW(app->tiler); return USED;

    case 'd':
        if (app->mode == CHHIGHLIGHT) {
            swapCursToBot(tile->curs);
            while (tile->curs->ln > tile->curs->vln)
                typeBksp(tile);
            while (tile->curs->ch > tile->curs->vch)
                typeBksp(tile);
            app->mode = EDITING;
            setCursBlock();
            return USED;
        }

        if (app->mode == LNHIGHLIGHT) {
            swapCursToTop(tile->curs);
            for (idx = tile->curs->vln - tile->curs->ln + 1; idx > 0; idx--)
                rmLn(tile);
            app->mode = EDITING;
            setCursBlock();
            return USED;
        }

        if (c->klen == 1) return INCOMPLETE;
        if (c->num == 0) c->num = 1;

        key = c->keys[1];
        switch (key) {
        case 'd': rmLn(tile); return USED;
        case 'h': rmLnBeforeCurs(tile); return USED;
        case 'l': rmLnAfterCurs(tile); return USED;
        case 'j': rmLnBelow(tile); return USED;
        case 'k': rmLnAbove(tile); return USED;
        case 'n': rmAppendBelow(tile); return USED;
        case 'N': rmAppendAbove(tile); return USED;
        case 'w':
            app->mode = CHHIGHLIGHT;
            tryCmd(app, &(Cmd){.keys = "w", .klen = 1, .num = 0});
            tryCmd(app, &(Cmd){.keys = "d", .klen = 1, .num = 0});
            return USED;
        default: shiftKeysLeft(app->cg, c->klen - 1); return RERUN;
        }

    case 'D': rmSel(app->tiler); return USED;

    case 'f':
        app->cg->raw_input = true;
        if (c->klen < 3) return INCOMPLETE;
        if (c->num == 0) c->num = 1;
        switch (c->keys[1]) {
            case 'h': mvToFirstKeyLeft(tile, c->keys[2]); return USED;
            case 'l': mvToFirstKeyRight(tile, c->keys[2]); return USED;
            default: shiftKeysLeft(app->cg, c->klen - 1);
                app->cg->raw_input = false; return RERUN;
        }

    case 'F':
        clearPrevFrame(app->frame);
        return USED;

    case 'g':
        if (c->num <= 0)
            tile->curs->ln = 0;
        else
            tile->curs->ln = c->num - 1;
        return USED;

    case 'G':
        if (c->num > app->tiler->ts_len) {
            app->tiler->sel_idx = app->tiler->ts_len - 1;
            return USED;
        }

        if (c->num <= 0) {
            app->tiler->sel_idx = 0;
            return USED;
        }

        app->tiler->sel_idx = c->num - 1;
        return USED;

    case 'h': (app->mode == RESIZING) ?
              reszSel(app->tiler, LEFT, true) : mvLeft(tile);
        return USED;

    case 'H': selTileInCursDir(app->tiler, LEFT); return USED;

    case 'i': mvFastLeft(tile); return USED;

    case 'I': mvFullLeft(tile); return USED;

    case 'j':
        if (app->mode == RESIZING)
            reszSel(app->tiler, DOWN, true);
        else {
            rmLnIfSpaces(tile);
            mvDown(tile);
        }
        return USED;

    case 'J': selTileInCursDir(app->tiler, DOWN); return USED;

    case 'k':
        if (app->mode == RESIZING)
            reszSel(app->tiler, UP, true);
        else {
            rmLnIfSpaces(tile);
            mvUp(tile);
        }
        return USED;

    case 'K': selTileInCursDir(app->tiler, UP); return USED;

    case 'l': (app->mode == RESIZING) ?
            reszSel(app->tiler, RIGHT, true) : mvRight(tile);
        return USED;

    case 'L': selTileInCursDir(app->tiler, RIGHT); return USED;

    case 'm':
        rmLnIfSpaces(tile);
        for (idx = 0; idx < 10; idx++)
            tryCmd(app, &(Cmd){.keys = {'j'}, .klen = 1, .num = 0});
        return USED;
    case 'M':
        rmLnIfSpaces(tile);
        for (idx = 0; idx < 10; idx++)
            tryCmd(app, &(Cmd){.keys = {'k'}, .klen = 1, .num = 0});
        return USED;

    case 'n': newLnBelow(tile); return USED;

    case 'N': newLnAbove(tile); return USED;

    case 'o': mvFastRight(tile); return USED;

    case 'O': mvFullRight(tile); return USED;

    case 'p':
        tile->buf->saved = false;
        save_curs = *tile->curs;
        if (c->num == 0) c->num = 1;
        if (app->mode == CHHIGHLIGHT || app->mode == LNHIGHLIGHT)
            tryCmd(app, &(Cmd){.keys = {'d'}, .klen = 1, .num = 0});
        cap = 8;
        str = xmalloc(cap);
        n = readClipboardInto(&str, &cap);

        if (n >= 4 && strncmp(str, "    ", 4) == 0)
            rmLnIfSpaces(tile);

        app->mode = TYPING;
        for (idx = 0; idx < n; idx++) {
            if (str[idx] == '\t') {
                tryCmd(app, &(Cmd){.keys = {'\x1b', '[', '1', '0', '5', ';', '5', 'u'}, .klen = 8, .num = 0});
            } else {
                tryCmd(app, &(Cmd){.keys = {str[idx]}, .klen = 1, .num = 0});
            }

            if (str[idx] == '\n')
                while (tile->curs->ch != 0)
                    typeBksp(tile);
        }
        free(str);
        app->mode = EDITING;

        return USED;

    case 'q':
        if (c->klen == 1) return INCOMPLETE;
        key = c->keys[1];
        switch (key) {
        case 'q': return QUIT;
        default: shiftKeysLeft(app->cg, c->klen - 1); return RERUN;
        }

    case 'r':
        popRedo(tile->buf, tile->curs); 
        tile->buf->saved = false;
        return USED;

    case 'R': app->mode = (app->mode == RESIZING) ? EDITING : RESIZING; return USED;

    case 's':
        app->cg->raw_input = true;
        if (c->klen == 1) return INCOMPLETE;
        cmd_copy = *c;
        shiftKeysLeft(app->cg, 1);
        rmNextCh(tile);
        app->mode = TYPING;
        tryCmd(app, &app->cg->curr);
        *c = cmd_copy;
        app->mode = EDITING;
        mvLeft(tile);
        return USED;

    case 'S':
        if (c->klen == 1) return INCOMPLETE;
        key = c->keys[1];

        switch(key) {
        case 'h': swapCursDir(app->tiler, LEFT); return USED;
        case 'j': swapCursDir(app->tiler, DOWN); return USED;
        case 'k': swapCursDir(app->tiler, UP); return USED;
        case 'l': swapCursDir(app->tiler, RIGHT); return USED;
        default: shiftKeysLeft(app->cg, c->klen - 1); return RERUN;
        }

    case 't':
        if (c->klen == 1)
            return INCOMPLETE;
        key = c->keys[1];
        switch(key) {
        case 'h': newTile(app->tiler, LEFT, app->lbufs->items[0]); return USED;
        case 'j': newTile(app->tiler, DOWN, app->lbufs->items[0]); return USED;
        case 'k': newTile(app->tiler, UP, app->lbufs->items[0]); return USED;
        case 'l': newTile(app->tiler, RIGHT, app->lbufs->items[0]); return USED;
        default: shiftKeysLeft(app->cg, c->klen - 1); return RERUN;
        }

    case 'u':
        popUndo(tile->buf, tile->curs);
        tile->buf->saved = false;
        return USED;

    case 'v':
        app->mode = CHHIGHLIGHT;
        tile->curs->vln = tile->curs->ln;
        tile->curs->vch = tile->curs->ch;
        setCursSolidBar();
        return USED;

    case 'V':
        app->mode = LNHIGHLIGHT;
        tile->curs->vln = tile->curs->ln;
        tile->curs->vch = tile->curs->ch;
        setCursBlock();
        return USED;

    case 'w':
        app->mode = CHHIGHLIGHT;
        mvFastRight(tile);
        mvFastLeft(tile);
        tile->curs->vln = tile->curs->ln;
        tile->curs->vch = tile->curs->ch;
        mvFastRight(tile);
        return USED;

    case 'x':
        rmNextCh(tile);
        return USED;

    case 'y':
        str = strFromHL(tile, app->mode);
        writeToClipboard(str);
        free(str);
        app->mode = EDITING;
        setCursBlock();
        return USED;

    case 'z':
        if (c->klen == 1)
            return INCOMPLETE;
        key = c->keys[1];

        switch (key) {
        case 's':
            app->cg->raw_input = true;
            save_curs = *tile->curs;
            if (c->klen == 2) {
                if (app->mode == LNHIGHLIGHT
                        || app->mode == CHHIGHLIGHT) {
                    swapCursToTop(tile->curs);
                    c->klen = sprintf(c->keys, "zsed %d,%ds",
                            tile->curs->ln + 1, tile->curs->vln + 1);
                } else {
                    c->klen = sprintf(c->keys, "zsed s");
                }
            }
            *tile->curs = save_curs;
            if (c->keys[c->klen - 1] != '\n') {
                // if backspace
                if (c->keys[c->klen - 1] == '\t') {
                    c->keys[0] = '\0';
                    c->klen = 0;
                    app->cg->raw_input = false;
                    return INCOMPLETE;
                }
                if (c->keys[c->klen - 1] == '\x08' || c->keys[c->klen - 1] == '\x7f') {
                    c->keys[c->klen - 1] = '\0';
                    c->keys[c->klen - 2] = '\0';
                    c->klen -= 2;
                    if (c->klen == 1) {
                        app->cg->raw_input = false;
                        c->keys[0] = '\0';
                        c->klen = 0;
                    }
                }
                return INCOMPLETE;
            }
            c->keys[c->klen - 1] = '\0';
            str = xmalloc(255 * sizeof(char));
            c->klen = snprintf(str, 255, "sed -E '%s'", c->keys + 5);
            runCmdOnBuf(tile->buf, str);
            free(str);
            tile->buf->saved = false;
            return USED;

        default: shiftKeysLeft(app->cg, c->klen - 1); return RERUN;
        }

    case ';':
        app->refr_bufs = 1;
        if (strncmp(tile->buf->name,
                BUF_OF_BUFS_NM,
                strlen(BUF_OF_BUFS_NM)) == 0) {
            if (app->mode == LNHIGHLIGHT || app->mode == CHHIGHLIGHT) {
                save_curs = *tile->curs;
                swapCursToTop(tile->curs);
                for (; tile->curs->ln <= tile->curs->vln; tile->curs->ln++)
                    saveBufWithSpaces(app->lbufs->items[tile->curs->ln + 1]);
                *tile->curs = save_curs;
                return USED;
            }
            saveBufWithSpaces(app->lbufs->items[tile->curs->ln + 1]);
            return USED;
        }

        saveBufWithSpaces(tile->buf);
        return USED;

    case ':':
        app->refr_bufs = 1;

        // saving buffers in buffers list
        if (strncmp(tile->buf->name,
                BUF_OF_BUFS_NM,
                strlen(BUF_OF_BUFS_NM)) == 0) {
            if (app->mode == LNHIGHLIGHT || app->mode == CHHIGHLIGHT) {
                save_curs = *tile->curs;
                swapCursToTop(tile->curs);
                for (; tile->curs->ln <= tile->curs->vln; tile->curs->ln++)
                    saveBufWithTabs(app->lbufs->items[tile->curs->ln + 1]);
                *tile->curs = save_curs;
                return USED;
            }
            saveBufWithTabs(app->lbufs->items[tile->curs->ln + 1]);
            return USED;
        }

        saveBufWithTabs(tile->buf);
        return USED;

    case ' ':
        if (app->mode == CHHIGHLIGHT || app->mode == LNHIGHLIGHT)
            tryCmd(app, &(Cmd){.keys = {'d'}, .klen = 1, .num = 0});
        app->mode = TYPING; setCursBar();
        return USED;

    case '/':
        app->cg->raw_input = true;
        app->search_all = false;
        if (c->keys[c->klen - 1] != '\n') {

            // check for tab exiting
            if (c->keys[c->klen - 1] == '\t') {
                c->keys[0] = '\0';
                c->klen = 0;
                app->cg->raw_input = false;
                return INCOMPLETE;
            }

            // handle backspace
            if (c->keys[c->klen - 1] == '\x08'
                    || c->keys[c->klen - 1] == '\x7f') {
                c->keys[c->klen - 1] = '\0';
                c->keys[c->klen - 2] = '\0';
                c->klen -= 2;
                if (c->klen == 0) {
                    app->cg->raw_input = false;
                }
            }
            return INCOMPLETE;
        }

        saveCursToBkCv(tile);
        c->keys[c->klen - 1] = '\0';
        free(app->search_str);
        app->search_str = xstrdup(c->keys + 1);
        c->keys[c->klen - 1] = '\n';
        tryCmd(app, &(Cmd){.keys = {'.'}, .klen = 1, .num = 0});
        return USED;

    case '?':
        app->cg->raw_input = true;
        app->search_all = true;
        if (c->keys[c->klen - 1] != '\n') {

            // check for tab exiting
            if (c->keys[c->klen - 1] == '\t') {
                c->keys[0] = '\0';
                c->klen = 0;
                app->cg->raw_input = false;
                return INCOMPLETE;
            }

            // handle backspace
            if (c->keys[c->klen - 1] == '\x08'
                    || c->keys[c->klen - 1] == '\x7f') {
                c->keys[c->klen - 1] = '\0';
                c->keys[c->klen - 2] = '\0';
                c->klen -= 2;
                if (c->klen == 0) {
                    app->cg->raw_input = false;
                }
            }
            return INCOMPLETE;
        }

        saveCursToBkCv(tile);
        c->keys[c->klen - 1] = '\0';
        free(app->search_str);
        app->search_str = xstrdup(c->keys + 1);
        c->keys[c->klen - 1] = '\n';
        tryCmd(app, &(Cmd){.keys = {'.'}, .klen = 1, .num = 0});
        return USED;

    case ',':
        if (app->search_all) {
            for (idx = 0; idx < app->lbufs->len; idx++)
                if (app->lbufs->items[idx] == tile->buf)
                    break;
            n = idx;

            save_curs = *tile->curs;
            do {
                if (mvToPrevStr(tile, app->search_str)) {
                    idx -= 1;
                    tile->buf = app->lbufs->items[(idx + app->lbufs->len) % app->lbufs->len];
                    tile->curs->ln = tile->buf->lns->len - 1;
                    mvFullRight(tile);
                } else {
                    break;
                }
            } while (idx != n - app->lbufs->len);

            if (idx == n - app->lbufs->len)
                *tile->curs = save_curs;

        } else {
            mvToPrevStr(tile, app->search_str); return USED;
        }
        return USED;

    case '.':
        if (app->search_all) {
            for (idx = 0; idx < app->lbufs->len; idx++) {
                if (app->lbufs->items[idx] == tile->buf)
                    break;
            }
            n = idx;

            save_curs = *tile->curs;
            do {
                if (mvToNextStr(tile, app->search_str)) {
                    idx += 1;
                    tile->curs->ln = 0;
                    tile->curs->ch = 0;
                    tile->buf = app->lbufs->items[(idx + app->lbufs->len) % app->lbufs->len];
                } else {
                    break;
                }
            } while (idx != n + app->lbufs->len);

            if (idx == n + app->lbufs->len)
                *tile->curs = save_curs;

        } else {
            mvToNextStr(tile, app->search_str); return USED;
        }
        return USED;

    case '<':
        tile->buf->saved = false;
        if (app->mode == LNHIGHLIGHT || app->mode == CHHIGHLIGHT) {
            save_curs = *tile->curs;
            swapCursToTop(tile->curs);
            for (; tile->curs->ln <= tile->curs->vln; tile->curs->ln++)
                unindentLnFront(tile);
            *tile->curs = save_curs;
            setCursBlock();
            return USED;
        }
        unindentLnFront(tile);
        return USED;

    case '>':
        tile->buf->saved = false;
        if (app->mode == LNHIGHLIGHT || app->mode == CHHIGHLIGHT) {
            save_curs = *tile->curs;
            swapCursToTop(tile->curs);
            for (; tile->curs->ln <= tile->curs->vln; tile->curs->ln++)
                indentLnFront(tile);
            setCursBlock();
            *tile->curs = save_curs;
            return USED;
        }
        indentLnFront(tile);
        return USED;

    case '|':
        app->cg->raw_input = true;
        if (c->keys[c->klen - 1] != '\n') {
            // if backspace
            if (c->keys[c->klen - 1] == '\t') {
                c->keys[0] = '\0';
                c->klen = 0;
            }
            if (c->keys[c->klen - 1] == '\x08'
                    || c->keys[c->klen - 1] == '\x7f') {
                c->keys[c->klen - 1] = '\0';
                c->keys[c->klen - 2] = '\0';
                c->klen -= 2;
                if (c->klen == 0) {
                    app->cg->raw_input = false;
                }
            }
            return INCOMPLETE;
        }

        c->keys[c->klen - 1] = '\0';
        runCmdOnBuf(tile->buf, c->keys + 1);
        tile->buf->saved = false;
        return USED;

    case '(':
        gotoStartOfBlock(tile, '(', ')'); return USED;
    case ')':
        gotoEndOfBlock(tile, '(', ')'); return USED;
    case '{':
        gotoStartOfBlock(tile, '{', '}'); return USED;
    case '}':
        gotoEndOfBlock(tile, '{', '}'); return USED;
    case '[':
        gotoStartOfBlock(tile, '[', ']'); return USED;
    case ']':
        gotoEndOfBlock(tile, '[', ']'); return USED;

    case 0x1A: // CTRL+Z
        exitAltScreen();
        fflush(stdout);

        disableRaw();
        if (kill(0, SIGTSTP) != 0)
            return QUIT;
        enableRaw();

        enterAltScreen();
        clearPrevFrame(app->frame);
        return USED;

    case 0x1F: // CTRL+/
        tile->buf->saved = false;
        if (app->mode == LNHIGHLIGHT
                || app->mode == CHHIGHLIGHT) {
            save_curs = *tile->curs;
            swapCursToTop(tile->curs);
            for (; tile->curs->ln <= tile->curs->vln; tile->curs->ln++)
                toglCmntLnFront(tile);
            setCursBlock();
            *tile->curs = save_curs;
            return USED;
        }
        toglCmntLnFront(tile);
        return USED;

    case '!':
        tryCmd(app, &(Cmd){.keys = "G", .klen = 1, .num = 1});
        return USED;
    case '@':
        tryCmd(app, &(Cmd){.keys = "G", .klen = 1, .num = 2});
        return USED;
    case '#':
        tryCmd(app, &(Cmd){.keys = "G", .klen = 1, .num = 3});
        return USED;
    case '$':
        tryCmd(app, &(Cmd){.keys = "G", .klen = 1, .num = 4});
        return USED;
    case '%':
        tryCmd(app, &(Cmd){.keys = "G", .klen = 1, .num = 5});
        return USED;
    case '^':
        tryCmd(app, &(Cmd){.keys = "G", .klen = 1, .num = 6});
        return USED;
    case '&':
        tryCmd(app, &(Cmd){.keys = "G", .klen = 1, .num = 7});
        return USED;
    case '*':
        tryCmd(app, &(Cmd){.keys = "G", .klen = 1, .num = 8});
        return USED;


    default: shiftKeysLeft(app->cg, c->klen); return INCOMPLETE;
    }

    // no cmd was used
    return INCOMPLETE;
}

static void
freeApp(App *app)
{
    int i;

    free(app->search_str);
    for (i = 0; i < app->lbufs->len; i++)
        freeBuf(app->lbufs->items[i]);
    freeCmdGen(app->cg);
    freeLBuf(app->lbufs);
    freeFrame(app->frame);
    freeTiler(app->tiler);
    close(app->fd);

    free(app);
}

static void
drawAllTilesOnFrame(App *app, char *cmd_str)
{
    int i;
    Mode fm;
    char *idx_str;

    idx_str = xmalloc(100);
    for (i = 0; i < app->tiler->ts_len; i++) {
        fm = app->mode;

        // to editing if no longer on tile
        if (fm == LNHIGHLIGHT || fm == CHHIGHLIGHT) {
            if (i != app->tiler->sel_idx)
                fm = EDITING;
        }

        if (app->tiler->tiles[i]->buf->saved)
            snprintf(idx_str, 100, "C%d:T%d", app->port - SERVER_BASE_PORT, i + 1);
        else
            snprintf(idx_str, 100, "[C%d:T%d]", app->port - SERVER_BASE_PORT, i + 1);

        drawTileOnFrame(app->frame, app->tiler->tiles[i], fm, cmd_str, idx_str);
    }
    free(idx_str);
}
