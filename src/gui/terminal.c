/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/*
 * Stabilizer terminal: a minimal native QNX Screen terminal emulator.
 * Runs /bin/sh on a pseudo-terminal (devc-pty) and renders it with a 9x15 bitmap font.
 * Supports the common VT100/ANSI subset used by sh, ls, pidin, hogs, slog2info.
 *
 * Usage: stabilizer-term [-x X] [-y Y] [-w WIDTH] [-h HEIGHT] [-r SCRIPT] [-u USER]
 *   pixels; default is the bottom 300px, and with only -y it fills from Y to the bottom.
 *   -r SCRIPT  presenter mode: types each line of SCRIPT into the shell like a person.
 *              Lines starting with '#' are comments; "#pause SECONDS" waits.
 *   -u USER    run the shell as USER (needs root); the prompt shows USER@HOSTNAME.
 * The directory of this executable is prepended to PATH, so `stabilizer` runs directly.
 */
#include <errno.h>
#include <grp.h>
#include <libgen.h>
#include <limits.h>
#include <fcntl.h>
#include <pwd.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/keycodes.h>
#include <sys/wait.h>
#include <pthread.h>
#include <screen/screen.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>
#include "stabilizer.h"
#include "stabilizer_ipc.h"
#include "font9x15.h"

#define PAD      4
#define TITLE_H  20
#define MAX_COLS 256
#define MAX_ROWS 128

#define C_BG     0x0A0F18
#define C_FG     0xD8E0EA
#define C_TITLE  0x1E3A5F
#define C_TITLEF 0xE6EDF7
#define C_BORDER 0x3BA4F0
#define C_CURSOR 0x3BA4F0
#define C_TYPING 0x2A2410
#define C_GOLD   0xD4AF37

static volatile sig_atomic_t running = 1;
static void on_signal(int sig) { (void)sig; running = 0; }

typedef struct { uint32_t *px; int w, h, stride; } canvas_t;

static struct {
    char cell[MAX_ROWS][MAX_COLS];
    int cols, rows, cx, cy;
    enum { S_NORMAL, S_ESC, S_ESC_SKIP, S_CSI, S_OSC } state;
    int params[16], nparams;
    int master;
    pid_t child;
} t;

/* ---------- screen buffer ---------- */

static void clear_region(int row, int c0, int c1)
{
    for (int c = c0; c < c1 && c < t.cols; c++) t.cell[row][c] = ' ';
}

static void scroll_up(void)
{
    memmove(t.cell[0], t.cell[1], (size_t)(t.rows - 1) * MAX_COLS);
    clear_region(t.rows - 1, 0, t.cols);
}

static void newline(void)
{
    if (++t.cy >= t.rows) { t.cy = t.rows - 1; scroll_up(); }
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static int param(int i, int def) { return i < t.nparams && t.params[i] > 0 ? t.params[i] : def; }

static void csi(char final)
{
    int n = param(0, 1);
    switch (final) {
    case 'A': t.cy = clamp(t.cy - n, 0, t.rows - 1); break;
    case 'B': t.cy = clamp(t.cy + n, 0, t.rows - 1); break;
    case 'C': t.cx = clamp(t.cx + n, 0, t.cols - 1); break;
    case 'D': t.cx = clamp(t.cx - n, 0, t.cols - 1); break;
    case 'G': t.cx = clamp(n - 1, 0, t.cols - 1); break;
    case 'd': t.cy = clamp(n - 1, 0, t.rows - 1); break;
    case 'H': case 'f':
        t.cy = clamp(param(0, 1) - 1, 0, t.rows - 1);
        t.cx = clamp(param(1, 1) - 1, 0, t.cols - 1);
        break;
    case 'J': {
        int mode = t.nparams ? t.params[0] : 0;
        if (mode == 0) {
            clear_region(t.cy, t.cx, t.cols);
            for (int r = t.cy + 1; r < t.rows; r++) clear_region(r, 0, t.cols);
        } else if (mode == 1) {
            for (int r = 0; r < t.cy; r++) clear_region(r, 0, t.cols);
            clear_region(t.cy, 0, t.cx + 1);
        } else {
            for (int r = 0; r < t.rows; r++) clear_region(r, 0, t.cols);
        }
        break;
    }
    case 'K': {
        int mode = t.nparams ? t.params[0] : 0;
        if (mode == 0) clear_region(t.cy, t.cx, t.cols);
        else if (mode == 1) clear_region(t.cy, 0, t.cx + 1);
        else clear_region(t.cy, 0, t.cols);
        break;
    }
    case 'P': {
        n = clamp(n, 0, t.cols - t.cx);
        memmove(&t.cell[t.cy][t.cx], &t.cell[t.cy][t.cx + n], (size_t)(t.cols - t.cx - n));
        clear_region(t.cy, t.cols - n, t.cols);
        break;
    }
    case '@': {
        n = clamp(n, 0, t.cols - t.cx);
        memmove(&t.cell[t.cy][t.cx + n], &t.cell[t.cy][t.cx], (size_t)(t.cols - t.cx - n));
        clear_region(t.cy, t.cx, t.cx + n);
        break;
    }
    default: break; /* 'm' (colors), '?h'/'?l' modes, etc. are ignored */
    }
}

static void feed(const unsigned char *s, ssize_t n)
{
    for (ssize_t i = 0; i < n; i++) {
        unsigned char c = s[i];
        switch (t.state) {
        case S_NORMAL:
            if (c == 0x1B) { t.state = S_ESC; }
            else if (c == '\r') { t.cx = 0; }
            else if (c == '\n' || c == '\v' || c == '\f') { newline(); }
            else if (c == '\b') { if (t.cx > 0) t.cx--; }
            else if (c == '\t') { t.cx = clamp((t.cx + 8) & ~7, 0, t.cols - 1); }
            else if (c >= 0x20 && c != 0x7F && (c & 0xC0) != 0x80) {
                if (t.cx >= t.cols) { t.cx = 0; newline(); }
                t.cell[t.cy][t.cx++] = c < 0x80 ? (char)c : '?';
            }
            break;
        case S_ESC:
            if (c == '[') { t.state = S_CSI; t.nparams = 0; memset(t.params, 0, sizeof t.params); }
            else if (c == ']') { t.state = S_OSC; }
            else if (c == '(' || c == ')' || c == '#') { t.state = S_ESC_SKIP; }
            else if (c == 'c') { csi('J'); t.cx = t.cy = 0; t.state = S_NORMAL; }
            else if (c == 'M') { if (t.cy > 0) t.cy--; t.state = S_NORMAL; }
            else { t.state = S_NORMAL; }
            break;
        case S_ESC_SKIP:
            t.state = S_NORMAL;
            break;
        case S_CSI:
            if (c >= '0' && c <= '9') {
                if (t.nparams == 0) t.nparams = 1;
                t.params[t.nparams - 1] = t.params[t.nparams - 1] * 10 + (c - '0');
            } else if (c == ';') {
                if (t.nparams == 0) t.nparams = 1;
                if (t.nparams < 16) t.nparams++;
            } else if (c == '?' || c == '>' || c == '=') {
                /* private-mode prefix: parse and ignore */
            } else if (c >= 0x40 && c <= 0x7E) {
                csi((char)c);
                t.state = S_NORMAL;
            }
            break;
        case S_OSC:
            if (c == 0x07 || c == 0x1B) t.state = S_NORMAL;
            break;
        }
    }
}

/* ---------- shell on a pty ---------- */

static char exe_dir[PATH_MAX];
static const char *run_as;  /* -u USER: run the shell as this user instead of the caller */

static int spawn_shell(void)
{
    int m = posix_openpt(O_RDWR | O_NOCTTY);
    if (m < 0 || grantpt(m) != 0 || unlockpt(m) != 0) { perror("posix_openpt"); return -1; }
    const char *slave = ptsname(m);
    struct winsize ws = { .ws_row = (unsigned short)t.rows, .ws_col = (unsigned short)t.cols };

    pid_t pid = fork();
    if (pid < 0) { perror("fork"); close(m); return -1; }
    if (pid == 0) {
        setsid();
        int s = open(slave, O_RDWR);
        if (s < 0) _exit(127);
#ifdef TIOCSCTTY
        ioctl(s, TIOCSCTTY, 0);
#endif
        ioctl(s, TIOCSWINSZ, &ws);
        struct termios tio;
        if (tcgetattr(s, &tio) == 0) {
            tio.c_cc[VERASE] = 0x7F;
            tcsetattr(s, TCSANOW, &tio);
        }
        dup2(s, 0); dup2(s, 1); dup2(s, 2);
        if (s > 2) close(s);
        close(m);

        struct passwd *pw = run_as ? getpwnam(run_as) : getpwuid(getuid());
        if (run_as) {
            if (!pw) { fprintf(stderr, "stabilizer-term: no such user '%s'\n", run_as); _exit(127); }
            /* drop privileges for good: groups first, then gid, then uid */
            if (initgroups(pw->pw_name, pw->pw_gid) != 0 || setgid(pw->pw_gid) != 0 || setuid(pw->pw_uid) != 0) {
                perror("stabilizer-term: cannot switch user");
                _exit(127);
            }
            setenv("USER", pw->pw_name, 1);
            setenv("LOGNAME", pw->pw_name, 1);
        }
        const char *home = pw && pw->pw_dir ? pw->pw_dir : "/";
        char host[64] = "qnx", prompt[160];
        gethostname(host, sizeof host);
        host[sizeof host - 1] = '\0';
        snprintf(prompt, sizeof prompt, "%s@%s:$PWD%s ", pw ? pw->pw_name : "user", host, getuid() == 0 ? "#" : "$");
        if (exe_dir[0]) {
            char path[PATH_MAX * 2];
            const char *old = getenv("PATH");
            snprintf(path, sizeof path, "%s:%s", exe_dir, old ? old : "/bin:/usr/bin:/system/bin");
            setenv("PATH", path, 1);
        }
        setenv("TERM", "vt100", 1);
        setenv("HOME", home, 1);
        setenv("PS1", prompt, 1);
        if (chdir(home) != 0) chdir("/");
        execl("/bin/sh", "sh", "-i", (char *)NULL);
        _exit(127);
    }
    fcntl(m, F_SETFL, fcntl(m, F_GETFL) | O_NONBLOCK);
    t.master = m;
    t.child = pid;
    return 0;
}

static void send_str(const char *s) { if (write(t.master, s, strlen(s)) < 0) { /* shell gone; respawn handles it */ } }

static void handle_key(screen_event_t ev)
{
    int flags = 0, sym = 0, mods = 0;
    screen_get_event_property_iv(ev, SCREEN_PROPERTY_FLAGS, &flags);
    if (!(flags & KEY_DOWN) || !(flags & KEY_SYM_VALID)) return;
    screen_get_event_property_iv(ev, SCREEN_PROPERTY_SYM, &sym);
    screen_get_event_property_iv(ev, SCREEN_PROPERTY_MODIFIERS, &mods);

    switch (sym) {
    case KEYCODE_RETURN: case KEYCODE_KP_ENTER: send_str("\r"); return;
    case KEYCODE_BACKSPACE: send_str("\x7f"); return;
    case KEYCODE_TAB:       send_str("\t"); return;
    case KEYCODE_ESCAPE:    send_str("\x1b"); return;
    case KEYCODE_UP:        send_str("\x1b[A"); return;
    case KEYCODE_DOWN:      send_str("\x1b[B"); return;
    case KEYCODE_RIGHT:     send_str("\x1b[C"); return;
    case KEYCODE_LEFT:      send_str("\x1b[D"); return;
    case KEYCODE_HOME:      send_str("\x1b[H"); return;
    case KEYCODE_END:       send_str("\x1b[F"); return;
    case KEYCODE_DELETE:    send_str("\x1b[3~"); return;
    case KEYCODE_PG_UP:     send_str("\x1b[5~"); return;
    case KEYCODE_PG_DOWN:   send_str("\x1b[6~"); return;
    default: break;
    }
    if (sym <= 0 || sym >= 0x80) return;

    char out[3] = {0};
    int n = 0;
    if (mods & KEYMOD_ALT) out[n++] = 0x1B;
    if ((mods & KEYMOD_CTRL) && ((sym >= '@' && sym <= '_') || (sym >= 'a' && sym <= 'z')))
        out[n++] = (char)(sym & 0x1F);
    else
        out[n++] = (char)sym;
    if (write(t.master, out, (size_t)n) < 0) { /* see send_str */ }
}

/* ---------- rendering ---------- */

static void fill(canvas_t *c, int x, int y, int w, int h, uint32_t color)
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < c->h; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < c->w; i++)
            c->px[j * c->stride + i] = color;
}

static void glyph(canvas_t *c, int x, int y, char ch, uint32_t fg)
{
    if (ch < FONT_FIRST || ch > FONT_LAST || ch == ' ') return;
    const uint16_t *rows = FONT9X15[ch - FONT_FIRST];
    for (int r = 0; r < FONT_H; r++) {
        if (!rows[r] || y + r >= c->h) continue;
        uint32_t *line = &c->px[(y + r) * c->stride];
        for (int b = 0; b < FONT_W; b++)
            if ((rows[r] >> (FONT_W - 1 - b)) & 1 && x + b < c->w)
                line[x + b] = fg;
    }
}

static void text(canvas_t *c, int x, int y, const char *s, uint32_t fg)
{
    for (; *s; s++, x += FONT_W) glyph(c, x, y, *s, fg);
}

/* ---------- presenter script: types commands like a person ---------- */

/* Shared with the IPC thread (stabilizer-demo can queue lines and request zoom): guard with scr_lock. */
static pthread_mutex_t scr_lock = PTHREAD_MUTEX_INITIALIZER;

static struct {
    char *lines[256];
    int n, i, active, typing, row;
    size_t pos;
    long next, last_output;
    const char *name;
    int zoom_req;           /* 0 none, 1 zoom to zoom_rect, -1 restore */
    int zoom_rect[4];
} scr = { .row = -1 };

static long now_ms(void);

/* Queue script lines (separated by newlines) behind whatever is still being typed. */
static void queue_lines(const char *text)
{
    if (scr.i >= scr.n) {   /* everything typed: recycle the slots */
        for (int k = 0; k < scr.n; k++) free(scr.lines[k]);
        scr.n = scr.i = 0;
    }
    while (*text && scr.n < 256) {
        size_t len = strcspn(text, "\n");
        if (len) scr.lines[scr.n++] = strndup(text, len);
        text += len + (text[len] == '\n');
    }
    if (!scr.active) { scr.active = 1; scr.next = now_ms() + 300; }
}

static int load_script(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return -1; }
    char line[512];
    while (scr.n < 256 && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!line[0]) continue;
        scr.lines[scr.n++] = strdup(line);
    }
    fclose(f);
    scr.name = path;
    scr.active = scr.n > 0;
    return 0;
}

/* Advance the script; returns 1 if something visible changed. Caller holds scr_lock. */
static int script_step(long now)
{
    if (!scr.active || now < scr.next) return 0;
    if (scr.typing) {
        const char *l = scr.lines[scr.i];
        if (l[scr.pos]) {
            char ch = l[scr.pos++];
            if (write(t.master, &ch, 1) < 0) { /* shell gone; respawn handles it */ }
            scr.next = now + 45 + rand() % 70 + (ch == ' ' ? 60 : 0);
        } else {
            if (write(t.master, "\r", 1) < 0) { /* see above */ }
            scr.typing = 0;
            scr.row = -1;
            scr.i++;
            scr.next = now + 700;
        }
        return 1;
    }
    if (now - scr.last_output < 600) { scr.next = now + 100; return 0; }  /* let output settle */
    while (scr.i < scr.n && scr.lines[scr.i][0] == '#') {
        const char *l = scr.lines[scr.i++];
        if (!strncmp(l, "#pause", 6)) { scr.next = now + (long)(atof(l + 6) * 1000); return 0; }
    }
    if (scr.i >= scr.n) { scr.active = 0; return 1; }
    scr.typing = 1;
    scr.pos = 0;
    scr.row = t.cy;
    scr.next = now + 500;
    return 1;
}

static void draw(canvas_t *c, int cursor_on)
{
    fill(c, 0, 0, c->w, c->h, C_BG);
    fill(c, 0, 0, c->w, TITLE_H, C_TITLE);
    if (scr.active)
        text(c, PAD + 2, (TITLE_H - FONT_H) / 2 + 1, "QNX 8.0 shell  -  presenter script running", C_GOLD);
    else
        text(c, PAD + 2, (TITLE_H - FONT_H) / 2 + 1, "QNX 8.0 shell  -  /bin/sh  -  click title for fullscreen", C_TITLEF);
    fill(c, 0, TITLE_H - 1, c->w, 1, scr.active ? C_GOLD : C_BORDER);

    int ox = PAD, oy = TITLE_H + PAD;
    if (scr.typing && scr.row >= 0 && scr.row < t.rows) {
        fill(c, 0, oy + scr.row * FONT_H - 1, c->w, FONT_H + 2, C_TYPING);
        fill(c, 0, oy + scr.row * FONT_H - 1, 3, FONT_H + 2, C_GOLD);
    }
    for (int r = 0; r < t.rows; r++)
        for (int col = 0; col < t.cols; col++)
            glyph(c, ox + col * FONT_W, oy + r * FONT_H, t.cell[r][col], C_FG);

    if (cursor_on) {
        int cx = t.cx < t.cols ? t.cx : t.cols - 1;
        int x = ox + cx * FONT_W, y = oy + t.cy * FONT_H;
        fill(c, x, y, FONT_W, FONT_H, C_CURSOR);
        glyph(c, x, y, t.cell[t.cy][cx], C_BG);
    }
}

static long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

/* stabilizer-term requests over QNX message passing: "type <lines>", "zoom X Y W H", "zoom off". */
static void *ipc_server(void *arg)
{
    name_attach_t *att = arg;
    stabilizer_msg_t msg;
    for (;;) {
        int rcvid = MsgReceive(att->chid, &msg, sizeof msg, NULL);
        if (rcvid == -1) continue;
        if (rcvid == 0) {
            struct _pulse *pulse = (struct _pulse *)&msg;
            if (pulse->code == _PULSE_CODE_DISCONNECT) ConnectDetach(pulse->scoid);
            continue;
        }
        if (msg.type == _IO_CONNECT) { MsgReply(rcvid, EOK, NULL, 0); continue; }
        if (msg.type != STABILIZER_MSG_CMD) { MsgError(rcvid, ENOSYS); continue; }
        msg.cmd[sizeof msg.cmd - 1] = '\0';
        int rc = 0;
        pthread_mutex_lock(&scr_lock);
        if (!strncmp(msg.cmd, "type ", 5)) queue_lines(msg.cmd + 5);
        else if (!strcmp(msg.cmd, "zoom off")) scr.zoom_req = -1;
        else if (sscanf(msg.cmd, "zoom %d %d %d %d", &scr.zoom_rect[0], &scr.zoom_rect[1],
                        &scr.zoom_rect[2], &scr.zoom_rect[3]) == 4) scr.zoom_req = 1;
        else rc = 1;
        pthread_mutex_unlock(&scr_lock);
        MsgReply(rcvid, rc, "ok", 3);
    }
    return NULL;
}

/* Ask stabilizer-demo to change the fullscreen view (it answers with a zoom request to us). */
static void request_zoom(int on)
{
    stabilizer_msg_t msg = { .type = STABILIZER_MSG_CMD };
    char reply[128];
    snprintf(msg.cmd, sizeof msg.cmd, "zoom %s", on ? "terminal" : "off");
    int coid = name_open(STABILIZER_IPC_NAME, 0);
    if (coid == -1) return;
    MsgSend(coid, &msg, sizeof msg, reply, sizeof reply);
    name_close(coid);
}

int main(int argc, char **argv)
{
    int geom[4] = { -1, -1, -1, -1 }; /* x, y, w, h */
    const char *script = NULL;
    for (int opt; (opt = getopt(argc, argv, "x:y:w:h:r:u:")) != -1;) {
        switch (opt) {
        case 'x': geom[0] = atoi(optarg); break;
        case 'y': geom[1] = atoi(optarg); break;
        case 'w': geom[2] = atoi(optarg); break;
        case 'h': geom[3] = atoi(optarg); break;
        case 'r': script = optarg; break;
        case 'u': run_as = optarg; break;
        default:
            fprintf(stderr, "usage: %s [-x X] [-y Y] [-w WIDTH] [-h HEIGHT] [-r SCRIPT] [-u USER]\n", argv[0]);
            return 2;
        }
    }

    char self[PATH_MAX];
    if (realpath(argv[0], self)) snprintf(exe_dir, sizeof exe_dir, "%s", dirname(self));
    if (script && load_script(script) != 0) return 1;
    srand((unsigned)time(NULL));

    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);
    stabilizer_banner(0, "Terminal (QNX Screen)");

    screen_context_t ctx;
    screen_window_t win;
    screen_buffer_t buf = NULL;
    screen_event_t ev;
    int disp[2];
    int usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE, format = SCREEN_FORMAT_RGBX8888, zorder = 10;

    if (screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT) != 0) {
        perror("screen_create_context (is screen running?)");
        return 1;
    }
    if (screen_create_window(&win, ctx) != 0 ||
        screen_get_window_property_iv(win, SCREEN_PROPERTY_SIZE, disp) != 0) {
        perror("screen_create_window");
        return 1;
    }

    int h = geom[3] > 0 ? geom[3] : geom[1] >= 0 && geom[1] < disp[1] ? disp[1] - geom[1] : 300;
    int pos[2] = { geom[0] >= 0 ? geom[0] : 0, geom[1] >= 0 ? geom[1] : disp[1] - h };
    int size[2] = { geom[2] > 0 ? geom[2] : disp[0] - pos[0], h };

    if (screen_set_window_property_iv(win, SCREEN_PROPERTY_USAGE, &usage) != 0 ||
        screen_set_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &format) != 0 ||
        screen_set_window_property_iv(win, SCREEN_PROPERTY_POSITION, pos) != 0 ||
        screen_set_window_property_iv(win, SCREEN_PROPERTY_SIZE, size) != 0 ||
        screen_set_window_property_iv(win, SCREEN_PROPERTY_BUFFER_SIZE, size) != 0 ||
        screen_set_window_property_iv(win, SCREEN_PROPERTY_ZORDER, &zorder) != 0 ||
        screen_create_window_buffers(win, 2) != 0 ||
        screen_create_event(&ev) != 0) {
        perror("screen window setup");
        return 1;
    }

    canvas_t c = { .w = size[0], .h = size[1] };

    t.cols = clamp((size[0] - 2 * PAD) / FONT_W, 1, MAX_COLS);
    t.rows = clamp((size[1] - TITLE_H - 2 * PAD) / FONT_H, 1, MAX_ROWS);
    memset(t.cell, ' ', sizeof t.cell);
    printf("Window %dx%d at %d,%d: %dx%d cells\n", size[0], size[1], pos[0], pos[1], t.cols, t.rows);

    if (spawn_shell() != 0) return 1;
    scr.next = now_ms() + 1500;  /* give the shell time to print its prompt */

    name_attach_t *att = name_attach(NULL, STABILIZER_TERM_IPC_NAME, 0);
    pthread_t ipc_thread;
    if (att && pthread_create(&ipc_thread, NULL, ipc_server, att) == 0)
        printf("Listening on /dev/name/local/%s\n", STABILIZER_TERM_IPC_NAME);
    int home_pos[2] = { pos[0], pos[1] }, zoomed = 0, buttons_prev = 0;

    int rect[4] = { 0, 0, size[0], size[1] };
    int dirty = 1, cursor_on = 1;
    long blink = now_ms();
    unsigned char rbuf[4096];

    while (running) {
        if (screen_get_event(ctx, ev, 16 * 1000000ULL) == 0) {
            int type = SCREEN_EVENT_NONE;
            screen_get_event_property_iv(ev, SCREEN_PROPERTY_TYPE, &type);
            if (type == SCREEN_EVENT_KEYBOARD) { handle_key(ev); cursor_on = 1; blink = now_ms(); dirty = 1; }
            if (type == SCREEN_EVENT_POINTER) {
                int p[2] = {0, 0}, b = 0;
                screen_get_event_property_iv(ev, SCREEN_PROPERTY_SOURCE_POSITION, p);
                screen_get_event_property_iv(ev, SCREEN_PROPERTY_BUTTONS, &b);
                if ((b & SCREEN_LEFT_MOUSE_BUTTON) && !(buttons_prev & SCREEN_LEFT_MOUSE_BUTTON) && p[1] < TITLE_H)
                    request_zoom(!zoomed);   /* title bar click: fullscreen on/off */
                buttons_prev = b;
            }
        }

        /* Fullscreen: keep the buffer, let Screen scale the window up above the other views. */
        pthread_mutex_lock(&scr_lock);
        int zreq = scr.zoom_req, zr[4] = { scr.zoom_rect[0], scr.zoom_rect[1], scr.zoom_rect[2], scr.zoom_rect[3] };
        scr.zoom_req = 0;
        pthread_mutex_unlock(&scr_lock);
        if (zreq) {
            int z = zreq > 0 ? 60 : zorder, p[2] = { zreq > 0 ? zr[0] : home_pos[0], zreq > 0 ? zr[1] : home_pos[1] };
            int sz[2] = { zreq > 0 ? zr[2] : size[0], zreq > 0 ? zr[3] : size[1] };
            screen_set_window_property_iv(win, SCREEN_PROPERTY_POSITION, p);
            screen_set_window_property_iv(win, SCREEN_PROPERTY_SIZE, sz);
            screen_set_window_property_iv(win, SCREEN_PROPERTY_ZORDER, &z);
            zoomed = zreq > 0;
            dirty = 1;
        }

        ssize_t n;
        while ((n = read(t.master, rbuf, sizeof rbuf)) > 0) {
            feed(rbuf, n);
            dirty = 1;
            pthread_mutex_lock(&scr_lock);
            scr.last_output = now_ms();
            pthread_mutex_unlock(&scr_lock);
        }
        if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
            /* Shell exited (e.g. "exit" or Ctrl+D): reap it and start a fresh one. */
            close(t.master);
            waitpid(t.child, NULL, 0);
            const char *msg = "\r\n[shell exited - starting a new one]\r\n";
            feed((const unsigned char *)msg, (ssize_t)strlen(msg));
            if (spawn_shell() != 0) break;
            dirty = 1;
        }

        pthread_mutex_lock(&scr_lock);
        int stepped = script_step(now_ms());
        pthread_mutex_unlock(&scr_lock);
        if (stepped) { cursor_on = 1; dirty = 1; }
        if (now_ms() - blink >= 500) { cursor_on = !cursor_on; blink = now_ms(); dirty = 1; }
        if (dirty) {
            /* double buffered: draw into the buffer Screen is not showing */
            screen_buffer_t bufs[2] = { NULL, NULL };
            if (screen_get_window_property_pv(win, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)bufs) != 0 || !bufs[0])
                continue;
            buf = bufs[0];
            screen_get_buffer_property_pv(buf, SCREEN_PROPERTY_POINTER, (void **)&c.px);
            screen_get_buffer_property_iv(buf, SCREEN_PROPERTY_STRIDE, &c.stride);
            c.stride /= 4;
            pthread_mutex_lock(&scr_lock);
            draw(&c, cursor_on);
            pthread_mutex_unlock(&scr_lock);
            screen_post_window(win, buf, 1, rect, 0);
            dirty = 0;
        }
    }

    if (att) name_detach(att, 0);
    kill(t.child, SIGHUP);
    waitpid(t.child, NULL, 0);
    screen_destroy_event(ev);
    screen_destroy_window(win);
    screen_destroy_context(ctx);
    return 0;
}
