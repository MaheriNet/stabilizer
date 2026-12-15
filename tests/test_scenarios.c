/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/*
 * Scenario tests for the Stabilizer demo, built and run on the host: make test
 *
 * For every scenario it runs the same fault twice, once WITHOUT Stabilizer (bypassed) and
 * once WITH it, and checks that the fault is contained only when Stabilizer is on. It also
 * checks the control commands and that every on-screen string fits its column.
 */
#include <stdarg.h>
#define main demo_main
#include "demo.c"
#undef main

static int checks, failures;

static void check(int ok, const char *fmt, ...)
{
    checks++;
    if (ok) return;
    failures++;
    va_list ap;
    va_start(ap, fmt);
    printf("FAIL: ");
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

static void reset_ui(void)
{
    memset(&ui, 0, sizeof ui);
    ui.view = VIEW_GLOBAL;
    ui.last = -1;
    ui.part = -1;
    ui.inc_domain = -1;
    ui.inc_sel = -1;
    ui.compare = -2;
}

static const char *status_at(int d, double t)
{
    uint32_t col;
    return machine_status(t, ui.dev[d].bypass, &col, 1);
}

static int failed_parts(int d, double t)
{
    int n = 0, ph = part_phase(t, ui.dev[d].bypass);
    for (int i = 0; i < SCEN[d].nparts; i++) n += SCEN[d].parts[i].h[ph] == FAIL;
    return n;
}

static int run(const char *cmd, double now, char *out)
{
    return run_command(cmd, now, out, STABILIZER_REPLY_MAX);
}

/* ---------- each scenario: WITHOUT fails, WITH recovers ---------- */

static void test_scenario(int d)
{
    const scenario_t *sc = &SCEN[d];
    const double end = SCEN_LEN;

    reset_ui();
    start_device(d, 0, 1);
    check(!strcmp(status_at(d, 1.0), "NORMAL"), "%s without: NORMAL before fault", DEV_KEY[d]);
    check(!strcmp(status_at(d, T_FAULT + 0.5), "SYSTEM ERROR"), "%s without: SYSTEM ERROR after fault", DEV_KEY[d]);
    check(!strcmp(status_at(d, end), "FAILED"), "%s without: ends FAILED", DEV_KEY[d]);
    int fail_without = failed_parts(d, end);
    check(fail_without > 0, "%s without: at least one part FAILED at the end", DEV_KEY[d]);
    double without_val[6];
    for (int i = 0; i < sc->nparts; i++) {
        without_val[i] = part_value(&sc->parts[i], end, 1);
        if (sc->parts[i].fmt)
            check(without_val[i] == sc->parts[i].v[1], "%s without: %s stays at its fault value",
                  DEV_KEY[d], sc->parts[i].name);
    }

    reset_ui();
    start_device(d, 0, 0);
    check(!strcmp(status_at(d, T_FAULT + 0.5), "SYSTEM ERROR"), "%s with: SYSTEM ERROR after fault", DEV_KEY[d]);
    check(!strcmp(status_at(d, LAYER_T(2)), "STABILIZING"), "%s with: STABILIZING while layers act", DEV_KEY[d]);
    check(!strcmp(status_at(d, end), "STABILIZED"), "%s with: ends STABILIZED", DEV_KEY[d]);
    check(failed_parts(d, end) == 0, "%s with: no part FAILED at the end", DEV_KEY[d]);
    check(failed_parts(d, end) < fail_without, "%s: fewer failed parts with Stabilizer", DEV_KEY[d]);

    int improved = 0;
    for (int i = 0; i < sc->nparts; i++) {
        const part_t *p = &sc->parts[i];
        if (p->fmt) improved += part_value(p, end, 0) != without_val[i];
        else improved += strcmp(p->s[2], p->s[1]) != 0;
        check(p->h[2] <= p->h[1] || p->h[1] == OK, "%s with: %s does not end worse than during the fault",
              DEV_KEY[d], p->name);
    }
    check(improved > 0, "%s: at least one part ends differently with Stabilizer", DEV_KEY[d]);
}

/* ---------- commands over the message-passing protocol ---------- */

static void test_commands(void)
{
    char out[STABILIZER_REPLY_MAX];
    reset_ui();

    check(run("start train without", 100, out) == 0 && strstr(out, "WITHOUT"), "start train without");
    check(ui.dev[1].bypass == 1, "start ... without sets bypass");
    check(run("confirm train", 100 + T_FAULT + 1, out) == 1 && strstr(out, "bypassed"), "confirm refused when bypassed");

    check(run("status train", 100 + LAYER_T(2), out) == 0 && strstr(out, "OFF") && !strstr(out, "ACTIVE") &&
          strstr(out, "BYPASSED"), "status during a bypassed run shows layers OFF");
    check(run("start train", 200, out) == 0 && ui.dev[1].bypass == 0, "start train (with)");
    check(run("confirm train", 200 + 1, out) == 1, "confirm refused before the fault");
    check(run("confirm train", 200 + LAYER_T(4) + 0.5, out) == 0 && ui.dev[1].confirmed, "confirm during decision");
    check(run("start car", 300, out) == 0, "start car");
    check(run("confirm car", 300 + LAYER_T(4) + LAYER_DUR + 0.5, out) == 1 && strstr(out, "too late"),
          "confirm refused after the decision");

    check(run("status train", 200 + SCEN_LEN, out) == 0 && strstr(out, "STABILIZED") && strstr(out, "7 VERIFICATION"),
          "status shows state and layers");
    check(run("compare train", 400, out) == 0 && strstr(out, "derailment") && ui.compare == 1, "compare train");
    check(run("compare", 400, out) == 0 && ui.compare == -1 && strstr(out, "space"), "compare all");
    check(run("start all without", 500, out) == 0 && ui.dev[4].bypass, "start all without");
    check(run("incidents drone", 500, out) == 0 && strstr(out, "Orlando") && strstr(out, "proprietary"),
          "incidents drone");
    check(run("list", 500, out) == 0 && strstr(out, "aircraft"), "list");
    check(run("bogus", 500, out) == 1, "unknown command fails");

    check(run("monitor", 600, out) == 0 && strstr(out, "STABILIZER MODULES") && strstr(out, "layers: 0/7") && ui.system,
          "monitor shows modules and the system view");
    check(run("load", 600, out) == 1 && layers_loaded() == 0, "load reports failure when layer binaries are missing");
    check(run("arch", 600, out) == 0 && ui.view == VIEW_CORE && strstr(out, "STABILIZER layers") &&
          strstr(out, "TraceEvent"), "arch shows the QNX core view");
    check(run("zoom machine", 600, out) == 0 && ui.zoom_target == 0, "zoom machine");
    check(run("zoom terminal", 600, out) == 0 && ui.zoom_target == 3, "zoom terminal");
    check(run("zoom off", 600, out) == 0 && ui.zoom_target == -1, "zoom off");
    check(run("zoom moon", 600, out) == 1, "zoom with unknown view fails");
    check(run("notice", 600, out) == 0 && ui.notice_until == 615 && strstr(out, "disclaimer"), "notice defaults to 15 s with disclaimer");
    check(run("notice off", 600, out) == 0 && ui.notice_until == 0, "notice off");
    /* content loaded from files (tests run from the repository root) */
    snprintf(content_dir, sizeof content_dir, "content");
    check(run("title", 700, out) == 0 && !strncmp(title_text, "KOUROSH MAHERI", 14) && title_at == 700,
          "title loads content/title.txt");
    check(run("title no-such-file.txt", 700, out) == 1, "title with a missing file fails");
    check(run("title /etc/passwd", 700, out) == 1 && strstr(out, "not a path"), "title refuses absolute paths");
    check(run("title ../README.md", 700, out) == 1, "title refuses paths outside the content directory");
    check(run("notice", 700, out) == 0 && pages[0].from_file && pages[1].from_file &&
          !strcmp(pages[0].title, "TRADE SECRET") && !strcmp(pages[1].title, "DISCLAIMER"),
          "notice loads both pages from content/");
    check(pages[0].col[3] == C_YELLOW && pages[1].col[11] == C_DIM, "notice colour prefixes parsed");
    for (int i = 0; i < 2; i++) {
        page_t file = pages[i], builtin;
        parse_page(&builtin, BUILTIN_PAGE[i]);
        check(file.n == builtin.n && !memcmp(file.line, builtin.line, sizeof file.line) &&
              !memcmp(file.col, builtin.col, sizeof file.col), "content/%s matches the built-in text", PAGE_FILE[i]);
        check(file.dropped == 0, "%s fits on the page (no line cut off)", PAGE_FILE[i]);
    }
    check(!strcmp(title_text, BUILTIN_TITLE), "content/title.txt matches the built-in title");
    check(run("boot", 700, out) == 0 && ui.boot && ui.boot_at == 700, "boot shows the boot timeline");
    ui.zoom_target = 3;
    check(run("show", 700, out) == 0 && ui.zoom_target == -1, "show leaves the fullscreen command line");

    check(run("run train", 600, out) == 0 && strstr(ui.player, "stabilizer monitor") &&
          strstr(ui.player, "stabilizer start train") && strstr(ui.player, "stabilizer confirm train"),
          "run queues the player script");
    ui.player[0] = '\0';
    check(run("run all", 600, out) == 0 && strstr(ui.player, "start all") && !strstr(ui.player, "confirm"),
          "run all queues a script without per-device confirm");
    check(run("start mars", 500, out) == 1, "unknown device fails");

    reset_ui();
    ui.zoom_target = 3;
    check(run("start car", 800, out) == 0 && ui.zoom_target == -1 && ui.view == VIEW_DEVICE && ui.sel == 2 &&
          strstr(out, "Uber"), "start leaves the fullscreen command line and shows the machine");
    ui.zoom_target = 0;
    check(run("start drone", 800, out) == 0 && ui.zoom_target == 0, "start keeps a zoomed view");
    check(run("status car", 800 + 1, out) == 0 && strstr(out, "phase BEFORE") && strstr(out, SCEN[2].before[3]),
          "status before the fault shows each layer's BEFORE text");
    check(run("status car", 800 + LAYER_T(3) + 0.1, out) == 0 && strstr(out, "phase DURING") &&
          strstr(out, layer_tail(SCEN[2].layer[3])), "status during the fault shows the acting layer");
    check(run("status car", 800 + SCEN_LEN, out) == 0 && strstr(out, "phase AFTER") && strstr(out, SCEN[2].after[6]),
          "status after the fault shows each layer's AFTER text");
    check(run("incidents space", 800, out) == 0 && strstr(out, "Pathfinder") && strstr(out, "[scenario]"),
          "incidents marks the re-enacted incident");
    uint32_t bg, fg;
    check(run("start drone", 900, out) == 0 && !strstr(out, "confirm") && strstr(out, "onboard"),
          "autonomous scenario does not ask for the operator");
    check(strstr(operator_text(3, LAYER_T(4) + 0.5, &bg, &fg, 1), "AUTONOMOUS") != NULL &&
          strstr(operator_text(3, SCEN_LEN, &bg, &fg, 1), "ONBOARD") != NULL, "drone decides onboard");
    run("start train", 900, out);
    check(strstr(operator_text(1, LAYER_T(4) + 0.5, &bg, &fg, 1), "AWAITING") != NULL &&
          strstr(operator_text(1, SCEN_LEN, &bg, &fg, 1), "SAFE DEFAULT") != NULL,
          "train waits for the operator, then applies the safe default");
}

/* ---------- every on-screen string fits its column ---------- */

static void fits(const char *s, size_t max, const char *what)
{
    check(s && strlen(s) <= max, "%s too long (%zu > %zu): %s", what, s ? strlen(s) : 0, max, s ? s : "(null)");
}

static void test_layout(void)
{
    for (int d = 0; d < NSCEN; d++) {
        const scenario_t *sc = &SCEN[d];
        fits(sc->machine, 26, "machine");
        fits(sc->title, 61, "title");
        fits(sc->guard, 66, "guard caption");
        check(INCIDENTS[sc->incident].domain == d, "%s re-enacts an incident of its own domain", DEV_KEY[d]);
        check(sc->fault_node >= 0 && sc->fault_node <= sc->guard_node && sc->guard_node < CHAIN_N,
              "%s: fault starts at or before the node where Stabilizer stops it", DEV_KEY[d]);
        for (int i = 0; i < CHAIN_N; i++) {
            fits(sc->chain[i].name, 11, "chain node");
            fits(sc->chain[i].sub, 11, "chain node detail");
        }
        for (int i = 0; i < 7; i++) {
            fits(sc->before[i], 42, "layer text before");
            fits(layer_tail(sc->layer[i]), 42, "layer text during");
            fits(sc->after[i], 42, "layer text after");
            check(!strncasecmp(sc->layer[i], LAYER_NAME[i] + 2, strlen(LAYER_NAME[i] + 2)),
                  "%s: timeline text %d starts with its layer name", DEV_KEY[d], i + 1);
        }
        fits(sc->fault, 61, "fault");
        fits(sc->result, 61, "result");
        fits(sc->without, 61, "without outcome");
        for (int i = 0; i < 7; i++) fits(sc->layer[i], 61, "layer text");
        for (int r = 0; r < 3; r++) {
            fits(sc->cmp[r][0], 15, "compare label");
            fits(sc->cmp[r][1], 24, "compare without");
            fits(sc->cmp[r][2], 26, "compare with");
        }
        for (int i = 0; i < sc->nparts; i++) {
            fits(sc->parts[i].name, 16, "part name");
            for (int k = 0; k < 3; k++) if (!sc->parts[i].fmt) fits(sc->parts[i].s[k], 16, "part value");
            fits(INFO[d][i].role, 50, "part role");
            fits(INFO[d][i].stab, 50, "part stabilizer text");
            for (int k = 0; k < 3 && INFO[d][i].links[k].rel; k++) fits(INFO[d][i].links[k].rel, 50, "part link");
        }
    }
    for (int i = 0; i < NINCIDENTS; i++) {
        fits(INCIDENTS[i].name, 30, "incident name");
        fits(INCIDENTS[i].what, 66, "incident what");
        fits(INCIDENTS[i].figure, 66, "incident figure");
    }
    for (int d = 0; d < NSCEN; d++) check(inc_count(d) == 4, "%s has 4 incidents", DEV_KEY[d]);
    for (int i = 1; i < 7; i++) check(LAYER_T(i) > LAYER_T(i - 1), "layer timeline is ordered");
    check(T_FAULT < LAYER_T(0) && T_FIX_END < SCEN_LEN, "fault before layers, fix before scenario end");
    check(scen_phase(0) == PH_BEFORE && scen_phase(T_FAULT) == PH_DURING && scen_phase(T_FIX_END) == PH_AFTER,
          "phases: before, during, after the incident");
    check(T_FAULT >= 4 && SCEN_LEN - T_FIX_END >= 5, "before and after phases last long enough to narrate");
}

/* ---------- presenter scripts fit the scenario timeline ---------- */

/* Replays scripts/demo/<name>.txt with the typing model of stabilizer-term (500 ms before a
   line, 45-114 ms per character + 60 ms per space, Enter, 700 ms after, up to 700 ms for the
   output to settle) and checks, for the fastest and slowest typing, that every confirm lands
   in its decision window and every started scenario reaches AFTER before the next start. */
static void check_script(const char *name)
{
    char path[128], line[512];
    snprintf(path, sizeof path, "scripts/demo/%s.txt", name);
    FILE *f = fopen(path, "r");
    check(f != NULL, "script %s exists", path);
    if (!f) return;
    double lo = 0, hi = 0, start_lo[NSCEN], start_hi[NSCEN];
    int started[NSCEN] = {0}, last = -1;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!line[0]) continue;
        if (line[0] == '#') {
            if (!strncmp(line, "#pause", 6)) { lo += atof(line + 6); hi += atof(line + 6); }
            continue;
        }
        int chars = (int)strlen(line), spaces = 0;
        for (int i = 0; i < chars; i++) spaces += line[i] == ' ';
        lo += 0.5 + chars * 0.045 + spaces * 0.06;
        hi += 0.5 + chars * 0.114 + spaces * 0.06;
        char cmd[32] = "", arg[32] = "";
        if (sscanf(line, "stabilizer %31s %31s", cmd, arg) >= 1) {
            int d = find_device(arg), all = !strcmp(arg, "all");
            if (!strcmp(cmd, "start") && (d >= 0 || all)) {
                /* the scenario on screen before this one must reach AFTER first */
                if (last >= 0)
                    check(lo - start_lo[last] >= T_FIX_END, "%s: %s reaches AFTER (%.1f s) before the next start",
                          name, DEV_KEY[last], lo - start_lo[last]);
                for (int i = 0; i < NSCEN; i++)
                    if (i == d || all) { started[i] = 1; start_lo[i] = lo; start_hi[i] = hi; }
                last = all ? -1 : d;
            }
            if (!strcmp(cmd, "confirm") && d >= 0 && started[d])
                check(lo - start_lo[d] > T_FAULT && hi - start_hi[d] < LAYER_T(4) + LAYER_DUR,
                      "%s: confirm %s lands in the decision window (%.1f-%.1f s after start)",
                      name, DEV_KEY[d], lo - start_lo[d], hi - start_hi[d]);
        }
        lo += 0.7;
        hi += 1.4;
    }
    fclose(f);
}

/* Views must stay within their buffers at any display width (the size is probed at runtime). */
static void test_wide_display(void)
{
    char out[STABILIZER_REPLY_MAX];
    reset_ui();
    for (int i = 0; i < 7; i++) layer_pid[i] = getpid();   /* "loaded": long pid + role text */
    run("start train", 0, out);
    run("arch", 0, out);
    snprintf(arch.layer_libs, sizeof arch.layer_libs, "%0159d", 0);
    snprintf(arch.demo_libs, sizeof arch.demo_libs, "%0159d", 0);
    int widths[] = { 300, 640, 1000, 1920 };
    for (int k = 0; k < 4; k++) {
        canvas_t c = { calloc((size_t)widths[k] * 400, 4), widths[k], 400, widths[k] };
        draw_stabilizer(&c, 1, 10.0, 300, 0x7F, "TRAIN");
        draw_core_explanation(&c);
        draw_machine(&c, 300, 10.0);
        draw_explanation(&c, 10.0, 300);
        for (double tt = 0; tt <= SCEN_LEN; tt += 2.5) {
            draw_stabilizer(&c, 1, tt, 300, 0, NULL);
            draw_explanation(&c, tt, 300);
        }
        free(c.px);
        check(1, "views draw at width %d", widths[k]);
    }
    for (int i = 0; i < 7; i++) layer_pid[i] = 0;
}

int main(void)
{
    for (int d = 0; d < NSCEN; d++) test_scenario(d);
    test_commands();
    test_wide_display();
    test_layout();
    static const char *scripts[] = { "tour", "video3min", "aircraft", "train", "car", "drone", "space", "incidents" };
    for (size_t i = 0; i < sizeof scripts / sizeof scripts[0]; i++) check_script(scripts[i]);
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
