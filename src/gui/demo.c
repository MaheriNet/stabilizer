/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/*
 * Stabilizer demo: three synced QNX Screen views driven by one scenario timeline.
 *
 *   MACHINE      the machine and its parts with live values, or all devices, incidents, QNX core
 *   STABILIZER   the 7 layers before, during and after the fault, operator banner below
 *   EXPLANATION  the re-enacted incident, the fault path through QNX and the timeline
 *
 * A title bar runs across the top; the bottom-left quadrant belongs to stabilizer-term
 * (the QNX command line). Scenario data is simulated: each scenario re-enacts a public incident.
 *
 * Control: buttons in the machine view (GLOBAL, one per device, INCIDENTS, CORE, RUN), clicks
 * on parts, or text commands from the `stabilizer` CLI over QNX message passing (name
 * "stabilizer"). Each device stays NORMAL until its scenario is started.
 *
 * Usage: stabilizer-demo [-c CONTENT_DIR] [-t TITLE_TEXT] [-w]
 *   -w  start bare: empty title, command line full screen (the tour loads the rest)
 */
#include <dirent.h>
#include <errno.h>
#include <libgen.h>
#include <limits.h>
#include <pthread.h>
#include <spawn.h>
#include <signal.h>
#include <stdio.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <screen/screen.h>
#include <sys/dispatch.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#ifdef __QNX__
#include <devctl.h>
#include <fcntl.h>
#include <sys/procfs.h>
#include <sys/syspage.h>
#endif
#include <sys/iomsg.h>
#include <sys/neutrino.h>
#include "stabilizer.h"
#include "stabilizer_ipc.h"
#include "draw.h"

#define FPS 30

#define C_BG      0x0B1220
#define C_CARD    0x162033
#define C_CARD_HI 0x1C2B45
#define C_FG      0xE6EDF7
#define C_DIM     0x7A8BA8
#define C_LINE    0x2A3A55
#define C_ACCENT  0x3BA4F0
#define C_OK      0x2ECC71
#define C_WARN    0xF1C40F
#define C_ALERT   0xE74C3C
#define C_METAL   0xB8C4D6
#define C_GLASS   0x9FD3FF
#define C_DARK    0x101826

/* Scenario timeline (seconds). */
/* BEFORE the fault (0..T_FAULT), DURING it (layers act), AFTER it (T_FIX_END..SCEN_LEN) */
#define T_FAULT      5.0
#define LAYER_DUR    1.8
#define LAYER_T(i)   (6.0 + (i) * LAYER_DUR)
#define T_FIX_START  LAYER_T(5)
#define T_FIX_END    (LAYER_T(6) + LAYER_DUR)
#define SCEN_LEN     26.0

static volatile sig_atomic_t running = 1;
static void on_signal(int sig) { (void)sig; running = 0; }

/* ---------- machine icons, 32x20 unit grid scaled by k; motion is 0..1 ---------- */

#define U(v) ((v) * k)

static void icon_aircraft(canvas_t *c, int ox, int oy, int k, unsigned tick, double motion)
{
    (void)tick; (void)motion;
    #define T(a, b, c2, d, e, f, col) tri(c, ox + U(a), oy + U(b), ox + U(c2), oy + U(d), ox + U(e), oy + U(f), col)
    T(14, 9, 19, 9, 12, 1, C_METAL);    T(14, 9, 12, 1, 9, 1, C_METAL);
    T(14, 11, 19, 11, 12, 19, C_METAL); T(14, 11, 12, 19, 9, 19, C_METAL);
    T(2, 9, 6, 9, 2, 5, C_METAL);       T(2, 11, 6, 11, 2, 15, C_METAL);
    fill(c, ox + U(2), oy + U(9), U(26), U(2), C_FG);
    T(28, 9, 31, 10, 28, 11, C_FG);
    #undef T
    fill(c, ox + U(11), oy + U(3), U(2), k, C_DARK);
    fill(c, ox + U(13), oy + U(6), U(2), k, C_DARK);
    fill(c, ox + U(13), oy + U(13), U(2), k, C_DARK);
    fill(c, ox + U(11), oy + U(16), U(2), k, C_DARK);
}

static void icon_train(canvas_t *c, int ox, int oy, int k, unsigned tick, double motion)
{
    int step = U(4), shift = (int)(tick * motion * k * 0.6) % step;
    fill(c, ox - U(2), oy + U(19), U(36), k / 2 + 1, C_DIM);
    for (int x = -shift; x < U(34); x += step) fill(c, ox - U(1) + x, oy + U(19) + k / 2, k, k, C_DIM);
    fill(c, ox + U(1), oy + U(6), U(24), U(10), C_METAL);
    tri(c, ox + U(25), oy + U(6), ox + U(31), oy + U(16), ox + U(25), oy + U(16), C_METAL);
    for (int i = 0; i < 4; i++) fill(c, ox + U(3 + i * 5), oy + U(8), U(3), U(3), C_GLASS);
    tri(c, ox + U(25), oy + U(8), ox + U(28), oy + U(12), ox + U(25), oy + U(12), C_GLASS);
    fill(c, ox + U(1), oy + U(13), U(28), k, C_ACCENT);
    line(c, ox + U(6), oy + U(6), ox + U(6), oy + U(4), 2, C_METAL);
    static const int wheel_x[4] = {5, 10, 17, 22};
    for (int i = 0; i < 4; i++) disc(c, ox + U(wheel_x[i]), oy + U(17), k * 3 / 2, C_DARK);
}

static void icon_car(canvas_t *c, int ox, int oy, int k, unsigned tick, double motion)
{
    int step = U(6), shift = (int)(tick * motion * k * 0.8) % step;
    fill(c, ox - U(2), oy + U(18), U(36), k / 2 + 1, C_DIM);
    for (int x = -shift; x < U(34); x += step) fill(c, ox - U(1) + x, oy + U(19), U(2), 2, C_DIM);
    tri(c, ox + U(8), oy + U(10), ox + U(24), oy + U(10), ox + U(20), oy + U(5), C_ACCENT);
    tri(c, ox + U(8), oy + U(10), ox + U(20), oy + U(5), ox + U(12), oy + U(5), C_ACCENT);
    fill(c, ox + U(2), oy + U(10), U(28), U(5), C_ACCENT);
    fill(c, ox + U(13), oy + U(6), U(3), U(3), C_GLASS);
    fill(c, ox + U(17), oy + U(6), U(3), U(3), C_GLASS);
    fill(c, ox + U(29), oy + U(11), k, k, C_WARN);
    for (int i = 0; i < 2; i++) {
        int wx = ox + U(i ? 24 : 8), wy = oy + U(15);
        disc(c, wx, wy, k * 5 / 2, C_DARK);
        disc(c, wx, wy, k, C_METAL);
    }
}

static void icon_drone(canvas_t *c, int ox, int oy, int k, unsigned tick, double motion)
{
    line(c, ox + U(8), oy + U(4), ox + U(24), oy + U(16), k, C_METAL);
    line(c, ox + U(24), oy + U(4), ox + U(8), oy + U(16), k, C_METAL);
    static const int rx[4] = {8, 24, 8, 24}, ry[4] = {4, 4, 16, 16};
    for (int i = 0; i < 4; i++) {
        int cx = ox + U(rx[i]), cy = oy + U(ry[i]), r = k * 7 / 2;
        double a = tick * (0.3 + 0.6 * motion) + i;
        ring(c, cx, cy, r, 2, C_DIM);
        line(c, cx - (int)(r * cos(a)), cy - (int)(r * sin(a)), cx + (int)(r * cos(a)), cy + (int)(r * sin(a)), 3, C_FG);
    }
    fill(c, ox + U(13), oy + U(7), U(6), U(6), C_ACCENT);
}

static void icon_space(canvas_t *c, int ox, int oy, int k, unsigned tick, double motion)
{
    (void)motion;
    for (int side = 0; side < 2; side++) {
        int px = ox + U(side ? 21 : 1);
        fill(c, px, oy + U(8), U(10), U(4), 0x2D5BA8);
        for (int g = 1; g < 4; g++) fill(c, px + U(10) * g / 4, oy + U(8), 2, U(4), C_DARK);
        fill(c, px, oy + U(10), U(10), 2, C_DARK);
    }
    fill(c, ox + U(11), oy + U(9), U(2), U(2), C_METAL);
    fill(c, ox + U(19), oy + U(9), U(2), U(2), C_METAL);
    fill(c, ox + U(13), oy + U(7), U(6), U(6), C_METAL);
    line(c, ox + U(16), oy + U(7), ox + U(16), oy + U(3), 3, C_METAL);
    disc(c, ox + U(16), oy + U(3), k, C_FG);
    int period = FPS * 2;
    for (int w = 0; w < 3; w++) {
        int r = k + (int)((tick + w * period / 3) % period) * U(4) / period;
        if (r > k * 2) ring(c, ox + U(16), oy + U(3), r, 2, C_DIM);
    }
}

/* ---------- scenario data ---------- */

/*
 * One scenario per machine, each a simulated re-enactment of a public incident (see
 * incidents.h). Every layer has a text for BEFORE the fault, DURING it (layer[], prefixed
 * with the layer name for the timeline) and AFTER it. chain[] is how the fault travels
 * through the QNX system, from the source to the actuator.
 */

typedef enum { OK, WARN, FAIL } health_t;

typedef struct {
    const char *name;
    double ax, ay;          /* anchor on the icon, grid units */
    int side, slot;         /* label column (0 left, 1 right) and row (0..2) */
    const char *fmt;        /* numeric format, or NULL for text values */
    double v[3];            /* nominal, during fault, after stabilization */
    const char *s[3];
    health_t h[3];
} part_t;

typedef struct { const char *name, *sub; } node_t;

#define CHAIN_N 5

typedef struct {
    const char *machine, *title;
    int incident;           /* index into INCIDENTS: the public incident re-enacted here */
    void (*icon)(canvas_t *, int, int, int, unsigned, double);
    int motion_part;        /* part whose value drives the animation speed, -1 = none */
    int nparts;
    part_t parts[6];
    const char *fault;
    const char *before[7], *layer[7], *after[7];
    const char *result;
    const char *without;          /* outcome when Stabilizer is bypassed */
    const char *cmp[3][3];        /* comparison rows: label, without, with */
    node_t chain[CHAIN_N];
    int fault_node, guard_node;   /* where the fault starts, where Stabilizer stops it */
    int autonomous;               /* decides onboard: no link to an operator (drone, lander) */
    const char *guard;
} scenario_t;

static const scenario_t SCEN[] = {
    {
        .machine = "AIRCRAFT - AIRLINER", .title = "Aircraft: one AoA sensor reads 21 deg too high",
        .incident = 2, .icon = icon_aircraft, .motion_part = -1, .nparts = 6, .parts = {
            { "STAB TRIM", 3, 6.5, 0, 0, "%.1f units", {6.0, 2.0, 6.0}, {0}, {OK, FAIL, OK} },
            { "PITCH", 10, 10, 0, 1, "%+.0f deg", {3, -10, 3}, {0}, {OK, FAIL, OK} },
            { "ALTITUDE", 12, 16.5, 0, 2, "%.0f ft", {5000, 3400, 5000}, {0}, {OK, FAIL, OK} },
            { "AoA LEFT", 28.5, 9.3, 1, 0, NULL, {0}, {"5 DEG", "26 DEG (BIAS)", "ISOLATED"}, {OK, FAIL, WARN} },
            { "AoA RIGHT", 28.5, 10.7, 1, 1, NULL, {0}, {"5 DEG", "5 DEG", "PRIMARY"}, {OK, OK, OK} },
            { "AUTO TRIM", 21, 10, 1, 2, NULL, {0}, {"STANDBY", "NOSE DOWN AGAIN", "INHIBITED"}, {OK, FAIL, WARN} },
        },
        .fault = "SYSTEM ERROR: AoA left 26 deg, right 5 deg - trim nose down",
        .before = {
            "compares left and right AoA every cycle", "knows this airframe's normal AoA spread",
            "projects pitch and altitude ahead: normal", "rule: no auto trim from a single sensor",
            "pilot in command, automation advisory", "trim motor ready, normal limits",
            "checks each command against flight path",
        },
        .layer = {
            "Observation: AoA left 26 deg vs right 5 deg: 21 apart",
            "Calibration: 21 deg: far outside this airframe's normal",
            "Prediction: repeated nose-down trim: altitude loss",
            "Prevention: left AoA isolated, no trim from one sensor",
            "Decision: AoA DISAGREE shown; pilot confirms",
            "Actuation: auto trim stopped, trim back to 6.0 units",
            "Verification: pitch +3 deg, altitude 5000 ft held",
        },
        .after = {
            "keeps watching right AoA and attitude", "left AoA marked faulty for maintenance",
            "stable flight path to destination", "auto trim stays off until AoA repaired",
            "pilots fly manually, can override any time", "no automatic nose-down command since fix",
            "event log for maintenance and developers",
        },
        .result = "STABILIZED: auto trim stopped, pitch and altitude held",
        .without = "FAILED: repeated nose-down trim, loss of control",
        .cmp = { { "AoA source", "one sensor, 21 deg bias", "cross-checked, left out" },
                 { "Auto trim", "nose down again & again", "inhibited, pilot alerted" },
                 { "Outcome", "loss of control", "stable flight" } },
        .chain = { {"AoA SENSOR", "hardware"}, {"AIR DATA", "resmgr"}, {"IPC", "MsgSend"},
                   {"AUTO TRIM", "process"}, {"TRIM MOTOR", "actuator"} },
        .fault_node = 0, .guard_node = 2, .guard = "Prevention filters single-sensor data at IPC",
    },
    {
        .machine = "TRAIN - HIGH SPEED", .title = "Train: 179 km/h toward an 80 km/h curve",
        .incident = 4, .icon = icon_train, .motion_part = 4, .nparts = 6, .parts = {
            { "PROTECTION", 6, 4, 0, 0, NULL, {0}, {"ERTMS ACTIVE", "ASFA: NO CURVE", "ONBOARD MAP"}, {OK, FAIL, OK} },
            { "TRACTION", 15, 11, 0, 1, "%.0f%% power", {100, 100, 0}, {0}, {OK, WARN, OK} },
            { "BRAKE PIPE", 10, 17, 0, 2, "%.1f bar", {5.0, 5.0, 3.4}, {0}, {OK, WARN, OK} },
            { "DRIVER", 27, 9.5, 1, 0, NULL, {0}, {"ATTENTIVE", "DISTRACTED", "INFORMED"}, {OK, FAIL, OK} },
            { "SPEED", 27, 12, 1, 1, "%.0f km/h", {179, 179, 80}, {0}, {OK, FAIL, OK} },
            { "TRACK MAP", 29, 15, 1, 2, NULL, {0}, {"OK", "CURVE 80 KM/H", "IN CONTROL"}, {OK, WARN, OK} },
        },
        .fault = "SYSTEM ERROR: 179 km/h, curve limit 80 km/h, no auto braking",
        .before = {
            "compares speed with the track map ahead", "knows this train's braking at its load",
            "plans braking points for every curve", "rule: onboard speed check never ends",
            "driver in command, Stabilizer assists", "brakes and traction ready, normal limits",
            "checks speed against every limit",
        },
        .layer = {
            "Observation: speed 179 km/h vs curve limit 80 ahead",
            "Calibration: braking curve for this train and load",
            "Prediction: must brake now to reach 80 km/h in time",
            "Prevention: onboard map supervises where ERTMS ended",
            "Decision: brake; driver can override locally",
            "Actuation: traction off, brake pipe 5.0 -> 3.4 bar",
            "Verification: 80 km/h reached 400 m before the curve",
        },
        .after = {
            "keeps checking speed against track map", "braking data added to train baseline",
            "next curves planned at safe speed", "onboard supervision stays active",
            "driver informed, back in control", "traction restored only below the limit",
            "event logged for operator and developers",
        },
        .result = "STABILIZED: curve taken at 80 km/h, no derailment",
        .without = "FAILED: 179 km/h into the 80 km/h curve - derailment",
        .cmp = { { "Speed at curve", "179 km/h", "80 km/h" },
                 { "Supervision", "none after ERTMS ended", "onboard map + sensors" },
                 { "Outcome", "derailment", "curve taken safely" } },
        .chain = { {"TRACK MAP", "onboard"}, {"ODOMETRY", "resmgr"}, {"IPC", "MsgSend"},
                   {"SPEED CHECK", "process"}, {"BRAKES", "actuator"} },
        .fault_node = 3, .guard_node = 3, .guard = "Prevention adds onboard speed supervision",
    },
    {
        .machine = "CAR - SELF-DRIVING TEST", .title = "Car: object ahead at night, class keeps changing",
        .incident = 10, .icon = icon_car, .motion_part = 2, .nparts = 6, .parts = {
            { "SAFETY DRIVER", 14, 7.5, 0, 0, NULL, {0}, {"MONITORING", "LOOKING DOWN", "ALERTED"}, {OK, WARN, OK} },
            { "EMERGENCY BRAKE", 8, 15, 0, 1, NULL, {0}, {"OFF IN AUTO", "NOT BRAKING", "APPLIED"}, {WARN, FAIL, OK} },
            { "SPEED", 24, 15, 0, 2, "%.0f km/h", {69, 69, 0}, {0}, {OK, FAIL, OK} },
            { "LIDAR + RADAR", 29.5, 11.5, 1, 0, NULL, {0}, {"ROAD CLEAR", "OBJECT 5.6 S", "TRACKED"}, {OK, WARN, OK} },
            { "CLASSIFIER", 19, 7, 1, 1, NULL, {0}, {"OK", "CAR/BIKE/OTHER", "OBSTACLE"}, {OK, FAIL, OK} },
            { "PATH HISTORY", 22, 12, 1, 2, NULL, {0}, {"KEPT", "RESET ON CHANGE", "KEPT"}, {OK, FAIL, OK} },
        },
        .fault = "SYSTEM ERROR: object 5.6 s ahead, class flips, no braking",
        .before = {
            "fuses lidar, radar and camera tracks", "knows this car's normal tracking noise",
            "predicts paths of every tracked object", "flags: auto emergency brake is off",
            "safety driver in command, can override", "brakes ready, normal limits",
            "checks each plan against the sensors",
        },
        .layer = {
            "Observation: object 5.6 s ahead; class keeps flipping",
            "Calibration: flip rate far above this car's baseline",
            "Prediction: unknown object will cross our lane",
            "Prevention: unknown = obstacle; path history kept",
            "Decision: brake now; safety driver alerted",
            "Actuation: emergency brake applied, hazards on",
            "Verification: stopped about 40 m before the object",
        },
        .after = {
            "keeps tracking the object until clear", "classifier event added to car baseline",
            "path clear, safe speed to continue", "unknown objects stay treated as obstacles",
            "safety driver decides when to continue", "car held stopped, hazards on",
            "event log for developers and reviewers",
        },
        .result = "STABILIZED: stopped safely before the object",
        .without = "FAILED: no timely braking - collision",
        .cmp = { { "Object class", "flips, history reset", "obstacle, history kept" },
                 { "Braking", "none in time", "emergency brake, early" },
                 { "Outcome", "collision", "safe stop" } },
        .chain = { {"LIDAR/RADAR", "hardware"}, {"SENSOR DRV", "resmgr"}, {"IPC", "MsgSend"},
                   {"PERCEPTION", "process"}, {"BRAKE ECU", "CAN bus"} },
        .fault_node = 3, .guard_node = 3, .guard = "Prevention: an unknown object is an obstacle",
    },
    {
        .machine = "DRONE - LIGHT SHOW FLEET", .title = "Drone: GPS signals interfered with during a show",
        .incident = 13, .icon = icon_drone, .motion_part = -1, .nparts = 6, .parts = {
            { "MOTOR 1", 8, 4, 0, 0, "%.0f%% power", {60, 95, 0}, {0}, {OK, FAIL, OK} },
            { "GPS", 13, 10, 0, 1, NULL, {0}, {"LOCKED", "POSITION JUMPS", "IGNORED"}, {OK, FAIL, WARN} },
            { "MOTOR 3", 8, 16, 0, 2, "%.0f%% power", {60, 20, 0}, {0}, {OK, FAIL, OK} },
            { "IMU + CAMERA", 24, 4, 1, 0, NULL, {0}, {"OK", "DISAGREE W/ GPS", "PRIMARY"}, {OK, WARN, OK} },
            { "SHOW LINK", 19, 9, 1, 1, NULL, {0}, {"CONNECTED", "INTERFERED", "LOCAL ONLY"}, {OK, WARN, WARN} },
            { "SPACING", 16, 12, 1, 2, "%.1f m", {3.0, 0.5, 3.0}, {0}, {OK, FAIL, OK} },
        },
        .fault = "SYSTEM ERROR: GPS position jumps, drone drifts toward others",
        .before = {
            "compares GPS with IMU and camera motion", "knows this drone's normal position noise",
            "quantum backend + onboard fallback model", "rule: no single source steers the drone",
            "show operator in command over the link", "motors ready, normal limits",
            "checks position and spacing every cycle",
        },
        .layer = {
            "Observation: GPS jumps, IMU and camera disagree",
            "Calibration: jumps far outside this drone's baseline",
            "Prediction: onboard model: spacing lost in 2 s",
            "Prevention: GPS ranked below IMU + camera",
            "Decision: decides alone: hold, then land",
            "Actuation: motors rebalanced, controlled landing",
            "Verification: landed in safe zone, spacing kept",
        },
        .after = {
            "keeps watching GPS until it is clean", "interference event added to the baseline",
            "no flight until position sources agree", "GPS stays ignored while it disagrees",
            "operator told; decides on next flight", "motors off, landed and disarmed",
            "event log for operator and developers",
        },
        .result = "STABILIZED: controlled landing, no drone falls",
        .without = "FAILED: wrong position, drone falls from the sky",
        .cmp = { { "Position", "GPS only (interfered)", "IMU + camera, GPS out" },
                 { "Spacing", "0.5 m, collisions", "3.0 m kept" },
                 { "Outcome", "drone falls", "controlled landing" } },
        .chain = { {"GPS", "hardware"}, {"GNSS DRV", "resmgr"}, {"IPC", "MsgSend"},
                   {"FLIGHT CTRL", "process"}, {"MOTORS", "actuator"} },
        .fault_node = 0, .guard_node = 2, .guard = "Prevention ranks GPS below IMU + camera", .autonomous = 1,
    },
    {
        .machine = "SPACECRAFT - MARS LANDER", .title = "Space: priority inversion on the lander computer",
        .incident = 17, .icon = icon_space, .motion_part = -1, .nparts = 6, .parts = {
            { "WEATHER (LOW)", 5, 10, 0, 0, NULL, {0}, {"RUNNING", "HOLDS MUTEX", "DONE, PRIO LOW"}, {OK, WARN, OK} },
            { "BUS MUTEX", 12, 10, 0, 1, NULL, {0}, {"FREE", "LOCKED", "INHERIT ON"}, {OK, FAIL, OK} },
            { "BUS TASK (HIGH)", 16, 11, 0, 2, NULL, {0}, {"RUNNING", "BLOCKED", "RUNNING"}, {OK, FAIL, OK} },
            { "COMMS (MEDIUM)", 16, 3, 1, 0, NULL, {0}, {"RUNNING", "USES THE CPU", "RUNNING"}, {OK, WARN, OK} },
            { "WATCHDOG", 20, 10, 1, 1, NULL, {0}, {"OK", "RESET PENDING", "SATISFIED"}, {OK, FAIL, OK} },
            { "BUS CYCLE", 26, 10, 1, 2, "%.0f ms", {125, 500, 125}, {0}, {OK, FAIL, OK} },
        },
        .fault = "SYSTEM ERROR: high-priority bus task blocked by low task",
        .before = {
            "traces scheduling and mutex waits", "knows the normal 125 ms bus cycle",
            "predicts the deadline margin each cycle", "rule: shared locks inherit priority",
            "ground contact only in short windows", "spare CPU time reserved for recovery",
            "checks every bus cycle meets its deadline",
        },
        .layer = {
            "Observation: bus task waits on a mutex held by weather",
            "Calibration: wait time far above this lander's baseline",
            "Prediction: watchdog reset in under 1 s",
            "Prevention: priority inheritance boosts weather task",
            "Decision: onboard only, no ground contact needed",
            "Actuation: weather task ends, mutex freed, bus runs",
            "Verification: bus cycle back to 125 ms, no reset",
        },
        .after = {
            "keeps tracing mutex waits", "boosted case added to the baseline",
            "deadline margin back to normal", "priority inheritance stays on",
            "reported at the next ground contact", "no resets, science data keeps flowing",
            "trace sent home for developers",
        },
        .result = "STABILIZED: no reset, bus cycle back to 125 ms",
        .without = "FAILED: watchdog resets, data lost again and again",
        .cmp = { { "Bus task", "blocked by low task", "runs on time" },
                 { "Mutex", "no inheritance", "priority inheritance" },
                 { "Outcome", "repeated resets", "no reset" } },
        .chain = { {"WEATHER", "prio low"}, {"BUS MUTEX", "shared lock"}, {"BUS TASK", "prio high"},
                   {"SCHEDULER", "procnto"}, {"WATCHDOG", "timer"} },
        .fault_node = 1, .guard_node = 1, .guard = "Prevention: priority inheritance on the mutex", .autonomous = 1,
    },
};
#define NSCEN (int)(sizeof SCEN / sizeof SCEN[0])

/* ---------- per-part details: what it does, who it works with, what Stabilizer does ---------- */

enum { L_OBS = 1, L_CAL = 2, L_PRED = 4, L_PREV = 8, L_DEC = 16, L_ACT = 32, L_VER = 64 };

typedef struct { int to; const char *rel; } link_t;

typedef struct {
    const char *role, *stab;
    int layers;             /* L_* bitmask of layers acting on this part */
    link_t links[3];        /* rel == NULL marks an unused slot */
} part_info_t;

static const part_info_t INFO[][6] = {
    { /* aircraft: 0 STAB TRIM, 1 PITCH, 2 ALTITUDE, 3 AoA LEFT, 4 AoA RIGHT, 5 AUTO TRIM */
        { "Tail stabilizer: sets the nose-up/down balance", "Returned to 6.0 units after auto trim stopped",
          L_ACT | L_VER, { {5, "moved by auto trim commands"}, {1, "lower units push the nose down"} } },
        { "Nose angle above or below the horizon", "Back to +3 deg, verified every cycle",
          L_PRED | L_VER, { {0, "follows the stabilizer trim"}, {2, "nose down means losing height"} } },
        { "Height above sea level", "Loss stopped, 5000 ft regained",
          L_PRED | L_VER, { {1, "falls while the nose points down"} } },
        { "Left angle-of-attack vane on the nose", "Isolated: 21 deg off from the right vane",
          L_OBS | L_CAL | L_PREV, { {4, "should agree within about 1 deg"}, {5, "its bad value triggered auto trim"} } },
        { "Right angle-of-attack vane on the nose", "Promoted to primary after the cross-check",
          L_OBS | L_CAL, { {3, "disagrees by 21 deg: one is wrong"}, {5, "now its only trusted input"} } },
        { "Automatic trim function in flight control", "Inhibited: never acts on one sensor alone",
          L_PREV | L_DEC | L_ACT, { {3, "was fed by the left AoA only"}, {0, "commands the stabilizer trim"} } },
    },
    { /* train: 0 PROTECTION, 1 TRACTION, 2 BRAKE PIPE, 3 DRIVER, 4 SPEED, 5 TRACK MAP */
        { "Trackside train protection: ERTMS, then ASFA", "Backed by onboard map supervision",
          L_OBS | L_PREV, { {5, "onboard map covers where it ends"}, {4, "ASFA did not enforce the curve"} } },
        { "Electric motors that pull the train", "Cut to 0% before braking starts",
          L_ACT, { {4, "power off lets speed drop"}, {2, "never pull and brake at the same time"} } },
        { "Air line: lower pressure = stronger brakes", "Controlled service brake, no emergency jerk",
          L_DEC | L_ACT, { {4, "5.0 -> 3.4 bar takes 179 to 80 km/h"}, {1, "brakes only after traction is off"},
                           {5, "braking point from the track map"} } },
        { "Driver in the cab", "Informed; can override at the local console",
          L_DEC, { {4, "did not brake in time (distracted)"}, {0, "no automatic backup for the curve"} } },
        { "Train speed from wheel sensors and GPS", "Verified: 80 km/h 400 m before the curve",
          L_OBS | L_VER, { {5, "compared with the curve limit ahead"}, {2, "brakes bring it down"} } },
        { "Onboard track map: curves and speed limits", "Supervises speed where ERTMS ended",
          L_OBS | L_CAL | L_PRED, { {0, "takes over where ERTMS ends"}, {4, "knows the curve ahead is 80 km/h"},
                                    {2, "sets the braking point"} } },
    },
    { /* car: 0 SAFETY DRIVER, 1 EMERGENCY BRAKE, 2 SPEED, 3 LIDAR + RADAR, 4 CLASSIFIER, 5 PATH HISTORY */
        { "Human backup driver watching the road", "Alerted early; can take over at any time",
          L_DEC, { {1, "was expected to brake by hand"}, {3, "sees what the sensors report"} } },
        { "Automatic emergency braking", "Re-armed by Stabilizer, applied on decision",
          L_PREV | L_DEC | L_ACT, { {2, "brings the car to a stop"}, {4, "waited for a stable class"} } },
        { "Vehicle speed", "Brought to 0 km/h before the object",
          L_PRED | L_VER, { {1, "emergency brake slows it"}, {5, "sets the time to reach the object"} } },
        { "Lidar and radar: detect objects at night", "Object tracked from 5.6 s out",
          L_OBS, { {4, "sends each detection to be classified"}, {5, "feeds the object's path"} } },
        { "Decides what the object is", "Unknown class treated as an obstacle",
          L_OBS | L_CAL | L_PREV, { {5, "each class change reset the path"}, {1, "obstacle triggers the brake"} } },
        { "Track history used to predict motion", "Kept across class changes: crossing seen",
          L_PRED | L_PREV, { {4, "was reset on every class change"}, {2, "crossing path vs our speed"} } },
    },
    { /* drone: 0 MOTOR 1, 1 GPS, 2 MOTOR 3, 3 IMU + CAMERA, 4 SHOW LINK, 5 SPACING */
        { "Front-left rotor: lift and attitude", "Controlled descent, off after landing",
          L_ACT, { {2, "balances the drone together with it"}, {1, "was fighting a wrong GPS position"} } },
        { "Satellite position for navigation", "Ignored while it disagrees with the IMU",
          L_OBS | L_CAL | L_PREV, { {3, "cross-checked against IMU + camera"}, {5, "wrong position breaks the spacing"} } },
        { "Rear-left rotor: lift and attitude", "Rebalanced, level descent, then off",
          L_ACT, { {0, "same side, holds attitude with it"} } },
        { "Inertial sensors + downward camera", "Promoted to primary position source",
          L_OBS | L_CAL, { {1, "says the GPS jumps are not real"}, {0, "steers the motors now"} } },
        { "Link to the show ground station", "Local only: the drone decides on its own",
          L_DEC, { {1, "interfered with at the same time"}, {5, "cannot coordinate spacing now"} } },
        { "Distance to the neighbouring drones", "Kept at 3.0 m during the landing",
          L_PRED | L_VER, { {1, "follows the position estimate"}, {3, "held by IMU + camera"} } },
    },
    { /* space: 0 WEATHER, 1 BUS MUTEX, 2 BUS TASK, 3 COMMS, 4 WATCHDOG, 5 BUS CYCLE */
        { "Low-priority weather data task", "Boosted by inheritance, finishes fast",
          L_PREV | L_ACT, { {1, "holds the bus mutex"}, {3, "was kept off the CPU by comms"} } },
        { "Lock shared by the bus and weather tasks", "Priority inheritance switched on",
          L_OBS | L_PREV, { {2, "the high task waits for it"}, {0, "owned by the low task"} } },
        { "High-priority information bus manager", "Runs again within its cycle",
          L_OBS | L_VER, { {1, "blocked waiting for the mutex"}, {4, "must finish every cycle"} } },
        { "Medium-priority communications task", "Preempted by the boosted weather task",
          L_OBS | L_PRED, { {0, "kept the low task off the CPU"} } },
        { "Resets the computer if the bus misses", "Satisfied: no reset needed",
          L_PRED | L_VER, { {2, "checks it finished each cycle"}, {5, "sees the cycle time"} } },
        { "Time of one bus cycle (8 per second)", "Back to 125 ms, verified",
          L_OBS | L_VER, { {2, "set by the bus task"}, {4, "too long triggers a reset"} } },
    },
};

static const char *LAYER_NAME[7] = {
    "1 OBSERVATION", "2 CALIBRATION", "3 PREDICTION", "4 PREVENTION",
    "5 DECISION", "6 ACTUATION", "7 VERIFICATION",
};
static const char *LAYER_ROLE[7] = {
    "watch IPC, thermal, sensors", "learn per-machine baseline", "quantum + classical fallback",
    "proactive load shedding", "operator override first", "self-repair, redistribute",
    "feedback loop + FSD",
};

/* ---------- timeline helpers ---------- */

static double clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

/* bypass = scenario runs without Stabilizer: the fault is never contained or repaired. */
static int part_phase(double t, int bypass) { return t < T_FAULT ? 0 : bypass || t < T_FIX_END ? 1 : 2; }

static double part_value(const part_t *p, double t, int bypass)
{
    if (t < T_FAULT) return p->v[0];
    if (bypass || t < T_FIX_START) return p->v[0] + (p->v[1] - p->v[0]) * clamp01(t - T_FAULT);
    return p->v[1] + (p->v[2] - p->v[1]) * clamp01((t - T_FIX_START) / (T_FIX_END - T_FIX_START));
}

enum { PH_BEFORE, PH_DURING, PH_AFTER };
static const char *PHASE_NAME[3] = { "BEFORE", "DURING", "AFTER" };
static int scen_phase(double t) { return t < T_FAULT ? PH_BEFORE : t < T_FIX_END ? PH_DURING : PH_AFTER; }

/* "Observation: text" -> "text" (the layer name is already on the row) */
static const char *layer_tail(const char *s)
{
    const char *p = strstr(s, ": ");
    return p ? p + 2 : s;
}

static uint32_t health_color(health_t h) { return h == OK ? C_OK : h == WARN ? C_WARN : C_ALERT; }

static const char *machine_status(double t, int bypass, uint32_t *col, int blink)
{
    if (t < T_FAULT) { *col = C_OK; return "NORMAL"; }
    if (bypass) {
        if (t < T_FIX_END) { *col = blink ? C_ALERT : 0x7A2020; return "SYSTEM ERROR"; }
        *col = C_ALERT;
        return "FAILED";
    }
    if (t < LAYER_T(0)) { *col = blink ? C_ALERT : 0x7A2020; return "SYSTEM ERROR"; }
    if (t < T_FIX_END) { *col = C_WARN; return "STABILIZING"; }
    *col = C_OK;
    return "STABILIZED";
}

/* ---------- state (shared by the render loop and the IPC thread; guard with lock) ---------- */

typedef enum { SEL_NONE, SEL_PART, SEL_OVERVIEW } sel_mode_t;
typedef enum { VIEW_GLOBAL, VIEW_DEVICE, VIEW_INCIDENTS, VIEW_CORE } view_mode_t;

typedef struct { int started, confirmed, bypass; double t0; } device_state_t;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static struct {
    view_mode_t view;
    int sel;                /* device shown in VIEW_DEVICE */
    int last;               /* last started device (-1 = none), shown by the stabilizer view in global */
    sel_mode_t mode;
    int part;               /* selected part when mode == SEL_PART */
    int hover_x, hover_y;
    double hover_at;
    int buttons;
    char zoom[STABILIZER_CMD_MAX + 16];  /* last command, shown zoomed in */
    double zoom_at;
    int inc_domain;         /* incidents filter: -1 = all domains */
    int inc_sel;            /* selected incident (index into INCIDENTS), -1 = none */
    int compare;            /* explanation shows WITHOUT vs WITH: -2 off, -1 all devices, else device */
    int system;             /* explanation shows the live system monitor */
    int boot;               /* explanation shows the boot timeline */
    double boot_at;         /* when the boot replay started */
    int zoom_target;        /* fullscreen window: -1 none, 0 machine, 1 stabilizer, 2 explanation, 3 terminal */
    double notice_at, notice_until;   /* fullscreen IP notice */
    char player[1024];      /* pending RUN script for the command line ("" = none) */
    device_state_t dev[NSCEN];
} ui = { .view = VIEW_GLOBAL, .last = -1, .part = -1, .inc_domain = -1, .inc_sel = -1, .compare = -2, .zoom_target = -1 };

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

/* Scenario time of a device: 0 while idle (NORMAL), then runs once and holds at the end. */
static double dev_time(int i, double now)
{
    if (!ui.dev[i].started) return 0;
    double t = now - ui.dev[i].t0;
    return t > SCEN_LEN ? SCEN_LEN : t;
}

static void start_device(int i, double now, int bypass)
{
    ui.dev[i].started = 1;
    ui.dev[i].confirmed = 0;
    ui.dev[i].bypass = bypass;
    ui.dev[i].t0 = now;
    ui.last = i;
}

static int focus_device(void) { return ui.view == VIEW_DEVICE ? ui.sel : ui.last; }

static void show_device(int i)
{
    ui.compare = -2;
    ui.system = 0;
    ui.boot = 0;
    ui.view = VIEW_DEVICE;
    ui.sel = i;
    ui.mode = SEL_NONE;
    ui.part = -1;
}

static void show_global(void)
{
    ui.compare = -2;
    ui.system = 0;
    ui.boot = 0;
    ui.view = VIEW_GLOBAL;
    ui.mode = SEL_NONE;
    ui.part = -1;
}

static void show_incidents(int domain)
{
    ui.compare = -2;
    ui.system = 0;
    ui.boot = 0;
    ui.view = VIEW_INCIDENTS;
    ui.inc_domain = domain;
    ui.inc_sel = -1;
}


/* ---------- system modules: the 7 layer processes and a live system snapshot ---------- */

static const char *LAYER_BIN[7] = {
    "stabilizer-observation", "stabilizer-calibration", "stabilizer-prediction", "stabilizer-prevention",
    "stabilizer-decision", "stabilizer-actuation", "stabilizer-verification",
};
static char exe_dir[PATH_MAX] = ".";
static pid_t layer_pid[7];

static int layer_alive(int i)
{
    if (layer_pid[i] <= 0) return 0;
    int st;
    if (waitpid(layer_pid[i], &st, WNOHANG) == layer_pid[i]) { layer_pid[i] = 0; return 0; }   /* exited */
    return kill(layer_pid[i], 0) == 0;
}

static int layers_loaded(void)
{
    int n = 0;
    for (int i = 0; i < 7; i++) n += layer_alive(i);
    return n;
}

/* Start the layer programs that are not running yet as resident QNX processes. */
static int load_layers(void)
{
    extern char **environ;
    int started = 0;
    for (int i = 0; i < 7; i++) {
        if (layer_alive(i)) continue;
        char path[PATH_MAX + 64];
        char *args[] = { (char *)LAYER_BIN[i], "-r", NULL };
        snprintf(path, sizeof path, "%s/%s", exe_dir, LAYER_BIN[i]);
        pid_t pid;
        if (posix_spawn(&pid, path, NULL, NULL, args, environ) == 0) { layer_pid[i] = pid; started++; }
        else layer_pid[i] = 0;
    }
    return started;
}

static void unload_layers(void)
{
    for (int i = 0; i < 7; i++) {
        if (layer_alive(i)) kill(layer_pid[i], SIGTERM);
        layer_pid[i] = 0;
    }
}

static struct {
    char os[1100];
    int cpus, procs;
    long mem_total_mb, mem_free_mb, uptime_s;
    pid_t term_pid;
} sys;

static void sample_system(double now)
{
    struct utsname u;
    if (uname(&u) == 0) snprintf(sys.os, sizeof sys.os, "%s %s %s %s", u.sysname, u.release, u.machine, u.nodename);
#ifdef __QNX__
    sys.cpus = _syspage_ptr->num_cpu;
    struct asinfo_entry *as = SYSPAGE_ENTRY(asinfo);
    const char *str = SYSPAGE_ENTRY(strings)->data;
    unsigned long long total = 0;
    for (int i = 0, n = SYSPAGE_ENTRY_SIZE(asinfo) / sizeof *as; i < n; i++)
        if (!strcmp(str + as[i].name, "ram")) total += as[i].end - as[i].start + 1;
    sys.mem_total_mb = (long)(total >> 20);
    struct stat st;   /* on QNX, the size of /proc is the free memory */
    sys.mem_free_mb = stat("/proc", &st) == 0 ? (long)(st.st_size >> 20) : 0;
#else
    long page = sysconf(_SC_PAGESIZE);
    sys.cpus = (int)sysconf(_SC_NPROCESSORS_ONLN);
    sys.mem_total_mb = sysconf(_SC_PHYS_PAGES) * (page / 1024) / 1024;
    sys.mem_free_mb = sysconf(_SC_AVPHYS_PAGES) * (page / 1024) / 1024;
#endif
    sys.uptime_s = (long)now;
    sys.procs = 0;
    sys.term_pid = 0;
    DIR *d = opendir("/proc");
    for (struct dirent *e; d && (e = readdir(d));) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        sys.procs++;
#ifdef __QNX__
        char path[64], exe[PATH_MAX] = "";
        snprintf(path, sizeof path, "/proc/%s/exefile", e->d_name);
        FILE *f = fopen(path, "r");
        if (f) {
            if (fgets(exe, sizeof exe, f) && strstr(exe, "stabilizer-term")) sys.term_pid = atoi(e->d_name);
            fclose(f);
        }
#endif
    }
    if (d) closedir(d);
}

/* ---------- where Stabilizer runs inside QNX: live process map and loaded libraries ---------- */

/* QNX system services by ring sector (process basenames as seen in /proc/<pid>/exefile). */
static const struct { const char *label; const char *names[7]; } SERVICES[] = {
    { "DRIVERS",      { "devb-eide", "devc-con-hid", "devc-pty", "pci-server", "io-usb-otg", "io-hid", NULL } },
    { "FILE SYSTEMS", { "fsevmgr", "pipe", "mqueue", NULL } },
    { "NETWORKING",   { "io-sock", "dhcpcd", "sshd", "qconn", NULL } },
    { "GRAPHICS",     { "screen", "drm-vmwgfx", NULL } },
    { "SYSTEM",       { "slogger2", "random", "dumper", NULL } },
};
#define NSERVICES (int)(sizeof SERVICES / sizeof SERVICES[0])

/* What each layer works with inside QNX; "now" = used by the current code, else planned. */
static const struct { const char *with; int now; } LAYER_WITH[7] = {
    { "kernel trace (TraceEvent)", 1 },
    { "file system: baselines /data", 0 },
    { "libm; io-sock (quantum link)", 0 },
    { "scheduler: priorities", 0 },
    { "operator console (devc-pty)", 0 },
    { "process manager (procnto)", 0 },
    { "slogger2 + kernel trace", 0 },
};

static struct {
    int kernel_pid;
    char kernel[48];
    int svc_pid[NSERVICES][7];
    int services_up, total;
    char layer_libs[160], demo_libs[160];
    int sampled;
} arch;

static const char *base_name(const char *path)
{
    const char *b = strrchr(path, '/');
    return b ? b + 1 : path;
}

/* Shared libraries mapped into a process, from "pidin -p PID mem" (QNX; needs root). */
static void process_libs(int pid, char *out, size_t cap)
{
    out[0] = '\0';
#ifdef __QNX__
    char cmd[64], line[256];
    snprintf(cmd, sizeof cmd, "pidin -p %d mem 2>/dev/null", pid);
    FILE *f = popen(cmd, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char name[96];
        if (sscanf(line, " %95s", name) != 1 || !strstr(name, ".so")) continue;
        if (strstr(out, name)) continue;
        snprintf(out + strlen(out), cap - strlen(out), "%s%s", out[0] ? " " : "", name);
    }
    pclose(f);
#else
    (void)pid;
    (void)cap;
#endif
}

static void sample_arch(void)
{
    memset(&arch, 0, sizeof arch);
    DIR *d = opendir("/proc");
    for (struct dirent *e; d && (e = readdir(d));) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        arch.total++;
        char path[300], exe[PATH_MAX] = "";
        snprintf(path, sizeof path, "/proc/%.256s/exefile", e->d_name);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        if (!fgets(exe, sizeof exe, f)) exe[0] = '\0';
        fclose(f);
        exe[strcspn(exe, " \n")] = '\0';
        const char *b = base_name(exe);
        int pid = atoi(e->d_name);
        if (pid == 1) { arch.kernel_pid = 1; snprintf(arch.kernel, sizeof arch.kernel, "%.47s", b); }
        for (int g = 0; g < NSERVICES; g++)
            for (int k = 0; SERVICES[g].names[k]; k++)
                if (!strcmp(b, SERVICES[g].names[k]) && !arch.svc_pid[g][k]) {
                    arch.svc_pid[g][k] = pid;
                    arch.services_up++;
                }
    }
    if (d) closedir(d);
    for (int i = 0; i < 7; i++)
        if (layer_alive(i)) { process_libs((int)layer_pid[i], arch.layer_libs, sizeof arch.layer_libs); break; }
    process_libs((int)getpid(), arch.demo_libs, sizeof arch.demo_libs);
    arch.sampled = 1;
}

/* ---------- boot timeline: real process start times relative to the kernel start ---------- */

typedef struct { double t; int pid; char name[32]; const char *group; } boot_ev_t;
static boot_ev_t boot_ev[64];
static int boot_n;

#ifdef __QNX__

static const char *process_group(int pid, const char *name)
{
    if (pid == 1) return "KERNEL";
    if (!strncmp(name, "stabilizer-", 11)) return "STABILIZER";
    for (int g = 0; g < NSERVICES; g++)
        for (int k = 0; SERVICES[g].names[k]; k++)
            if (!strcmp(name, SERVICES[g].names[k])) return SERVICES[g].label;
    return NULL;   /* shells, tools and other short-lived processes are left out */
}

static int boot_cmp(const void *a, const void *b)
{
    double d = ((const boot_ev_t *)a)->t - ((const boot_ev_t *)b)->t;
    return d < 0 ? -1 : d > 0;
}

#endif

static void sample_boot(void)
{
    boot_n = 0;
#ifdef __QNX__
    double boot = (double)SYSPAGE_ENTRY(qtime)->boot_time;
    DIR *d = opendir("/proc");
    for (struct dirent *e; d && (e = readdir(d)) && boot_n < 64;) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        char path[300], exe[PATH_MAX] = "";
        snprintf(path, sizeof path, "/proc/%.256s/exefile", e->d_name);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        if (!fgets(exe, sizeof exe, f)) exe[0] = '\0';
        fclose(f);
        exe[strcspn(exe, " \n")] = '\0';
        int pid = atoi(e->d_name);
        const char *name = base_name(exe), *group = process_group(pid, name);
        if (!group) continue;
        snprintf(path, sizeof path, "/proc/%.256s/ctl", e->d_name);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        procfs_info info;
        if (devctl(fd, DCMD_PROC_INFO, &info, sizeof info, NULL) == EOK) {
            boot_ev_t *b = &boot_ev[boot_n++];
            b->t = info.start_time / 1e9 - boot;
            b->pid = pid;
            snprintf(b->name, sizeof b->name, "%.31s", name);
            b->group = group;
        }
        close(fd);
    }
    if (d) closedir(d);
    qsort(boot_ev, boot_n, sizeof boot_ev[0], boot_cmp);
#endif
}

static void show_core(void)
{
    ui.view = VIEW_CORE;
    ui.compare = -2;
    ui.system = 0;
    sample_arch();
}

/* ---------- layout ---------- */

#define HDR_H   40
#define TABS_Y  44
#define TABS_H  24
#define BOX_W   160
#define BOX_H   40
#define ICON_K  7
#define TITLE_H 36

#define C_GOLD      0xD4AF37
#define C_GOLD_DARK 0x1A1405
#define C_YELLOW    0xFFD400

static const char *TAB_LABEL[] = { "GLOBAL", "AIR", "TRAIN", "CAR", "DRONE", "SPACE", "INCIDENTS", "CORE", "RUN" };
#define NTABS (int)(sizeof TAB_LABEL / sizeof TAB_LABEL[0])
#define TAB_START (NTABS - 1)
#define TAB_CORE (NTABS - 2)
#define TAB_INCIDENTS (NTABS - 3)
static const char *DEV_KEY[NSCEN] = { "aircraft", "train", "car", "drone", "space" };
static const char *DEV_LABEL[NSCEN] = { "AIRCRAFT", "TRAIN", "CAR", "DRONE", "SPACE" };

#include "incidents.h"

static void tab_rect(const canvas_t *c, int i, int *x, int *w)
{
    *w = text_width(TAB_LABEL[i], 1) + 18;
    if (i == TAB_START) { *x = c->w - 10 - *w; return; }
    int px = 10;
    for (int j = 0; j < i; j++) px += text_width(TAB_LABEL[j], 1) + 18 + 6;
    *x = px;
}

static void icon_origin(const canvas_t *c, int *ox, int *oy)
{
    int top = TABS_Y + TABS_H;
    *ox = (c->w - 32 * ICON_K) / 2;
    *oy = top + (c->h - top - 56 - 20 * ICON_K) / 2;
}

static void part_box(const canvas_t *c, const part_t *p, int *bx, int *by)
{
    *bx = p->side ? c->w - 10 - BOX_W : 10;
    *by = TABS_Y + TABS_H + 8 + p->slot * 92;
}

static void part_anchor(const canvas_t *c, const part_t *p, int *ax, int *ay)
{
    int ox, oy;
    icon_origin(c, &ox, &oy);
    *ax = ox + (int)(p->ax * ICON_K);
    *ay = oy + (int)(p->ay * ICON_K);
}

static int part_linked(int idx, int a, int b)
{
    for (int i = 0; i < 3; i++) {
        if (INFO[idx][a].links[i].rel && INFO[idx][a].links[i].to == b) return 1;
        if (INFO[idx][b].links[i].rel && INFO[idx][b].links[i].to == a) return 1;
    }
    return 0;
}

/* Global view: hub in the middle, one card per device. */
#define CARD_W 150
#define CARD_H 100
static void card_rect(const canvas_t *c, int i, int *x, int *y)
{
    static const int col[NSCEN] = { 0, 2, 0, 2, 1 };  /* aircraft, train, car, drone, space */
    static const int row[NSCEN] = { 0, 0, 1, 1, 0 };
    *x = col[i] == 0 ? 12 : col[i] == 2 ? c->w - 12 - CARD_W : (c->w - CARD_W) / 2;
    *y = TABS_Y + TABS_H + 10 + row[i] * (c->h - TABS_Y - TABS_H - 20 - CARD_H);
}

static void hub_pos(const canvas_t *c, int *x, int *y)
{
    *x = c->w / 2;
    *y = TABS_Y + TABS_H + 10 + CARD_H + (c->h - TABS_Y - TABS_H - 10 - CARD_H) / 2;
}

/* ---------- views ---------- */

static void pill(canvas_t *c, int right, int y, const char *label, uint32_t col)
{
    int w = text_width(label, 1) + 16;
    fill(c, right - w, y, w, 22, col);
    text_bold(c, right - w + 8, y + 4, C_BG, label);
}

/* Animated link: base line plus pulses travelling from a to b. */
static void flow(canvas_t *c, int ax, int ay, int bx, int by, unsigned tick, double speed, uint32_t col, uint32_t pulse)
{
    line(c, ax, ay, bx, by, 2, col);
    for (int p = 0; p < 2; p++) {
        double f = fmod(tick * speed + p * 0.5, 1.0);
        disc(c, ax + (int)((bx - ax) * f), ay + (int)((by - ay) * f), 4, pulse);
    }
}

/* Darken a region so an overlay stands out. */
static void shade(canvas_t *c, int x, int y, int w, int h)
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < c->h; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < c->w; i++) {
            uint32_t *p = &c->px[j * c->stride + i];
            *p = (*p >> 2) & 0x3F3F3F;
        }
}

static void draw_buttons(canvas_t *c)
{
    for (int i = 0; i < NTABS; i++) {
        int x, w, on;
        tab_rect(c, i, &x, &w);
        if (i == 0) on = ui.view == VIEW_GLOBAL;
        else if (i == TAB_START) on = 0;
        else if (i == TAB_INCIDENTS) on = ui.view == VIEW_INCIDENTS;
        else if (i == TAB_CORE) on = ui.view == VIEW_CORE;
        else if (ui.view == VIEW_INCIDENTS) on = ui.inc_domain == i - 1;
        else on = ui.view == VIEW_DEVICE && ui.sel == i - 1;
        uint32_t bg = i == TAB_START ? C_OK : on ? (i == TAB_INCIDENTS || i == TAB_CORE ? C_GOLD : C_ACCENT) : C_CARD;
        fill(c, x, TABS_Y, w, TABS_H, bg);
        if (i > 0 && i < TAB_INCIDENTS && ui.dev[i - 1].started) fill(c, x, TABS_Y + TABS_H - 3, w, 3, C_WARN);
        text_bold(c, x + 9, TABS_Y + 5, i == TAB_START || on ? C_BG : C_FG, TAB_LABEL[i]);
    }
}

static void draw_zoom(canvas_t *c, double now)
{
    double a = now - ui.zoom_at;
    if (ui.zoom_at <= 0 || a > 3.0) return;
    const char *label = "COMMAND RECEIVED - QNX MsgSend";
    int scale = text_width(ui.zoom, 2) + 40 <= c->w - 20 ? 2 : 1;
    int full_w = text_width(ui.zoom, scale) + 40, full_h = 30 + FONT_H * scale + 18;
    double grow = clamp01(a / 0.25);
    int w = (int)(full_w * (0.3 + 0.7 * grow)), h = (int)(full_h * (0.3 + 0.7 * grow));
    int x = (c->w - w) / 2, y = (c->h - h) / 2;
    shade(c, x - 6, y - 6, w + 12, h + 12);
    fill(c, x, y, w, h, C_CARD_HI);
    frame(c, x, y, w, h, 3, a > 2.6 ? C_LINE : C_GOLD);
    if (grow < 1) return;
    text(c, x + 20, y + 10, 1, C_GOLD, label);
    text(c, x + 20, y + 30, scale, C_FG, ui.zoom);
}

static void draw_global(canvas_t *c, unsigned tick, double now)
{
    int hx, hy;
    hub_pos(c, &hx, &hy);
    for (int i = 0; i < NSCEN; i++) {
        int x, y, blink = (tick / (FPS / 3)) % 2;
        card_rect(c, i, &x, &y);
        double t = dev_time(i, now);
        uint32_t scol;
        const char *status = machine_status(t, ui.dev[i].bypass, &scol, blink);
        int ex = x + CARD_W / 2, ey = y + (y < hy ? CARD_H : 0);
        if (x + CARD_W < hx - 60) { ex = x + CARD_W; ey = y + CARD_H / 2; }
        else if (x > hx + 60) { ex = x; ey = y + CARD_H / 2; }
        int fault = ui.dev[i].started && t >= T_FAULT && (ui.dev[i].bypass || t < T_FIX_END);
        flow(c, ex, ey, hx, hy, tick + (unsigned)i * 7, fault ? 0.05 : 0.015, fault ? scol : C_LINE,
             fault ? scol : C_ACCENT);

        int hovered = ui.hover_at > 0 && now - ui.hover_at < 3 && ui.hover_x >= x && ui.hover_x < x + CARD_W &&
                      ui.hover_y >= y && ui.hover_y < y + CARD_H;
        fill(c, x, y, CARD_W, CARD_H, hovered ? C_CARD_HI : C_CARD);
        frame(c, x, y, CARD_W, CARD_H, fault ? 2 : 1, ui.dev[i].started ? scol : hovered ? C_DIM : C_LINE);
        text_bold(c, x + 8, y + 5, C_FG, DEV_LABEL[i]);
        double motion = 1.0;
        SCEN[i].icon(c, x + (CARD_W - 32 * 3) / 2, y + 22, 3, tick, motion);
        text_bold(c, x + 8, y + CARD_H - 19, scol, status);
    }
    int pr = 52 + (int)((tick % FPS) * 8 / FPS);
    ring(c, hx, hy, pr, 2, (tick % FPS) < FPS / 2 ? C_ACCENT : C_LINE);
    disc(c, hx, hy, 50, C_CARD_HI);
    ring(c, hx, hy, 50, 3, C_ACCENT);
    text_bold(c, hx - text_width("QNX 8.0", 1) / 2, hy - 16, C_FG, "QNX 8.0");
    text(c, hx - text_width("STABILIZER", 1) / 2, hy + 2, 1, C_ACCENT, "STABILIZER");
}

static void draw_device(canvas_t *c, int idx, double t, unsigned tick, double now)
{
    const scenario_t *sc = &SCEN[idx];
    int blink = (tick / (FPS / 3)) % 2;
    int ox, oy;
    icon_origin(c, &ox, &oy);
    double motion = sc->motion_part >= 0
        ? part_value(&sc->parts[sc->motion_part], t, ui.dev[idx].bypass) / sc->parts[sc->motion_part].v[0] : 1.0;
    sc->icon(c, ox, oy, ICON_K, tick, motion);
    if (ui.mode == SEL_OVERVIEW) frame(c, ox - 8, oy - 8, 32 * ICON_K + 16, 20 * ICON_K + 16, 2, C_ACCENT);

    for (int a = 0; a < sc->nparts; a++)
        for (int b = a + 1; b < sc->nparts; b++) {
            int show = ui.mode == SEL_OVERVIEW ? part_linked(idx, a, b)
                     : ui.mode == SEL_PART && (a == ui.part || b == ui.part) && part_linked(idx, a, b);
            if (!show) continue;
            int from = ui.mode == SEL_PART && b == ui.part ? b : a, to = from == a ? b : a;
            int x0, y0, x1, y1;
            part_anchor(c, &sc->parts[from], &x0, &y0);
            part_anchor(c, &sc->parts[to], &x1, &y1);
            flow(c, x0, y0, x1, y1, tick, 0.025, C_ACCENT, C_FG);
        }

    int ph = part_phase(t, ui.dev[idx].bypass);
    for (int i = 0; i < sc->nparts; i++) {
        const part_t *p = &sc->parts[i];
        health_t h = p->h[ph];
        uint32_t hc = health_color(h);
        int bx, by, axp, ayp;
        part_box(c, p, &bx, &by);
        part_anchor(c, p, &axp, &ayp);
        int sel = ui.mode == SEL_PART && ui.part == i;
        int related = ui.mode == SEL_PART && !sel && part_linked(idx, ui.part, i);
        int dim = ui.mode == SEL_PART && !sel && !related;

        line(c, p->side ? bx : bx + BOX_W, by + BOX_H / 2, axp, ayp, 1, dim ? C_LINE : h == OK ? C_LINE : hc);
        if (h == FAIL && !dim) ring(c, axp, ayp, 9 + (int)(tick % 15), 2, blink ? C_ALERT : 0x7A2020);
        disc(c, axp, ayp, sel ? 8 : 6, dim ? C_LINE : hc);
        ring(c, axp, ayp, sel ? 9 : 7, 1, sel ? C_FG : C_BG);

        char val[32];
        if (p->fmt) snprintf(val, sizeof val, p->fmt, part_value(p, t, ui.dev[idx].bypass));
        else snprintf(val, sizeof val, "%s", p->s[ph]);
        int hovered = ui.hover_at > 0 && now - ui.hover_at < 3 &&
                      ui.hover_x >= bx && ui.hover_x < bx + BOX_W && ui.hover_y >= by && ui.hover_y < by + BOX_H;
        fill(c, bx, by, BOX_W, BOX_H, h == FAIL && blink && !dim ? 0x3A1620 : sel || hovered ? C_CARD_HI : C_CARD);
        fill(c, bx, by, 4, BOX_H, dim ? C_LINE : hc);
        if (sel) frame(c, bx, by, BOX_W, BOX_H, 2, C_FG);
        else if (related) frame(c, bx, by, BOX_W, BOX_H, 1, C_ACCENT);
        else if (hovered) frame(c, bx, by, BOX_W, BOX_H, 1, C_DIM);
        text(c, bx + 10, by + 3, 1, dim ? C_LINE : C_DIM, p->name);
        text_bold(c, bx + 10, by + 21, dim ? C_DIM : hc, val);
    }

    int tx = 20, tw = c->w - 40, ty = c->h - 22;
    fill(c, tx, ty, tw, 4, C_LINE);
    fill(c, tx, ty, (int)(tw * clamp01(t / SCEN_LEN)), 4, C_ACCENT);
    fill(c, tx + (int)(tw * T_FAULT / SCEN_LEN) - 1, ty - 6, 3, 16, C_ALERT);
    for (int i = 0; i < 7; i++) fill(c, tx + (int)(tw * LAYER_T(i) / SCEN_LEN), ty - 3, 2, 10, C_DIM);
    fill(c, tx + (int)(tw * T_FIX_END / SCEN_LEN) - 1, ty - 6, 3, 16, C_OK);
    disc(c, tx + (int)(tw * clamp01(t / SCEN_LEN)), ty + 2, 6, C_FG);
    char clk[48];
    if (ui.dev[idx].started) snprintf(clk, sizeof clk, "T+%04.1f s", t);
    else snprintf(clk, sizeof clk, "idle - press RUN or: stabilizer start %s", DEV_KEY[idx]);
    text(c, tx, ty - 20, 1, C_DIM, clk);
    if (ui.dev[idx].started) {
        const char *note = "simulated re-enactment";
        text(c, tx + tw - text_width(note, 1), ty - 20, 1, C_DIM, note);
    }
}

static void section(canvas_t *c, int y, const char *label);

/* ---------- incidents view ---------- */

#define INC_TOP 76

static int inc_count(int domain)
{
    int n = 0;
    for (int i = 0; i < NINCIDENTS; i++) n += INCIDENTS[i].domain == domain;
    return n;
}

/* Row k of the current list: all-domains summary (one row per domain) or one domain's incidents. */
static int inc_row(const canvas_t *c, int k, int *x, int *y, int *w, int *h)
{
    *x = 8;
    *w = c->w - 16;
    if (ui.inc_domain < 0) {
        if (k >= NSCEN) return 0;
        *h = 50;
        *y = INC_TOP + 4 + k * (*h + 4);
    } else {
        *h = 62;
        *y = INC_TOP + 22 + k * (*h + 4);
        if (k >= inc_count(ui.inc_domain)) return 0;
    }
    return 1;
}

static int inc_index(int domain, int k)
{
    for (int i = 0; i < NINCIDENTS; i++)
        if (INCIDENTS[i].domain == domain && k-- == 0) return i;
    return -1;
}

static void chip(canvas_t *c, int right, int y, const char *label, uint32_t col)
{
    int w = text_width(label, 1) + 12;
    fill(c, right - w, y, w, 19, C_DARK);
    frame(c, right - w, y, w, 19, 1, col);
    text(c, right - w + 6, y + 2, 1, col, label);
}

static void draw_incident_list(canvas_t *c, double now)
{
    char buf[96];
    int x, y, w, h;
    if (ui.inc_domain < 0) {
        for (int d = 0; d < NSCEN && inc_row(c, d, &x, &y, &w, &h); d++) {
            int n = inc_count(d), first = 9999, last = 0, hovered = ui.hover_at > 0 && now - ui.hover_at < 3 &&
                ui.hover_x >= x && ui.hover_x < x + w && ui.hover_y >= y && ui.hover_y < y + h;
            char years[64] = "";
            for (int i = 0; i < NINCIDENTS; i++) {
                if (INCIDENTS[i].domain != d) continue;
                if (INCIDENTS[i].year < first) first = INCIDENTS[i].year;
                if (INCIDENTS[i].year > last) last = INCIDENTS[i].year;
                snprintf(years + strlen(years), sizeof years - strlen(years), "%s%d", years[0] ? "  " : "", INCIDENTS[i].year);
            }
            fill(c, x, y, w, h, hovered ? C_CARD_HI : C_CARD);
            fill(c, x, y, 4, h, C_GOLD);
            text_bold(c, x + 12, y + 7, C_FG, DEV_LABEL[d]);
            snprintf(buf, sizeof buf, "%d incidents analyzed", n);
            text(c, x + 12 + 10 * FONT_W, y + 7, 1, C_GOLD, buf);
            text(c, x + 12, y + 27, 1, C_DIM, years);
            if (n) {
                int cnt[FC_COUNT] = {0}, best = 0;
                for (int i = 0; i < NINCIDENTS; i++)
                    if (INCIDENTS[i].domain == d && ++cnt[INCIDENTS[i].cls] > cnt[best]) best = INCIDENTS[i].cls;
                chip(c, x + w - 8, y + 6, FAILURE_CLASS[best].label, C_ACCENT);
            }
        }
        return;
    }

    snprintf(buf, sizeof buf, "%s - %d public incidents analyzed (official reports)", DEV_LABEL[ui.inc_domain],
             inc_count(ui.inc_domain));
    text_bold(c, 12, INC_TOP + 2, C_GOLD, buf);
    for (int k = 0; inc_row(c, k, &x, &y, &w, &h); k++) {
        int i = inc_index(ui.inc_domain, k), sel = i == ui.inc_sel;
        const incident_t *in = &INCIDENTS[i];
        int hovered = ui.hover_at > 0 && now - ui.hover_at < 3 &&
                      ui.hover_x >= x && ui.hover_x < x + w && ui.hover_y >= y && ui.hover_y < y + h;
        fill(c, x, y, w, h, sel || hovered ? C_CARD_HI : C_CARD);
        fill(c, x, y, 4, h, sel ? C_FG : C_GOLD);
        if (sel) frame(c, x, y, w, h, 2, C_FG);
        snprintf(buf, sizeof buf, "%d", in->year);
        text_bold(c, x + 12, y + 5, C_GOLD, buf);
        text_bold(c, x + 12 + 5 * FONT_W, y + 5, C_FG, in->name);
        if (SCEN[in->domain].incident == i) text_bold(c, x + 12 + 37 * FONT_W, y + 5, C_OK, "SCENARIO");
        chip(c, x + w - 8, y + 4, FAILURE_CLASS[in->cls].label, sel ? C_FG : C_ACCENT);
        text(c, x + 12, y + 25, 1, 0xB0BCCD, in->what);
        text(c, x + 12, y + 43, 1, C_WARN, in->figure);
    }
}

static void draw_trade_secret(canvas_t *c, int y)
{
    int x = 8, w = c->w - 16, h = 92;
    fill(c, x, y, w, h, 0x221C08);
    frame(c, x, y, w, h, 2, C_GOLD);
    /* padlock */
    ring(c, x + 26, y + 26, 8, 2, C_GOLD);
    fill(c, x + 16, y + 26, 21, 16, C_GOLD);
    fill(c, x + 25, y + 31, 3, 6, 0x221C08);
    text_bold(c, x + 50, y + 8, C_GOLD, "TRADE SECRET - (c) Kourosh Maheri");
    text(c, x + 50, y + 27, 1, C_FG, "Not published: scheduling, IPC, latency budgets, drivers,");
    text(c, x + 50, y + 44, 1, C_FG, "partitions, more scenarios, training data and more.");
    text_bold(c, x + 50, y + 66, C_GOLD, "Available upon cooperation with QNX (agreement / NDA)");
}

static void draw_incident_explanation(canvas_t *c)
{
    char buf[96];
    if (ui.inc_sel >= 0) {
        const incident_t *in = &INCIDENTS[ui.inc_sel];
        snprintf(buf, sizeof buf, "%d  %s", in->year, in->name);
        text_bold(c, 12, 50, C_FG, buf);
        text(c, 12, 70, 1, C_DIM, DEV_LABEL[in->domain]);
        section(c, 92, "WHAT FAILED");
        text(c, 12, 111, 1, C_FG, in->what);
        text(c, 12, 130, 1, C_WARN, in->figure);
        section(c, 154, "FAILURE CLASS -> STABILIZER LAYERS");
        text_bold(c, 12, 173, C_ACCENT, FAILURE_CLASS[in->cls].label);
        int x = 12 + text_width(FAILURE_CLASS[in->cls].label, 1) + 14;
        for (int i = 0; i < 7; i++) {
            if (!((FAILURE_CLASS[in->cls].layers >> i) & 1)) continue;
            const char *n = LAYER_NAME[i] + 2;
            int w = text_width(n, 1) + 10;
            if (x + w > c->w - 12) break;
            frame(c, x, 170, w, 20, 1, C_ACCENT);
            text(c, x + 5, 173, 1, C_FG, n);
            x += w + 5;
        }
        draw_trade_secret(c, 206);
        return;
    }

    int total = NINCIDENTS;
    snprintf(buf, sizeof buf, "INCIDENT ANALYSIS - %d public incidents, %d domains", total, NSCEN);
    text_bold(c, 12, 50, C_FG, buf);
    text(c, 12, 70, 1, C_DIM, "Sources: official investigation reports (docs/INCIDENTS.md)");
    section(c, 92, "BALLPARK - DRONES");
    for (int i = 0; i < (int)(sizeof DRONE_BALLPARK / sizeof DRONE_BALLPARK[0]) && i < 4; i++)
        text(c, 12, 111 + i * 19, 1, C_WARN, DRONE_BALLPARK[i]);
    draw_trade_secret(c, 206);
}

/* ---------- CORE view: Stabilizer inside the QNX microkernel architecture (own drawing) ---------- */

#define CORE_SECTORS (NSERVICES + 1)   /* the 5 service groups + STABILIZER */

typedef struct { int cx, cy, rk_x, rk_y, rs_x, rs_y, ra_x, ra_y; } core_geo_t;

static core_geo_t core_geo(const canvas_t *c)
{
    int top = TABS_Y + TABS_H + 4, h = c->h - top - 4;
    core_geo_t g = { c->w / 2, top + h / 2, 0, 0, 0, 0, 0, 0 };
    g.ra_y = h / 2;              g.ra_x = c->w / 2 - 6;
    g.rs_y = g.ra_y * 72 / 100;  g.rs_x = g.ra_x * 76 / 100;
    g.rk_y = g.ra_y * 30 / 100;  g.rk_x = g.ra_x * 26 / 100;
    return g;
}

/* Sector of an angle (radians, screen coordinates, 0 = right, clockwise); STABILIZER is at the bottom. */
static int core_sector(double a)
{
    double start = M_PI / 2 - M_PI / CORE_SECTORS;   /* bottom sector centred on 90 deg */
    double r = fmod(a - start + 4 * M_PI, 2 * M_PI);
    return ((int)(r / (2 * M_PI / CORE_SECTORS)) + NSERVICES) % CORE_SECTORS;   /* 0..4 services, 5 = STABILIZER */
}

static void core_anchor(const core_geo_t *g, int sector, double radial, int *x, int *y)
{
    int k = (sector - NSERVICES + CORE_SECTORS) % CORE_SECTORS;
    double a = M_PI / 2 + k * 2 * M_PI / CORE_SECTORS;
    *x = g->cx + (int)(cos(a) * radial * g->rs_x);
    *y = g->cy + (int)(sin(a) * radial * g->rs_y);
}

/* The static rings are expensive (atan2 per pixel), so they are rendered once and copied. */
static void draw_core_rings(canvas_t *c, const core_geo_t *g)
{
    static uint32_t *cache;
    static int cw, ch;
    if (!cache || cw != c->w || ch != c->h) {
        free(cache);
        cw = c->w;
        ch = c->h;
        cache = malloc((size_t)cw * ch * 4);
        if (!cache) return;
        for (int y = 0; y < ch; y++)
            for (int x = 0; x < cw; x++) {
                double dx = x - g->cx, dy = y - g->cy;
                double ua = hypot(dx / g->ra_x, dy / g->ra_y), us = hypot(dx / g->rs_x, dy / g->rs_y);
                double uk = hypot(dx / g->rk_x, dy / g->rk_y);
                uint32_t col = C_BG;
                if (uk <= 1) col = 0x1B4F8C;
                else if (uk <= 1.06) col = C_FG;
                else if (us <= 1) {
                    int sec = core_sector(atan2(dy / g->rs_y, dx / g->rs_x));
                    double a = atan2(dy / g->rs_y, dx / g->rs_x), step = 2 * M_PI / CORE_SECTORS;
                    double off = fmod(a - (M_PI / 2 - step / 2) + 4 * M_PI, step);
                    int edge = off < 0.012 || step - off < 0.012;
                    col = edge ? C_BG : sec == NSERVICES ? 0x3A3008 : 0x1C2B45;
                } else if (ua <= 1) col = us <= 1.02 ? C_BG : 0x121A2A;
                cache[y * cw + x] = col;
            }
    }
    for (int y = TABS_Y + TABS_H + 2; y < ch; y++) memcpy(&c->px[y * c->stride], &cache[y * cw], (size_t)cw * 4);
}

static void center_text(canvas_t *c, int cx, int y, uint32_t col, const char *s, int bold)
{
    int x = cx - text_width(s, 1) / 2;
    if (bold) text_bold(c, x, y, col, s);
    else text(c, x, y, 1, col, s);
}

static void draw_core(canvas_t *c, unsigned tick)
{
    core_geo_t g = core_geo(c);
    draw_core_rings(c, &g);
    char buf[64];

    /* message passing: pulses from Stabilizer to the kernel, and from the kernel to graphics */
    int sx, sy, gx, gy;
    core_anchor(&g, NSERVICES, 0.62, &sx, &sy);
    core_anchor(&g, 3, 0.62, &gx, &gy);
    for (int p = 0; p < 3; p++) {
        /* stop at the kernel edge so the centre labels stay readable */
        double f = fmod(tick * 0.02 + p / 3.0, 1.0), a = f * 0.55, b = 0.5 + f * 0.5;
        disc(c, sx + (int)((g.cx - sx) * a), sy + (int)((g.cy - sy) * a), 4, C_YELLOW);
        disc(c, g.cx + (int)((gx - g.cx) * b), g.cy + (int)((gy - g.cy) * b), 3, C_ACCENT);
    }

    center_text(c, g.cx, g.cy - 22, C_FG, "MICROKERNEL", 1);
    snprintf(buf, sizeof buf, "%s", arch.kernel[0] ? arch.kernel : "procnto");
    buf[strcspn(buf, "-")] = '\0';   /* procnto-smp-instr -> procnto */
    center_text(c, g.cx, g.cy - 4, 0x9FD3FF, buf, 0);
    center_text(c, g.cx, g.cy + 13, C_DIM, "pid 1", 0);

    for (int s2 = 0; s2 < CORE_SECTORS; s2++) {
        int x, y;
        core_anchor(&g, s2, 0.66, &x, &y);
        if (s2 == NSERVICES) {
            center_text(c, x, y - 16, C_YELLOW, "STABILIZER", 1);
            snprintf(buf, sizeof buf, "%d/7 layers", layers_loaded());
            center_text(c, x, y + 1, layers_loaded() ? C_OK : C_DIM, buf, 0);
            continue;
        }
        center_text(c, x, y - 16, C_FG, SERVICES[s2].label, 1);
        int shown = 0, max = y < g.cy - g.rs_y / 2 ? 1 : 2;   /* top sector is shallow */
        for (int k = 0; SERVICES[s2].names[k] && shown < max; k++)
            if (arch.svc_pid[s2][k]) center_text(c, x, y + 1 + shown++ * 15, 0x9FB3CF, SERVICES[s2].names[k], 0);
        if (!shown) center_text(c, x, y + 1, C_DIM, "-", 0);
    }

    center_text(c, g.cx, g.cy - g.ra_y + 3, C_DIM, "APPLICATIONS", 1);
    center_text(c, g.cx, g.cy + g.ra_y - 17, 0x9FB3CF, "stabilizer-demo  stabilizer-term  sh", 0);
}

static void draw_boot(canvas_t *c, double now)
{
    char buf[96];
    text_bold(c, 12, 50, C_FG, "BOOT SEQUENCE - live from QNX");
    text(c, 12, 70, 1, C_DIM, "process start times relative to the kernel (procfs)");
    fill(c, 12, 90, c->w - 24, 1, C_LINE);
    if (!boot_n) { text(c, 12, 98, 1, C_DIM, "no data (QNX only, needs the demo to run as root)"); return; }
    /* replay: one process every 0.35 s, scrolling like a boot log */
    int shown = (int)((now - ui.boot_at) / 0.35) + 1, rows = 14;
    if (shown > boot_n) shown = boot_n;
    int first = shown > rows ? shown - rows : 0;
    for (int i = first; i < shown; i++) {
        int y = 98 + (i - first) * 17, stab = !strcmp(boot_ev[i].group, "STABILIZER");
        uint32_t col = boot_ev[i].pid == 1 ? 0x9FD3FF : stab ? C_YELLOW : C_FG;
        if (i == shown - 1 && shown < boot_n) fill(c, 8, y - 2, c->w - 16, 17, C_CARD_HI);
        snprintf(buf, sizeof buf, "T+%07.3f s", boot_ev[i].t);
        text(c, 12, y, 1, C_DIM, buf);
        text(c, 12 + 13 * FONT_W, y, 1, col, boot_ev[i].name);
        text_bold(c, 12 + 38 * FONT_W, y, stab ? C_YELLOW : C_DIM, boot_ev[i].group);
    }
}

static void draw_core_explanation(canvas_t *c)
{
    char buf[200];
    int maxc = (c->w - 24) / FONT_W;
    if (maxc < 0) maxc = 0;
    if (maxc > (int)sizeof buf - 1) maxc = (int)sizeof buf - 1;
    text_bold(c, 12, 50, C_FG, "WHERE STABILIZER RUNS IN QNX");
    snprintf(buf, sizeof buf, "live: %d processes, %d QNX services found", arch.total, arch.services_up);
    text(c, 12, 70, 1, C_DIM, buf);
    fill(c, 12, 90, c->w - 24, 1, C_LINE);
    text(c, 12, 96, 1, C_DIM, "LAYER          PID      WORKS WITH                    STATUS");
    for (int i = 0; i < 7; i++) {
        int y = 114 + i * 18;
        text(c, 12, y, 1, C_FG, LAYER_NAME[i]);
        if (layer_alive(i)) snprintf(buf, sizeof buf, "%d", (int)layer_pid[i]);
        else snprintf(buf, sizeof buf, "-");
        text(c, 12 + 15 * FONT_W, y, 1, 0x9FB3CF, buf);
        text(c, 12 + 24 * FONT_W, y, 1, C_FG, LAYER_WITH[i].with);
        text_bold(c, 12 + 54 * FONT_W, y, LAYER_WITH[i].now ? C_OK : C_WARN, LAYER_WITH[i].now ? "now" : "planned");
    }
    section(c, 246, "LIBRARIES LOADED (pidin -p PID mem)");
    snprintf(buf, sizeof buf, "layers: %s", arch.layer_libs[0] ? arch.layer_libs : "(stabilizer load)");
    buf[maxc] = '\0';
    text(c, 12, 265, 1, C_FG, buf);
    snprintf(buf, sizeof buf, "demo:   %s", arch.demo_libs[0] ? arch.demo_libs : "-");
    buf[maxc] = '\0';
    text(c, 12, 283, 1, C_FG, buf);
    text(c, 12, 303, 1, C_ACCENT, "centre = kernel space; every ring = user space, own address");
    text(c, 12, 320, 1, C_ACCENT, "space. Kernel calls now: TraceEvent, MsgSend, posix_spawn");
}

static void draw_machine(canvas_t *c, unsigned tick, double now)
{
    int blink = (tick / (FPS / 3)) % 2;
    fill(c, 0, 0, c->w, c->h, C_BG);
    fill(c, 0, 0, c->w, HDR_H, C_CARD);
    text(c, 12, 5, 2, C_FG, "MACHINE");

    if (ui.view == VIEW_CORE) {
        text_bold(c, 12 + text_width("MACHINE ", 2), 14, C_DIM, "QNX CORE");
        pill(c, c->w - 10, 9, "MICROKERNEL", C_GOLD);
        draw_buttons(c);
        draw_core(c, tick);
    } else if (ui.view == VIEW_INCIDENTS) {
        text_bold(c, 12 + text_width("MACHINE ", 2), 14, C_DIM, "INCIDENT ANALYSIS");
        pill(c, c->w - 10, 9, ui.inc_domain < 0 ? "ALL DOMAINS" : DEV_LABEL[ui.inc_domain], C_GOLD);
        draw_buttons(c);
        draw_incident_list(c, now);
    } else if (ui.view == VIEW_GLOBAL) {
        int active = 0, faults = 0;
        for (int i = 0; i < NSCEN; i++) {
            double t = dev_time(i, now);
            active += ui.dev[i].started && t < SCEN_LEN;
            faults += ui.dev[i].started && t >= T_FAULT && (ui.dev[i].bypass || t < T_FIX_END);
        }
        text_bold(c, 12 + text_width("MACHINE ", 2), 14, C_DIM, "GLOBAL CONNECTION");
        char buf[32];
        if (faults) snprintf(buf, sizeof buf, "%d IN FAULT", faults);
        else if (active) snprintf(buf, sizeof buf, "%d RUNNING", active);
        else snprintf(buf, sizeof buf, "ALL NORMAL");
        pill(c, c->w - 10, 9, buf, faults ? (blink ? C_ALERT : C_WARN) : C_OK);
        draw_buttons(c);
        draw_global(c, tick, now);
    } else {
        double t = dev_time(ui.sel, now);
        uint32_t scol;
        const char *status = machine_status(t, ui.dev[ui.sel].bypass, &scol, blink);
        text_bold(c, 12 + text_width("MACHINE ", 2), 14, C_DIM, SCEN[ui.sel].machine);
        pill(c, c->w - 10, 9, status, scol);
        draw_buttons(c);
        if (t >= T_FAULT && (ui.dev[ui.sel].bypass || t < T_FIX_END)) frame(c, 0, 0, c->w, c->h, 3, scol);
        draw_device(c, ui.sel, t, tick, now);
    }

    draw_zoom(c, now);
    if (ui.hover_at > 0 && now - ui.hover_at < 3) {
        ring(c, ui.hover_x, ui.hover_y, 6, 2, C_FG);
        fill(c, ui.hover_x, ui.hover_y, 1, 1, C_FG);
    }
}

static const char *operator_text(int dev, double t, uint32_t *bg, uint32_t *fg, int blink)
{
    double dec = LAYER_T(4), dec_end = dec + LAYER_DUR;
    int confirmed = dev >= 0 && ui.dev[dev].confirmed;
    *bg = C_CARD;
    *fg = C_ACCENT;
    if (dev >= 0 && ui.dev[dev].started && ui.dev[dev].bypass) {
        *fg = C_ALERT;
        return "STABILIZER BYPASSED - BASELINE RUN, NO PROTECTION";
    }
    if (dev < 0 || !ui.dev[dev].started || t < T_FAULT) return "OPERATOR OVERRIDE: LOCAL ONLY - PRESENCE GATED";
    if (SCEN[dev].autonomous && !confirmed) {   /* no operator link: the machine decides onboard */
        if (t < dec) return "AUTONOMOUS: NO LINK - DECIDES ONBOARD";
        if (t < dec_end) { *fg = C_FG; return "AUTONOMOUS DECISION - ONBOARD, LOGGED"; }
        *fg = C_OK;
        return "DECIDED ONBOARD - OPERATOR INFORMED LATER";
    }
    if (t < dec) {
        if (confirmed) { *fg = C_OK; return "OPERATOR PRESENT - VERIFIED AT LOCAL CONSOLE"; }
        return "OPERATOR: run  stabilizer confirm  at the console";
    }
    if (t < dec_end) {
        if (confirmed) { *fg = C_OK; return "OPERATOR CONFIRMED DECISION (LOCAL CONSOLE)"; }
        *bg = blink ? 0x1E3A5F : C_CARD;
        *fg = C_FG;
        return "AWAITING OPERATOR: stabilizer confirm";
    }
    if (confirmed) { *fg = C_OK; return "OPERATOR CONFIRMED - LOCAL, PRESENCE GATED"; }
    *fg = C_WARN;
    return "NO OPERATOR - SAFE DEFAULT APPLIED LOCALLY";
}

static void draw_stabilizer(canvas_t *c, int dev, double t, unsigned tick, int focus_mask, const char *focus_name)
{
    int blink = (tick / (FPS / 2)) % 2;
    char buf[96];
    fill(c, 0, 0, c->w, c->h, C_BG);
    fill(c, 0, 0, c->w, 40, C_CARD);
    text(c, 12, 5, 2, C_FG, "STABILIZER");
    int idle = dev < 0 || !ui.dev[dev].started;
    int bypass = !idle && ui.dev[dev].bypass;
    int phase = idle ? -1 : scen_phase(t);
    if (phase >= 0) {   /* BEFORE > DURING > AFTER, current phase filled */
        int x = c->w - 12;
        for (int k = 2; k >= 0; k--) {
            int w = text_width(PHASE_NAME[k], 1) + 14;
            x -= w;
            uint32_t pc = k == PH_DURING ? C_WARN : bypass && k == PH_AFTER ? C_ALERT : C_OK;
            if (k == phase) {
                fill(c, x, 10, w, 20, pc);
                text_bold(c, x + 7, 13, C_BG, PHASE_NAME[k]);
            } else {
                frame(c, x, 10, w, 20, 1, C_LINE);
                text(c, x + 7, 13, 1, C_DIM, PHASE_NAME[k]);
            }
            x -= 6;
        }
    } else {
        int loaded = layers_loaded();
        if (loaded) snprintf(buf, sizeof buf, "%d/7 layers loaded as QNX processes", loaded);
        else snprintf(buf, sizeof buf, "7 isolated QNX processes");
        text(c, c->w - 12 - text_width(buf, 1), 14, 1, C_DIM, buf);
    }

    for (int i = 0; i < 7; i++) {
        int y = 48 + i * 35, focused = (focus_mask >> i) & 1;
        double start = LAYER_T(i), prog = clamp01((t - start) / LAYER_DUR);
        const char *state;
        uint32_t col;
        if (bypass) { state = "OFF"; col = C_DIM; prog = 0; }
        else if (idle) { state = i == 0 ? "WATCH" : "IDLE"; col = i == 0 ? C_OK : C_DIM; prog = i == 0 ? 1 : 0; }
        else if (t < T_FAULT) { state = i == 0 ? "WATCH" : "READY"; col = C_OK; prog = 1; }
        else if (t < start) { state = "WAIT"; col = C_DIM; }
        else if (t < start + LAYER_DUR) { state = "ACTIVE"; col = C_WARN; }
        else { state = "DONE"; col = C_OK; }
        int active = col == C_WARN;

        fill(c, 8, y, c->w - 16, 31, active || focused ? C_CARD_HI : C_CARD);
        if (active) frame(c, 8, y, c->w - 16, 31, 2, C_WARN);
        else if (focused) frame(c, 8, y, c->w - 16, 31, 1, C_ACCENT);
        if (focused) fill(c, 8, y, 5, 31, C_ACCENT);
        uint32_t name_col = focused ? C_ACCENT : active ? C_FG : (col == C_DIM ? C_DIM : C_FG);
        text_bold(c, 18, y + 8, name_col, LAYER_NAME[i]);
        fill(c, 150, y + 5, 64, 20, col == C_DIM ? C_LINE : col);
        text_bold(c, 150 + (64 - text_width(state, 1)) / 2, y + 8, col == C_DIM ? C_DIM : C_BG, state);
        if (!idle) {   /* what this layer does before, during and after the fault */
            const scenario_t *sc = &SCEN[dev];
            const char *what;
            uint32_t wc;
            if (bypass) { what = "bypassed - no reaction"; wc = C_DIM; }
            else if (phase == PH_BEFORE) { what = sc->before[i]; wc = 0xB0BCCD; }
            else if (phase == PH_AFTER) { what = sc->after[i]; wc = 0x7FE0A8; }
            else if (t < start) { what = sc->before[i]; wc = C_DIM; }
            else { what = layer_tail(sc->layer[i]); wc = active ? C_FG : 0xB0BCCD; }
            char row[64];
            int m = (c->w - 224 - 24) / FONT_W;   /* clamp: the display size is probed at runtime */
            snprintf(row, sizeof row, "%s", what);
            row[m < 0 ? 0 : m > (int)sizeof row - 1 ? (int)sizeof row - 1 : m] = '\0';
            text(c, 224, y + 8, 1, focused ? C_ACCENT : wc, row);
            if (layer_alive(i)) fill(c, c->w - 14, y + 12, 6, 6, C_OK);
            continue;
        }
        fill(c, 224, y + 11, 110, 8, C_DARK);
        fill(c, 224, y + 11, (int)(110 * prog), 8, col == C_DIM ? C_LINE : col);
        if (layer_alive(i)) {
            char role[48];
            snprintf(role, sizeof role, "pid %d %s", (int)layer_pid[i], LAYER_ROLE[i]);
            int m = (c->w - 344 - 24) / FONT_W;   /* clamp: the display size is probed at runtime */
            role[m < 0 ? 0 : m > (int)sizeof role - 1 ? (int)sizeof role - 1 : m] = '\0';
            text(c, 344, y + 8, 1, active || focused ? C_FG : 0x9FB3CF, role);
            fill(c, c->w - 14, y + 12, 6, 6, C_OK);
        } else {
            text(c, 344, y + 8, 1, active || focused ? C_FG : C_DIM, LAYER_ROLE[i]);
        }
    }

    int oy = 48 + 7 * 35 + 2;
    uint32_t bg, fg;
    const char *msg = operator_text(dev, t, &bg, &fg, blink);
    fill(c, 8, oy, c->w - 16, 34, bg);
    frame(c, 8, oy, c->w - 16, 34, 2, fg);
    text_bold(c, 20, oy + 10, fg, msg);

    if (focus_name) snprintf(buf, sizeof buf, "Highlighted: layers acting on %s", focus_name);
    else snprintf(buf, sizeof buf, "Decision layer: the local operator always has the final say");
    text(c, 12, c->h - 20, 1, focus_name ? C_ACCENT : C_DIM, buf);
}

static void section(canvas_t *c, int y, const char *label)
{
    text_bold(c, 12, y, C_DIM, label);
    fill(c, 12 + text_width(label, 1) + 8, y + 8, c->w - 32 - text_width(label, 1), 1, C_LINE);
}

static void draw_part_detail(canvas_t *c, int idx, double t)
{
    const scenario_t *sc = &SCEN[idx];
    const part_t *p = &sc->parts[ui.part];
    const part_info_t *in = &INFO[idx][ui.part];
    int ph = part_phase(t, ui.dev[idx].bypass);
    uint32_t hc = health_color(p->h[ph]);
    char buf[96], val[32];

    if (p->fmt) snprintf(val, sizeof val, p->fmt, part_value(p, t, ui.dev[idx].bypass));
    else snprintf(val, sizeof val, "%s", p->s[ph]);
    snprintf(buf, sizeof buf, "PART: %s", p->name);
    text_bold(c, 12, 50, C_FG, buf);
    pill(c, c->w - 12, 46, val, hc);

    section(c, 76, "WHAT IT DOES");
    text(c, 12, 95, 1, C_FG, in->role);

    section(c, 119, "WORKS TOGETHER WITH");
    int y = 138, rows = 0;
    /* own links first, then parts that depend on this one (described from their side) */
    for (int pass = 0; pass < 2; pass++)
        for (int j = 0; j < (pass ? sc->nparts : 3) && rows < 4; j++) {
            int other;
            const char *rel;
            if (pass == 0) {
                if (!in->links[j].rel) break;
                other = in->links[j].to;
                rel = in->links[j].rel;
            } else {
                int found = -1, mine = 0;
                for (int k = 0; k < 3 && INFO[idx][j].links[k].rel; k++)
                    if (INFO[idx][j].links[k].to == ui.part) found = k;
                for (int k = 0; k < 3 && in->links[k].rel; k++)
                    if (in->links[k].to == j) mine = 1;
                if (found < 0 || mine || j == ui.part) continue;
                other = j;
                rel = INFO[idx][j].links[found].rel;
            }
            const part_t *o = &sc->parts[other];
            uint32_t oc = health_color(o->h[ph]);
            disc(c, 18, y + 7, 4, oc);
            text_bold(c, 28, y, oc, o->name);
            text(c, 28 + 16 * FONT_W, y, 1, C_FG, rel);
            y += 21;
            rows++;
        }

    y = y < 206 ? 206 : y + 4;
    section(c, y, "WHAT STABILIZER DOES");
    text_bold(c, 12, y + 19, C_ACCENT, in->stab);
    int x = 12;
    for (int i = 0; i < 7; i++) {
        if (!((in->layers >> i) & 1)) continue;
        const char *n = LAYER_NAME[i];
        int w = text_width(n, 1) + 12;
        if (x + w > c->w - 12) break;
        fill(c, x, y + 41, w, 20, C_CARD_HI);
        frame(c, x, y + 41, w, 20, 1, C_ACCENT);
        text(c, x + 6, y + 44, 1, C_FG, n);
        x += w + 6;
    }
}

static void draw_overview(canvas_t *c, int idx, double t)
{
    const scenario_t *sc = &SCEN[idx];
    int ph = part_phase(t, ui.dev[idx].bypass);
    text_bold(c, 12, 50, C_FG, "HOW THE PARTS WORK TOGETHER");
    text(c, 12, 70, 1, C_DIM, sc->machine);
    fill(c, 12, 90, c->w - 24, 1, C_LINE);
    for (int i = 0, y = 98; i < sc->nparts; i++, y += 39) {
        const part_t *p = &sc->parts[i];
        const part_info_t *in = &INFO[idx][i];
        uint32_t hc = health_color(p->h[ph]);
        disc(c, 18, y + 7, 4, hc);
        text_bold(c, 28, y, hc, p->name);
        text(c, 28 + 16 * FONT_W, y, 1, C_FG, in->role);
        char links[96] = "links: ";
        for (int k = 0; k < 3 && in->links[k].rel; k++) {
            if (k) strncat(links, ", ", sizeof links - strlen(links) - 1);
            strncat(links, sc->parts[in->links[k].to].name, sizeof links - strlen(links) - 1);
        }
        text(c, 28 + 16 * FONT_W, y + 16, 1, C_DIM, links);
    }
}

static void draw_global_explanation(canvas_t *c, double now)
{
    char buf[96];
    text_bold(c, 12, 50, C_FG, "GLOBAL CONNECTION - all devices on one Stabilizer hub");
    fill(c, 12, 70, c->w - 24, 1, C_LINE);
    text(c, 12, 78, 1, C_DIM, "DEVICE      STATE          TIME");
    for (int i = 0; i < NSCEN; i++) {
        int y = 98 + i * 19, blink = 0;
        double t = dev_time(i, now);
        uint32_t scol;
        const char *status = machine_status(t, ui.dev[i].bypass, &scol, blink);
        text_bold(c, 12, y, C_FG, DEV_LABEL[i]);
        text_bold(c, 12 + 12 * FONT_W, y, scol, status);
        if (ui.dev[i].started) { snprintf(buf, sizeof buf, "T+%04.1f", t); text(c, 12 + 27 * FONT_W, y, 1, C_DIM, buf); }
        else text(c, 12 + 27 * FONT_W, y, 1, C_DIM, "-");
    }
    section(c, 200, "COMMANDS (type in the QNX command line)");
    static const char *help[][2] = {
        { "stabilizer start train",   "start a scenario (or: all)" },
        { "stabilizer status train",  "layers + live part values" },
        { "stabilizer confirm train", "operator confirms, local only" },
        { "stabilizer filter car",    "show one device" },
        { "stabilizer global",        "back to this view" },
    };
    for (int i = 0; i < 5; i++) {
        text(c, 12, 220 + i * 19, 1, C_ACCENT, help[i][0]);
        text(c, 12 + 26 * FONT_W, 220 + i * 19, 1, C_DIM, help[i][1]);
    }
}

static void draw_system(canvas_t *c)
{
    char buf[96];
    text_bold(c, 12, 50, C_FG, "SYSTEM MONITOR - live from QNX");
    text(c, 12, 70, 1, C_DIM, sys.os);
    fill(c, 12, 90, c->w - 24, 1, C_LINE);
    long used = sys.mem_total_mb - sys.mem_free_mb;
    snprintf(buf, sizeof buf, "CPUs %d   processes %d   uptime %02ld:%02ld:%02ld", sys.cpus, sys.procs,
             sys.uptime_s / 3600, sys.uptime_s / 60 % 60, sys.uptime_s % 60);
    text(c, 12, 98, 1, C_FG, buf);
    snprintf(buf, sizeof buf, "memory %ld / %ld MB used", used, sys.mem_total_mb);
    text(c, 12, 118, 1, C_FG, buf);
    int bw = c->w - 24 - 26 * FONT_W;
    fill(c, 12 + 26 * FONT_W, 120, bw, 10, C_DARK);
    if (sys.mem_total_mb > 0) fill(c, 12 + 26 * FONT_W, 120, (int)(bw * used / sys.mem_total_mb), 10, C_ACCENT);

    section(c, 142, "STABILIZER MODULES (QNX processes)");
    struct { const char *name; int pid; int up; } m[9] = {
        { "stabilizer-demo", (int)getpid(), 1 }, { "stabilizer-term", (int)sys.term_pid, sys.term_pid > 0 },
    };
    for (int i = 0; i < 7; i++) { m[i + 2].name = LAYER_NAME[i]; m[i + 2].pid = (int)layer_pid[i]; m[i + 2].up = layer_alive(i); }
    for (int i = 0; i < 9; i++) {
        int y = 161 + i * 19;
        disc(c, 18, y + 7, 4, m[i].up ? C_OK : C_LINE);
        text(c, 28, y, 1, m[i].up ? C_FG : C_DIM, m[i].name);
        if (m[i].up) snprintf(buf, sizeof buf, "pid %d", m[i].pid);
        else snprintf(buf, sizeof buf, "not loaded");
        text(c, 28 + 24 * FONT_W, y, 1, m[i].up ? 0x9FB3CF : C_DIM, buf);
        const char *what = i == 0 ? "views + message passing" : i == 1 ? "command line (pty)"
                         : m[i].up ? "resident, no logic yet" : "";
        text(c, 28 + 37 * FONT_W, y, 1, C_DIM, what);
    }
}

/* Robot arm icon (own drawing), 32x20 grid scaled by k; the forearm swings with tick. */
static void icon_robot(canvas_t *c, int ox, int oy, int k, unsigned tick, double motion)
{
    (void)motion;
    double sw = sin(tick * 0.08) * 0.35;
    int bx = ox + U(8), by = oy + U(17), ex = ox + U(14), ey = oy + U(6);
    int wx = ex + (int)(cos(-0.25 + sw) * U(12)), wy = ey + (int)(sin(-0.25 + sw) * U(12));
    fill(c, ox + U(3), oy + U(18), U(11), U(2), C_METAL);
    line(c, bx, by, ex, ey, k * 2, C_ACCENT);
    line(c, ex, ey, wx, wy, k * 2 - 1, C_ACCENT);
    disc(c, bx, by, k * 2, C_FG);
    disc(c, ex, ey, k * 3 / 2 + 1, C_FG);
    disc(c, wx, wy, k, C_FG);
    line(c, wx, wy, wx + U(3), wy - U(2), k, C_METAL);
    line(c, wx, wy, wx + U(3), wy + U(2), k, C_METAL);
}

/* Zooming gold frame shared by both notice pages; returns 0 while still growing. */
static int notice_frame(canvas_t *c, double a, int *x, int *y, int *w, int *h)
{
    double grow = clamp01(a / 0.6);
    grow = 1 - (1 - grow) * (1 - grow);
    fill(c, 0, 0, c->w, c->h, 0x05070C);
    int fw = 1200, fh = 660;
    *w = (int)(fw * (0.25 + 0.75 * grow));
    *h = (int)(fh * (0.25 + 0.75 * grow));
    *x = (c->w - *w) / 2;
    *y = (c->h - *h) / 2;
    fill(c, *x, *y, *w, *h, 0x15110A);
    frame(c, *x, *y, *w, *h, 4, C_GOLD);
    return grow >= 1;
}

/* ---------- loadable content: title bar and notice pages (files under content_dir) ---------- */

static char content_dir[PATH_MAX] = "/data/stabilizer";

static const char *BUILTIN_TITLE =
    "KOUROSH MAHERI  |  Foresight Researcher  |  Senior System Architect  -  "
    "Built on QNX OS 8.0 (QNX, a division of BlackBerry Limited)";

/* Same text and format as content/tradesecret.txt and content/disclaimer.txt (fallback). */
static const char *BUILTIN_PAGE[2] = {
    "# TRADE SECRET\n## Open code - protected depth\n"
    "The code in this repository is open source (MIT).\n"
    "Deeper levels are proprietary, (c) Kourosh Maheri,\n"
    "and are not published:\n"
    "!  scheduling, IPC, latency budgets, drivers,\n"
    "!  partitions, additional scenarios, training data\n"
    "!  and more.\n\n"
    "+20 major incidents analysed in detail, informed by\n"
    "+public reports covering thousands of events.\n\n"
    "*Available upon cooperation with QNX: deeper levels\n"
    "*can be provided under agreement / NDA.\n",
    "# DISCLAIMER\n## and copyright\n"
    "QNX OS 8.0 and QNX SDP 8.0 are (c) BlackBerry Limited.\n"
    "QNX is a division of BlackBerry Limited. QNX, BlackBerry\n"
    "and related marks are trademarks of BlackBerry Limited,\n"
    "used here only to identify the platform.\n\n"
    "+Stabilizer is an independent project by Kourosh Maheri,\n"
    "+not affiliated with, sponsored or endorsed by BlackBerry.\n"
    "+Built with QNX SDP 8.0 under licence from BlackBerry.\n\n"
    "!Stabilizer design and code (c) 2026 Kourosh Maheri.\n"
    "~Incident facts: public reports, (c) their owners.\n"
    "~Demo data is simulated - not a certified safety product.\n",
};
static const char *PAGE_FILE[2] = { "tradesecret.txt", "disclaimer.txt" };

#define PAGE_LINES 12
#define PAGE_COLS  60
typedef struct {
    char title[24], sub[48], line[PAGE_LINES][PAGE_COLS + 1];
    uint32_t col[PAGE_LINES];
    int n, dropped, from_file;   /* dropped: lines past PAGE_LINES (not shown) */
} page_t;
static page_t pages[2];
static char title_text[256];
static double title_at = -1;   /* < 0: title bar not loaded yet */

static void parse_page(page_t *pg, const char *src)
{
    memset(pg, 0, sizeof *pg);
    while (*src) {
        size_t len = strcspn(src, "\n");
        char ln[128];
        snprintf(ln, sizeof ln, "%.*s", (int)(len < sizeof ln - 1 ? len : sizeof ln - 1), src);
        src += len + (src[len] == '\n');
        if (!strncmp(ln, "## ", 3)) { snprintf(pg->sub, sizeof pg->sub, "%.47s", ln + 3); continue; }
        if (!strncmp(ln, "# ", 2)) { snprintf(pg->title, sizeof pg->title, "%.23s", ln + 2); continue; }
        if (pg->n >= PAGE_LINES) { pg->dropped++; continue; }
        const char *t = ln;
        uint32_t col = C_FG;
        switch (ln[0]) {
        case '!': col = C_YELLOW; t++; break;
        case '+': col = 0xF1D27A; t++; break;
        case '*': col = C_GOLD; t++; break;
        case '~': col = C_DIM; t++; break;
        default: break;
        }
        snprintf(pg->line[pg->n], PAGE_COLS + 1, "%.60s", t);
        pg->col[pg->n++] = col;
    }
}

/* Read a whole small text file into buf; returns bytes read or -1. */
static long read_text(const char *path, char *buf, size_t cap)
{
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    size_t n = fread(buf, 1, cap - 1, f);
    buf[n] = '\0';
    fclose(f);
    return (long)n;
}

/* Load both notice pages from content_dir (built-in text if a file is missing). */
static void load_pages(void)
{
    for (int i = 0; i < 2; i++) {
        char path[PATH_MAX + 32], buf[2048];
        snprintf(path, sizeof path, "%s/%s", content_dir, PAGE_FILE[i]);
        int ok = read_text(path, buf, sizeof buf) > 0;
        parse_page(&pages[i], ok ? buf : BUILTIN_PAGE[i]);
        pages[i].from_file = ok;
    }
}

/* Name/role part of the title (before "  -  "), used as the notice footer. */
static void title_footer(char *out, size_t cap)
{
    snprintf(out, cap, "%s", title_text[0] ? title_text : BUILTIN_TITLE);
    char *dash = strstr(out, "  -  ");
    if (dash) *dash = '\0';
}

static void draw_page(canvas_t *c, int idx, double a, unsigned tick)
{
    const page_t *pg = &pages[idx];
    int x, y, w, h;
    if (!notice_frame(c, a, &x, &y, &w, &h)) return;
    int lx = x + 60, ly = y + 40, tx = lx;
    if (idx == 0) {   /* padlock */
        ring(c, lx + 30, ly + 30, 20, 5, C_GOLD);
        fill(c, lx + 4, ly + 30, 53, 40, C_GOLD);
        fill(c, lx + 27, ly + 42, 7, 16, 0x15110A);
        tx = lx + 90;
    } else {          /* own icons: robotics + the five machines (no third-party logos) */
        void (*icons[6])(canvas_t *, int, int, int, unsigned, double) = {
            icon_robot, icon_aircraft, icon_train, icon_car, icon_drone, icon_space,
        };
        for (int i = 0; i < 6; i++) {
            int ix = x + w - 60 - (6 - i) * 92 + 8, iy = ly + 10;
            fill(c, ix - 6, iy - 6, 76, 52, 0x1C2B45);
            icons[i](c, ix, iy, 2, tick, 1.0);
        }
    }
    text(c, tx, ly + 8, 4, C_YELLOW, pg->title);
    text(c, tx + 2, ly + 8, 4, C_YELLOW, pg->title);
    text(c, tx + 2, ly + 76, 2, C_DIM, pg->sub);
    for (int i = 0; i < pg->n; i++)
        text(c, lx, ly + 124 + i * 31, 2, pg->col[i], pg->line[i]);
    char foot[256], num[8];
    title_footer(foot, sizeof foot);
    text_bold(c, lx, y + h - 40, C_YELLOW, foot);
    snprintf(num, sizeof num, "%d/2", idx + 1);
    text(c, x + w - 60 - text_width(num, 1), y + h - 40, 1, C_DIM, num);
}

#define NOTICE_FADE 1.2

static void fade(canvas_t *c, double f)
{
    unsigned m = (unsigned)(clamp01(f) * 256);
    for (int j = 0; j < c->h; j++)
        for (int i = 0; i < c->w; i++) {
            uint32_t *p = &c->px[j * c->stride + i], v = *p;
            *p = ((((v >> 16) & 0xFF) * m >> 8) << 16) | ((((v >> 8) & 0xFF) * m >> 8) << 8) | ((v & 0xFF) * m >> 8);
        }
}

/* Fullscreen notice at the start of the video: trade secret, then disclaimer and copyright. */
static void draw_notice(canvas_t *c, double now, unsigned tick)
{
    double a = now - ui.notice_at, split = (ui.notice_until - ui.notice_at) * 0.45;
    if (a < split) draw_page(c, 0, a, tick);
    else draw_page(c, 1, a - split, tick);
    double left = ui.notice_until - now;
    if (left < NOTICE_FADE) fade(c, left / NOTICE_FADE);   /* fade away, then the command line is back */
}

static void draw_compare(canvas_t *c)
{
    char buf[96];
    int cx[3] = { 12, 12 + 16 * FONT_W, 12 + 41 * FONT_W };
    if (ui.compare >= 0) {
        const scenario_t *sc = &SCEN[ui.compare];
        snprintf(buf, sizeof buf, "WITHOUT vs WITH STABILIZER - %s", DEV_LABEL[ui.compare]);
        text_bold(c, 12, 50, C_FG, buf);
        text(c, 12, 70, 1, C_DIM, sc->title);
        fill(c, 12, 90, c->w - 24, 1, C_LINE);
        text_bold(c, cx[1], 98, C_ALERT, "WITHOUT");
        text_bold(c, cx[2], 98, C_OK, "WITH STABILIZER");
        for (int r = 0; r < 3; r++) {
            int y = 122 + r * 26;
            fill(c, 8, y - 4, c->w - 16, 23, r == 2 ? C_CARD_HI : C_CARD);
            text_bold(c, cx[0], y, C_FG, sc->cmp[r][0]);
            text(c, cx[1], y, 1, 0xF08A80, sc->cmp[r][1]);
            text(c, cx[2], y, 1, 0x7FE0A8, sc->cmp[r][2]);
        }
        section(c, 208, "OUTCOME");
        text(c, 12, 228, 1, C_ALERT, sc->without);
        text(c, 12, 248, 1, C_OK, sc->result);
        snprintf(buf, sizeof buf, "run either:  stabilizer start %s [without]", DEV_KEY[ui.compare]);
        text(c, 12, 278, 1, C_ACCENT, buf);
        return;
    }
    text_bold(c, 12, 50, C_FG, "WITHOUT vs WITH STABILIZER - all scenarios");
    fill(c, 12, 70, c->w - 24, 1, C_LINE);
    text_bold(c, cx[1], 78, C_ALERT, "WITHOUT");
    text_bold(c, cx[2], 78, C_OK, "WITH STABILIZER");
    for (int d = 0; d < NSCEN; d++) {
        int y = 102 + d * 26;
        fill(c, 8, y - 4, c->w - 16, 23, C_CARD);
        text_bold(c, cx[0], y, C_FG, DEV_LABEL[d]);
        text(c, cx[1], y, 1, 0xF08A80, SCEN[d].cmp[2][1]);
        text(c, cx[2], y, 1, 0x7FE0A8, SCEN[d].cmp[2][2]);
    }
    text(c, 12, 248, 1, C_DIM, "Same fault, same machine: only Stabilizer is switched on or off.");
    text(c, 12, 268, 1, C_ACCENT, "stabilizer start all without   |   stabilizer start all");
}

/* How the fault travels through the QNX system: source -> driver -> IPC -> process -> actuator.
   Red: carries the fault. Gold: where Stabilizer stops it (from the Prevention layer on). */
static void draw_chain(canvas_t *c, int idx, double t, unsigned tick, int y)
{
    const scenario_t *sc = &SCEN[idx];
    int started = ui.dev[idx].started, bypass = started && ui.dev[idx].bypass;
    int fault = started && t >= T_FAULT;
    int guarded = fault && !bypass && t >= LAYER_T(3), fixed = fault && !bypass && t >= T_FIX_END;
    int blink = (tick / (FPS / 3)) % 2, gap = 10, bh = 40, bw = (c->w - 24 - gap * (CHAIN_N - 1)) / CHAIN_N;
    uint32_t col[CHAIN_N];
    for (int i = 0; i < CHAIN_N; i++) {
        int reached = fault && i >= sc->fault_node && t >= T_FAULT + 0.4 * (i - sc->fault_node);
        if (!reached) col[i] = C_OK;
        else if (!guarded) col[i] = C_ALERT;
        else if (i == sc->guard_node) col[i] = C_GOLD;
        else col[i] = i < sc->guard_node || (i == sc->fault_node && !fixed) ? C_WARN : C_OK;
    }
    for (int i = 0; i < CHAIN_N; i++) {
        int x = 12 + i * (bw + gap);
        if (i + 1 < CHAIN_N) {
            uint32_t ec = col[i] == C_ALERT && col[i + 1] == C_ALERT ? C_ALERT : col[i + 1] == C_OK ? C_OK : C_WARN;
            flow(c, x + bw, y + bh / 2, x + bw + gap, y + bh / 2, tick + (unsigned)i * 5,
                 ec == C_ALERT ? 0.08 : 0.03, ec == C_OK ? C_LINE : ec, ec);
        }
        int hot = col[i] == C_ALERT && i == sc->fault_node;
        fill(c, x, y, bw, bh, hot && blink ? 0x3A1620 : C_CARD);
        frame(c, x, y, bw, bh, col[i] == C_OK ? 1 : 2, col[i] == C_OK ? C_LINE : col[i]);
        fill(c, x, y, 4, bh, col[i]);
        text_bold(c, x + 9, y + 4, col[i] == C_OK ? C_FG : col[i], sc->chain[i].name);
        int shield = guarded && i == sc->guard_node;
        text(c, x + 9, y + 21, 1, shield ? C_GOLD : C_DIM, shield ? "STABILIZER" : sc->chain[i].sub);
    }
    char buf[96];
    uint32_t cc;
    if (!fault) {
        snprintf(buf, sizeof buf, "normal path: %s -> ... -> %s, all checked", sc->chain[0].name, sc->chain[CHAIN_N - 1].name);
        cc = C_DIM;
    } else if (bypass) {
        snprintf(buf, sizeof buf, "fault reaches the %s - nothing stops it", sc->chain[CHAIN_N - 1].name);
        cc = C_ALERT;
    } else if (!guarded) {
        snprintf(buf, sizeof buf, "fault travels from the %s toward the %s", sc->chain[sc->fault_node].name,
                 sc->chain[CHAIN_N - 1].name);
        cc = C_ALERT;
    } else if (!fixed) {
        snprintf(buf, sizeof buf, "%s", sc->guard);
        cc = C_GOLD;
    } else {
        snprintf(buf, sizeof buf, "contained at the %s; path verified, logged", sc->chain[sc->guard_node].name);
        cc = C_OK;
    }
    text(c, 12, y + bh + 8, 1, cc, buf);
}

static void draw_explanation(canvas_t *c, double now, unsigned tick)
{
    int blink = (tick / (FPS / 2)) % 2;
    char buf[96];
    fill(c, 0, 0, c->w, c->h, C_BG);
    fill(c, 0, 0, c->w, 40, C_CARD);
    text(c, 12, 5, 2, C_FG, "EXPLANATION");

    if (ui.view == VIEW_CORE) {
        text(c, c->w - 12 - text_width("core", 1), 14, 1, C_DIM, "core");
        draw_core_explanation(c);
        text(c, 12, c->h - 20, 1, C_DIM, "own diagram of the QNX microkernel architecture, live data");
        return;
    }
    if (ui.boot) {
        text(c, c->w - 12 - text_width("boot", 1), 14, 1, C_DIM, "boot");
        draw_boot(c, now);
        text(c, 12, c->h - 20, 1, C_DIM, "real QNX data: kernel, services, then Stabilizer");
        return;
    }
    if (ui.system) {
        text(c, c->w - 12 - text_width("system", 1), 14, 1, C_DIM, "system");
        draw_system(c);
        text(c, 12, c->h - 20, 1, C_DIM, "real QNX data, refreshed every second");
        return;
    }
    if (ui.compare != -2) {
        text(c, c->w - 12 - text_width("compare", 1), 14, 1, C_DIM, "compare");
        draw_compare(c);
        text(c, 12, c->h - 20, 1, C_DIM, "simulated scenario data, same timeline for both runs");
        return;
    }
    if (ui.view == VIEW_INCIDENTS) {
        text(c, c->w - 12 - text_width("incidents", 1), 14, 1, C_DIM, "incidents");
        draw_incident_explanation(c);
        text(c, 12, c->h - 20, 1, C_DIM, ui.inc_domain < 0 ? "click a domain, or: stabilizer incidents drone"
                                                          : "click an incident for its failure class");
        return;
    }
    if (ui.view == VIEW_GLOBAL) {
        text(c, c->w - 12 - text_width("global", 1), 14, 1, C_DIM, "global");
        draw_global_explanation(c, now);
        text(c, 12, c->h - 20, 1, C_DIM, "click a device, or a button above the machine view");
        return;
    }

    int idx = ui.sel;
    const scenario_t *sc = &SCEN[idx];
    double t = dev_time(idx, now);
    snprintf(buf, sizeof buf, "device %d/%d", idx + 1, NSCEN);
    text(c, c->w - 12 - text_width(buf, 1), 14, 1, C_DIM, buf);

    if (ui.mode == SEL_PART) {
        draw_part_detail(c, idx, t);
        text(c, 12, c->h - 20, 1, C_DIM, "click another part, or empty space for the timeline");
        return;
    }
    if (ui.mode == SEL_OVERVIEW) {
        draw_overview(c, idx, t);
        text(c, 12, c->h - 20, 1, C_DIM, "click a part for details, or empty space for the timeline");
        return;
    }

    const incident_t *inc = &INCIDENTS[sc->incident];
    text_bold(c, 12, 46, C_FG, sc->title);
    snprintf(buf, sizeof buf, "Based on: %d %s - public report", inc->year, inc->name);
    text(c, 12, 64, 1, C_GOLD, buf);
    text(c, 12, 82, 1, C_DIM, inc->what);
    section(c, 102, "HOW THE FAULT TRAVELS THROUGH QNX");
    draw_chain(c, idx, t, tick, 120);

    struct { double at; const char *msg; uint32_t col; } ev[10];
    int nev = 0, phase = scen_phase(t);
    ev[nev].at = 0; ev[nev].msg = "normal operation: all 7 layers watching"; ev[nev++].col = C_OK;
    ev[nev].at = T_FAULT; ev[nev].msg = sc->fault; ev[nev++].col = C_ALERT;
    if (ui.dev[idx].bypass) {
        ev[nev].at = LAYER_T(0); ev[nev].msg = "WITHOUT STABILIZER: nothing detects or contains it"; ev[nev++].col = C_WARN;
        ev[nev].at = LAYER_T(3); ev[nev].msg = "fault spreads: values keep degrading, no fallback"; ev[nev++].col = C_WARN;
        ev[nev].at = T_FIX_END; ev[nev].msg = sc->without; ev[nev++].col = C_ALERT;
    } else {
        for (int i = 0; i < 7; i++) { ev[nev].at = LAYER_T(i); ev[nev].msg = sc->layer[i]; ev[nev++].col = C_FG; }
        ev[nev].at = T_FIX_END; ev[nev].msg = sc->result; ev[nev++].col = C_OK;
    }

    static const char *PHASE_LONG[3] = { "BEFORE THE INCIDENT", "DURING THE INCIDENT", "AFTER THE INCIDENT" };
    snprintf(buf, sizeof buf, "TIMELINE - %s", ui.dev[idx].started ? PHASE_LONG[phase] : "IDLE");
    section(c, 186, buf);
    int y = 205, latest = -1, rows = (c->h - 26 - y) / 19;
    if (ui.dev[idx].started)
        for (int i = 0; i < nev; i++) if (t >= ev[i].at) latest = i;
    if (!ui.dev[idx].started) {
        text(c, 12, y, 1, C_OK, "NORMAL - all parts nominal, Stabilizer is watching");
        snprintf(buf, sizeof buf, "start:  stabilizer start %s   (or press RUN)", DEV_KEY[idx]);
        text(c, 12, y + 21, 1, C_ACCENT, buf);
    }
    for (int i = latest - rows + 1 < 0 ? 0 : latest - rows + 1; i <= latest; i++, y += 19) {
        if (i == latest) fill(c, 8, y - 2, c->w - 16, 19, C_CARD_HI);
        snprintf(buf, sizeof buf, "T+%04.1f", ev[i].at);
        text(c, 12, y, 1, C_DIM, buf);
        uint32_t col = ev[i].col == C_FG && i != latest ? 0xB0BCCD : ev[i].col;
        text(c, 75, y, 1, col, ev[i].msg);
        if (i == latest && blink) fill(c, c->w - 18, y + 3, 6, 9, col);
    }

    if (ui.dev[idx].started && t >= T_FIX_END) snprintf(buf, sizeof buf, "compare both runs:  stabilizer compare %s", DEV_KEY[idx]);
    else snprintf(buf, sizeof buf, "simulated re-enactment - click the machine or a part");
    text(c, 12, c->h - 20, 1, C_DIM, buf);
}

/* Title bar: black, one size, yellow text, white separators; typed in when loaded. */
static void draw_title(canvas_t *c, const char *line, int visible)
{
    fill(c, 0, 0, c->w, c->h, 0x000000);
    if (!line[0]) return;
    fill(c, 0, c->h - 3, c->w, 3, C_YELLOW);
    int n = (int)strlen(line), x = (c->w - text_width(line, 1)) / 2, y = (c->h - 3 - FONT_H) / 2;
    for (int i = 0; i < n && i < visible; i++, x += FONT_W) {
        char ch[2] = { line[i], 0 };
        int sep = line[i] == '|' ||
                  (line[i] == '-' && i > 0 && i + 1 < n && line[i - 1] == ' ' && line[i + 1] == ' ');
        text_bold(c, x, y, sep ? 0xFFFFFF : C_YELLOW, ch);
    }
}

static void queue_run(int d);

/* ---------- input: mouse ---------- */

static void handle_click(const canvas_t *c, int x, int y, double now)
{
    for (int i = 0; i < NTABS; i++) {
        int tx, tw;
        tab_rect(c, i, &tx, &tw);
        if (x < tx || x >= tx + tw || y < TABS_Y || y >= TABS_Y + TABS_H) continue;
        if (i == 0) show_global();
        else if (i == TAB_INCIDENTS) show_incidents(-1);
        else if (i == TAB_CORE) show_core();
        else if (i == TAB_START) {
            if (ui.view == VIEW_INCIDENTS && ui.inc_domain >= 0) show_device(ui.inc_domain);
            if (ui.view == VIEW_CORE) show_global();
            queue_run(ui.view == VIEW_DEVICE ? ui.sel : -1);
            snprintf(ui.zoom, sizeof ui.zoom, "RUN %s", ui.view == VIEW_DEVICE ? DEV_LABEL[ui.sel] : "ALL");
            ui.zoom_at = now;
        } else if (ui.view == VIEW_INCIDENTS) show_incidents(i - 1);
        else show_device(i - 1);
        return;
    }

    if (ui.view == VIEW_CORE) return;
    if (ui.view == VIEW_INCIDENTS) {
        int rx, ry, rw, rh;
        for (int k = 0; inc_row(c, k, &rx, &ry, &rw, &rh); k++) {
            if (x < rx || x >= rx + rw || y < ry || y >= ry + rh) continue;
            if (ui.inc_domain < 0) show_incidents(k);
            else {
                int i = inc_index(ui.inc_domain, k);
                ui.inc_sel = ui.inc_sel == i ? -1 : i;
            }
            return;
        }
        ui.inc_sel = -1;
        return;
    }

    if (ui.view == VIEW_GLOBAL) {
        for (int i = 0; i < NSCEN; i++) {
            int cx, cy;
            card_rect(c, i, &cx, &cy);
            if (x >= cx && x < cx + CARD_W && y >= cy && y < cy + CARD_H) { show_device(i); return; }
        }
        return;
    }

    const scenario_t *sc = &SCEN[ui.sel];
    int hit = -1;
    for (int i = 0; i < sc->nparts && hit < 0; i++) {
        int bx, by, ax, ay;
        part_box(c, &sc->parts[i], &bx, &by);
        part_anchor(c, &sc->parts[i], &ax, &ay);
        if ((x >= bx && x < bx + BOX_W && y >= by && y < by + BOX_H) ||
            (x - ax) * (x - ax) + (y - ay) * (y - ay) <= 14 * 14)
            hit = i;
    }
    int ox, oy;
    icon_origin(c, &ox, &oy);
    int on_icon = x >= ox - 8 && x < ox + 32 * ICON_K + 8 && y >= oy - 8 && y < oy + 20 * ICON_K + 8;

    if (hit >= 0) {
        if (ui.mode == SEL_PART && ui.part == hit) { ui.mode = SEL_NONE; ui.part = -1; }
        else { ui.mode = SEL_PART; ui.part = hit; }
    } else if (on_icon) {
        ui.mode = ui.mode == SEL_OVERVIEW ? SEL_NONE : SEL_OVERVIEW;
        ui.part = -1;
    } else {
        ui.mode = SEL_NONE;
        ui.part = -1;
    }
}

/* ---------- input: commands over QNX message passing ---------- */

static int find_device(const char *s)
{
    if (!s) return -1;
    static const struct { const char *alias; int dev; } A[] = {
        {"aircraft", 0}, {"airplane", 0}, {"plane", 0}, {"train", 1}, {"car", 2},
        {"drone", 3}, {"uav", 3}, {"space", 4}, {"satellite", 4}, {"lander", 4},
    };
    for (size_t i = 0; i < sizeof A / sizeof A[0]; i++)
        if (strcasecmp(s, A[i].alias) == 0) return A[i].dev;
    return -1;
}

#define OUT(...) (len += snprintf(out + len, len < cap ? cap - len : 0, __VA_ARGS__))

static int cmd_status(int d, double now, char *out, size_t cap)
{
    size_t len = 0;
    double t = dev_time(d, now);
    uint32_t col;
    const scenario_t *sc = &SCEN[d];
    const char *st = machine_status(t, ui.dev[d].bypass, &col, 1);
    int phase = scen_phase(t), started = ui.dev[d].started, bypass = started && ui.dev[d].bypass;
    OUT("%s   %s   %s\n", sc->machine, st, started ? "" : "(idle)");
    OUT("based on %d %s (public report)\n", INCIDENTS[sc->incident].year, INCIDENTS[sc->incident].name);
    if (started) OUT("time     T+%04.1f s   phase %s the incident\n", t, PHASE_NAME[phase]);
    OUT("layers:\n");
    for (int i = 0; i < 7; i++) {
        const char *s = bypass ? "OFF" : !started ? (i == 0 ? "WATCH" : "IDLE")
                      : t < T_FAULT ? (i == 0 ? "WATCH" : "READY")
                      : t < LAYER_T(i) ? "WAIT" : t < LAYER_T(i) + LAYER_DUR ? "ACTIVE" : "DONE";
        const char *what = !started ? LAYER_ROLE[i] : bypass ? "bypassed - no reaction"
                         : phase == PH_BEFORE || t < LAYER_T(i) ? sc->before[i]
                         : phase == PH_AFTER ? sc->after[i] : layer_tail(sc->layer[i]);
        OUT("  %-16s %-7s %s\n", LAYER_NAME[i], s, what);
    }
    OUT("parts:\n");
    int ph = part_phase(t, ui.dev[d].bypass);
    for (int i = 0; i < sc->nparts; i++) {
        const part_t *p = &sc->parts[i];
        char val[32];
        if (p->fmt) snprintf(val, sizeof val, p->fmt, part_value(p, t, ui.dev[d].bypass));
        else snprintf(val, sizeof val, "%s", p->s[ph]);
        OUT("  %-16s %-18s %s\n", p->name, val, p->h[ph] == OK ? "OK" : p->h[ph] == WARN ? "WARN" : "FAIL");
    }
    uint32_t bg, fg;
    OUT("operator: %s\n", operator_text(d, t, &bg, &fg, 0));
    return 0;
}

/* ---------- RUN player: the command line types the sequence by itself ---------- */

static void queue_run(int d)
{
    const char *k = d >= 0 ? DEV_KEY[d] : "all";
    size_t len = 0, cap = sizeof ui.player;
    char *out = ui.player;
    OUT("stabilizer monitor\n#pause 3\nstabilizer load\n#pause 2\nstabilizer arch\n#pause 4\n"
        "stabilizer start %s\n#pause 0.5\n"
        "stabilizer zoom machine\n#pause 3\n", k);
    if (d >= 0) OUT("stabilizer confirm %s\n#pause 5\n", k);   /* during the fault, before the decision */
    else OUT("#pause 6\n");
    OUT("stabilizer zoom off\n#pause 15\nstabilizer compare%s%s\n", d >= 0 ? " " : "", d >= 0 ? k : "");
}

/* Runs a text command; writes the reply into out. Returns 0 on success, 1 on error. Caller holds lock. */
static int run_command(const char *line_in, double now, char *out, size_t cap)
{
    char buf[STABILIZER_CMD_MAX], *save = NULL;
    size_t len = 0;
    snprintf(buf, sizeof buf, "%s", line_in);
    char *cmd = strtok_r(buf, " \t\r\n", &save), *arg = strtok_r(NULL, " \t\r\n", &save);
    char *opt = strtok_r(NULL, " \t\r\n", &save);
    int without = opt && (!strcasecmp(opt, "without") || !strcasecmp(opt, "--without") || !strcasecmp(opt, "bypass"));
    if (!cmd) cmd = "help";
    int d = find_device(arg), all = arg && strcasecmp(arg, "all") == 0;

    snprintf(ui.zoom, sizeof ui.zoom, "$ stabilizer %s", line_in);
    ui.zoom_at = now;

    if (!strcmp(cmd, "help")) {
        OUT("usage: stabilizer <command> [device]\n"
            "  list                     devices and their state\n"
            "  global                   all devices connected to the hub\n"
            "  filter <device>          show one device\n"
            "  start <device|all> [without]  start the fault scenario;\n"
            "                           'without' = baseline run with Stabilizer bypassed\n"
            "  compare [device]         WITHOUT vs WITH Stabilizer\n"
            "  status [device]          layers and live part values\n"
            "  confirm [device]         operator presence + confirmation (local)\n"
            "  reset <device|all>       back to NORMAL\n"
            "  incidents [domain]       real incidents analyzed (aircraft, train, ...)\n"
            "  monitor                  live QNX system and Stabilizer modules\n"
            "  arch                     where Stabilizer runs in QNX, libraries loaded\n"
            "  boot                     QNX boot sequence: real process start times\n"
            "  load | unload            start/stop the 7 layer processes\n"
            "  run <device|all>         player: types monitor, load, start, zoom, ...\n"
            "  zoom <view|off>          machine, stabilizer, explanation, terminal\n"
            "  notice [seconds|off]     fullscreen trade secret + disclaimer (15 s)\n"
            "  title [name]             load the title bar from a file in /data/stabilizer\n"
            "  show                     show all views (leave the fullscreen command line)\n"
            "devices: aircraft train car drone space\n");
        return 0;
    }
    if (!strcmp(cmd, "list")) {
        OUT("%-10s %-13s %-8s %s\n", "DEVICE", "STATE", "TIME", "PARTS");
        for (int i = 0; i < NSCEN; i++) {
            double t = dev_time(i, now);
            uint32_t col;
            char tbuf[16] = "-";
            if (ui.dev[i].started) snprintf(tbuf, sizeof tbuf, "T+%04.1f", t);
            OUT("%-10s %-13s %-8s %d\n", DEV_KEY[i], machine_status(t, ui.dev[i].bypass, &col, 1), tbuf, SCEN[i].nparts);
        }
        return 0;
    }
    if (!strcmp(cmd, "global")) {
        show_global();
        OUT("view: global connection, %d devices on the Stabilizer hub\n", NSCEN);
        return 0;
    }
    if (!strcmp(cmd, "filter")) {
        if (d < 0) { OUT("filter: unknown device '%s' (aircraft train car drone space)\n", arg ? arg : ""); return 1; }
        show_device(d);
        OUT("view: %s  (%d parts)\n", SCEN[d].machine, SCEN[d].nparts);
        return 0;
    }
    if (!strcmp(cmd, "start")) {
        if (ui.zoom_target == 3) ui.zoom_target = -1;   /* from the command line straight to the views */
        if (all) {
            for (int i = 0; i < NSCEN; i++) start_device(i, now, without);
            show_global();
            OUT("started all %d scenarios %s; faults at T+%.1f s\n", NSCEN,
                without ? "WITHOUT Stabilizer (baseline)" : "with Stabilizer", T_FAULT);
            return 0;
        }
        if (d < 0) { OUT("start: unknown device '%s' (aircraft train car drone space all)\n", arg ? arg : ""); return 1; }
        start_device(d, now, without);
        show_device(d);
        OUT("[%s] scenario started %s: %s\n", DEV_KEY[d], without ? "WITHOUT Stabilizer" : "with Stabilizer", SCEN[d].title);
        OUT("  based on %d %s (public report), simulated re-enactment\n", INCIDENTS[SCEN[d].incident].year,
            INCIDENTS[SCEN[d].incident].name);
        OUT("  T+00.0  BEFORE: normal operation, all 7 layers watching\n");
        OUT("  T+%04.1f  DURING: fault injected: %s\n", T_FAULT, SCEN[d].fault);
        if (without) {
            OUT("  Stabilizer bypassed: no layer reacts (baseline run)\n");
            OUT("  T+%04.1f  AFTER: expected: %s\n", T_FIX_END, SCEN[d].without);
            return 0;
        }
        OUT("  T+%04.1f  7 Stabilizer layers respond in sequence\n", LAYER_T(0));
        if (SCEN[d].autonomous) OUT("  T+%04.1f  decision taken onboard (no operator link), logged\n", LAYER_T(4));
        else OUT("  T+%04.1f  decision needs the local operator: stabilizer confirm %s\n", LAYER_T(4), DEV_KEY[d]);
        OUT("  T+%04.1f  AFTER: %s\n", T_FIX_END, SCEN[d].result);
        return 0;
    }
    if (!strcmp(cmd, "status")) {
        if (d < 0) d = arg ? -1 : focus_device();
        if (d < 0) { OUT("status: which device? (aircraft train car drone space)\n"); return 1; }
        return cmd_status(d, now, out, cap);
    }
    if (!strcmp(cmd, "confirm")) {
        if (d < 0) d = arg ? -1 : focus_device();
        if (d < 0) { OUT("confirm: which device?\n"); return 1; }
        double t = dev_time(d, now);
        if (!ui.dev[d].started || t < T_FAULT) { OUT("confirm: no active fault on %s\n", DEV_KEY[d]); return 1; }
        if (ui.dev[d].bypass) { OUT("confirm: Stabilizer is bypassed on %s (baseline run) - nothing to confirm\n", DEV_KEY[d]); return 1; }
        if (t >= LAYER_T(4) + LAYER_DUR) { OUT("confirm: too late, %s decision already applied with safe default\n", DEV_KEY[d]); return 1; }
        ui.dev[d].confirmed = 1;
        OUT("operator presence verified at the local console (no remote path)\n");
        OUT("decision for %s %s by operator\n", DEV_KEY[d], t < LAYER_T(4) ? "pre-approved" : "confirmed");
        return 0;
    }
    if (!strcmp(cmd, "boot")) {
        sample_boot();
        ui.boot = 1;
        ui.boot_at = now;
        ui.system = 0;
        ui.compare = -2;
        if (ui.view == VIEW_CORE) show_global(), ui.boot = 1;
        if (!boot_n) { OUT("boot: no data (QNX only, stabilizer-demo must run as root)\n"); return 0; }
        OUT("QNX boot sequence (process start, seconds after the kernel):\n");
        for (int i = 0; i < boot_n; i++)
            OUT("  T+%07.3f  %-24s %s\n", boot_ev[i].t, boot_ev[i].name, boot_ev[i].group);
        return 0;
    }
    if (!strcmp(cmd, "arch") || !strcmp(cmd, "core")) {
        show_core();
        OUT("QNX microkernel:  %s (pid 1), kernel space\n", arch.kernel[0] ? arch.kernel : "procnto");
        OUT("system services (user space, own address spaces):\n");
        for (int g = 0; g < NSERVICES; g++) {
            char names[160] = "";
            for (int k = 0; SERVICES[g].names[k]; k++)
                if (arch.svc_pid[g][k])
                    snprintf(names + strlen(names), sizeof names - strlen(names), "%s%s(%d)",
                             names[0] ? " " : "", SERVICES[g].names[k], arch.svc_pid[g][k]);
            OUT("  %-13s %s\n", SERVICES[g].label, names[0] ? names : "-");
        }
        OUT("STABILIZER layers (user space, beside the services):\n");
        for (int i = 0; i < 7; i++) {
            char pid[16] = "-";
            if (layer_alive(i)) snprintf(pid, sizeof pid, "%d", (int)layer_pid[i]);
            OUT("  %-16s %-8s %-30s %s\n", LAYER_NAME[i], pid, LAYER_WITH[i].with, LAYER_WITH[i].now ? "now" : "planned");
        }
        OUT("libraries  layers: %s\n", arch.layer_libs[0] ? arch.layer_libs : "(run: stabilizer load)");
        OUT("           demo:   %s\n", arch.demo_libs[0] ? arch.demo_libs : "-");
        OUT("applications: stabilizer-demo, stabilizer-term, sh\n");
        return 0;
    }
    if (!strcmp(cmd, "monitor")) {
        sample_system(now);
        ui.system = 1;
        ui.boot = 0;
        ui.compare = -2;
        OUT("%s\nCPUs %d   processes %d   uptime %02ld:%02ld:%02ld\n", sys.os, sys.cpus, sys.procs,
            sys.uptime_s / 3600, sys.uptime_s / 60 % 60, sys.uptime_s % 60);
        OUT("memory   %ld MB total, %ld MB free\n", sys.mem_total_mb, sys.mem_free_mb);
        OUT("STABILIZER MODULES          PID       STATE\n");
        OUT("  %-25s %-9d %s\n", "stabilizer-demo", (int)getpid(), "running (views + IPC)");
        if (sys.term_pid) OUT("  %-25s %-9d %s\n", "stabilizer-term", (int)sys.term_pid, "running (command line)");
        for (int i = 0; i < 7; i++) {
            if (layer_alive(i)) OUT("  %-25s %-9d %s\n", LAYER_NAME[i], (int)layer_pid[i], "loaded");
            else OUT("  %-25s %-9s %s\n", LAYER_NAME[i], "-", "not loaded");
        }
        OUT("layers: %d/7 loaded%s\n", layers_loaded(), layers_loaded() < 7 ? "  -  stabilizer load" : "");
        return 0;
    }
    if (!strcmp(cmd, "load")) {
        int started = load_layers();
        ui.system = 1;
        sample_system(now);
        for (int i = 0; i < 7; i++)
            OUT("  %-16s %s pid %d\n", LAYER_NAME[i], layer_alive(i) ? "loaded " : "FAILED ", (int)layer_pid[i]);
        OUT("%d started, %d/7 layers running as QNX processes\n", started, layers_loaded());
        return layers_loaded() == 7 ? 0 : 1;
    }
    if (!strcmp(cmd, "unload")) {
        unload_layers();
        OUT("layer processes stopped\n");
        return 0;
    }
    if (!strcmp(cmd, "zoom")) {
        static const char *Z[] = { "machine", "stabilizer", "explanation", "terminal" };
        int z = -2;
        if (!arg || !strcmp(arg, "off")) z = -1;
        for (int i = 0; i < 4; i++) if (arg && !strcasecmp(arg, Z[i])) z = i;
        if (z == -2) { OUT("zoom: machine | stabilizer | explanation | terminal | off\n"); return 1; }
        ui.zoom_target = z;
        OUT("zoom: %s\n", z < 0 ? "off" : Z[z]);
        return 0;
    }
    if (!strcmp(cmd, "notice")) {
        if (arg && !strcmp(arg, "off")) { ui.notice_until = 0; OUT("notice hidden\n"); return 0; }
        double secs = arg ? atof(arg) : 15;
        load_pages();
        ui.notice_at = now;
        ui.notice_until = now + (secs > 0 ? secs : 15);
        for (int i = 0; i < 2; i++)
            OUT("loaded %s/%s%s\n", content_dir, PAGE_FILE[i], pages[i].from_file ? "" : "  (missing: built-in text)");
        OUT("notice shown for %.0f s: trade secret, then disclaimer and copyright\n", secs > 0 ? secs : 15);
        return 0;
    }
    if (!strcmp(cmd, "title")) {
        /* stabilizer-demo runs as root and clients are not authenticated: only plain file
           names inside content_dir may be read, never an arbitrary path. */
        const char *file = arg ? arg : "title.txt";
        if (strchr(file, '/') || !strcmp(file, ".") || !strcmp(file, "..")) {
            OUT("title: give a file name inside %s, not a path\n", content_dir);
            return 1;
        }
        char path[PATH_MAX + 32], text_in[256];
        snprintf(path, sizeof path, "%s/%s", content_dir, file);
        long n = read_text(path, text_in, sizeof text_in);
        if (n <= 0) { OUT("title: cannot read %s\n", path); return 1; }
        text_in[strcspn(text_in, "\r\n")] = '\0';
        snprintf(title_text, sizeof title_text, "%s", text_in);
        title_at = now;
        OUT("loaded %s (%ld bytes)\n%s\n", path, n, title_text);
        return 0;
    }
    if (!strcmp(cmd, "show")) {
        ui.zoom_target = -1;
        OUT("views shown: machine, stabilizer, explanation, command line\n");
        return 0;
    }
    if (!strcmp(cmd, "run")) {
        if (arg && !all && d < 0) { OUT("run: unknown device '%s'\n", arg); return 1; }
        if (d >= 0) show_device(d);
        queue_run(d);
        OUT("player: the command line will type the %s sequence\n", d >= 0 ? DEV_KEY[d] : "all-devices");
        return 0;
    }
    if (!strcmp(cmd, "compare")) {
        if (arg && !all && d < 0) { OUT("compare: unknown device '%s'\n", arg); return 1; }
        if (d >= 0) {
            show_device(d);
            ui.compare = d;
            OUT("%-16s %-24s %s\n", "", "WITHOUT", "WITH STABILIZER");
            for (int r = 0; r < 3; r++) OUT("%-16s %-24s %s\n", SCEN[d].cmp[r][0], SCEN[d].cmp[r][1], SCEN[d].cmp[r][2]);
            OUT("without: %s\nwith:    %s\n", SCEN[d].without, SCEN[d].result);
        } else {
            show_global();
            ui.compare = -1;
            OUT("%-10s %-24s %s\n", "DEVICE", "WITHOUT", "WITH STABILIZER");
            for (int i = 0; i < NSCEN; i++) OUT("%-10s %-24s %s\n", DEV_KEY[i], SCEN[i].cmp[2][1], SCEN[i].cmp[2][2]);
        }
        return 0;
    }
    if (!strcmp(cmd, "incidents")) {
        if (arg && !all && d < 0) { OUT("incidents: unknown domain '%s' (aircraft train car drone space)\n", arg); return 1; }
        show_incidents(d);
        for (int i = 0; i < NINCIDENTS; i++) {
            const incident_t *in = &INCIDENTS[i];
            if (d >= 0 && in->domain != d) continue;
            int scen = SCEN[in->domain].incident == (int)(in - INCIDENTS);
            if (d >= 0) OUT("%d  %-30s %s%s\n      %s\n      %s\n", in->year, in->name, FAILURE_CLASS[in->cls].label,
                            scen ? "  [scenario]" : "", in->what, in->figure);
            else OUT("%-9s %d  %-30s %s\n", DEV_KEY[in->domain], in->year, in->name, FAILURE_CLASS[in->cls].label);
        }
        if (d < 0 || d == 3)
            for (size_t i = 0; i < sizeof DRONE_BALLPARK / sizeof DRONE_BALLPARK[0]; i++) OUT("drones: %s\n", DRONE_BALLPARK[i]);
        OUT("%d incidents analyzed. Deeper levels are proprietary, (c) Kourosh Maheri:\n"
            "scheduling, IPC, latency budgets, drivers, partitions, more scenarios,\n"
            "training data and more. Available upon cooperation with QNX (agreement / NDA).\n",
            d >= 0 ? inc_count(d) : NINCIDENTS);
        return 0;
    }
    if (!strcmp(cmd, "reset") || !strcmp(cmd, "stop")) {
        if (all) { for (int i = 0; i < NSCEN; i++) ui.dev[i].started = 0; OUT("all devices back to NORMAL\n"); return 0; }
        if (d < 0) { OUT("reset: unknown device '%s'\n", arg ? arg : ""); return 1; }
        ui.dev[d].started = 0;
        OUT("%s back to NORMAL\n", DEV_KEY[d]);
        return 0;
    }
    OUT("unknown command '%s' - try: stabilizer help\n", cmd);
    return 1;
}

static void *ipc_server(void *arg)
{
    name_attach_t *att = arg;
    stabilizer_msg_t msg;
    char reply[STABILIZER_REPLY_MAX];

    for (;;) {
        int rcvid = MsgReceive(att->chid, &msg, sizeof msg, NULL);
        if (rcvid == -1) continue;
        if (rcvid == 0) {
            struct _pulse *pulse = (struct _pulse *)&msg;
            if (pulse->code == _PULSE_CODE_DISCONNECT) ConnectDetach(pulse->scoid);
            continue;
        }
        if (msg.type == _IO_CONNECT) { MsgReply(rcvid, EOK, NULL, 0); continue; }
        if (msg.type > _IO_BASE && msg.type <= _IO_MAX) { MsgError(rcvid, ENOSYS); continue; }
        if (msg.type != STABILIZER_MSG_CMD) { MsgError(rcvid, EINVAL); continue; }

        msg.cmd[sizeof msg.cmd - 1] = '\0';
        pthread_mutex_lock(&lock);
        int status = run_command(msg.cmd, now_s(), reply, sizeof reply);
        pthread_mutex_unlock(&lock);
        MsgReply(rcvid, status, reply, strlen(reply) + 1);
    }
    return NULL;
}

/* Send a request to stabilizer-term (the command line) over QNX message passing. */
static int send_terminal(const char *text)
{
    stabilizer_msg_t msg = { .type = STABILIZER_MSG_CMD };
    char reply[64];
    snprintf(msg.cmd, sizeof msg.cmd, "%s", text);
    int coid = name_open(STABILIZER_TERM_IPC_NAME, 0);
    if (coid == -1) return -1;
    long rc = MsgSend(coid, &msg, sizeof msg, reply, sizeof reply);
    name_close(coid);
    return rc == -1 ? -1 : 0;
}

/* ---------- Screen setup ---------- */

typedef struct { screen_window_t win; screen_buffer_t buf; canvas_t c; int rect[4]; } view_t;

/* Double buffered: draw into the buffer Screen is not showing, then post it (no half-drawn frames). */
static int view_begin(view_t *v)
{
    screen_buffer_t bufs[2] = { NULL, NULL };
    if (screen_get_window_property_pv(v->win, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)bufs) != 0 || !bufs[0])
        return -1;
    v->buf = bufs[0];
    screen_get_buffer_property_pv(v->buf, SCREEN_PROPERTY_POINTER, (void **)&v->c.px);
    screen_get_buffer_property_iv(v->buf, SCREEN_PROPERTY_STRIDE, &v->c.stride);
    v->c.stride /= 4;
    return 0;
}

static int make_view(screen_context_t ctx, view_t *v, int x, int y, int w, int h, int sensitivity)
{
    int usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE, format = SCREEN_FORMAT_RGBX8888;
    int pos[2] = { x, y }, size[2] = { w, h };
    if (screen_create_window(&v->win, ctx) != 0 ||
        screen_set_window_property_iv(v->win, SCREEN_PROPERTY_USAGE, &usage) != 0 ||
        screen_set_window_property_iv(v->win, SCREEN_PROPERTY_FORMAT, &format) != 0 ||
        screen_set_window_property_iv(v->win, SCREEN_PROPERTY_SENSITIVITY, &sensitivity) != 0 ||
        screen_set_window_property_iv(v->win, SCREEN_PROPERTY_POSITION, pos) != 0 ||
        screen_set_window_property_iv(v->win, SCREEN_PROPERTY_SIZE, size) != 0 ||
        screen_set_window_property_iv(v->win, SCREEN_PROPERTY_BUFFER_SIZE, size) != 0 ||
        screen_create_window_buffers(v->win, 2) != 0 ||
        view_begin(v) != 0)
        return -1;
    v->c.w = w;
    v->c.h = h;
    v->rect[0] = v->rect[1] = 0;
    v->rect[2] = w;
    v->rect[3] = h;
    return 0;
}

int main(int argc, char **argv)
{
    int wait_mode = 0;
    const char *title_override = NULL;
    for (int opt; (opt = getopt(argc, argv, "c:t:w")) != -1;) {
        if (opt == 'c') snprintf(content_dir, sizeof content_dir, "%s", optarg);
        else if (opt == 't') title_override = optarg;
        else if (opt == 'w') wait_mode = 1;
        else { fprintf(stderr, "usage: %s [-c CONTENT_DIR] [-t TITLE_TEXT] [-w]\n", argv[0]); return 2; }
    }

    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    stabilizer_banner(0, "Demo views (QNX Screen)");

    name_attach_t *att = name_attach(NULL, STABILIZER_IPC_NAME, 0);
    pthread_t ipc_thread;
    if (!att) fprintf(stderr, "name_attach(%s) failed: %s - commands disabled\n", STABILIZER_IPC_NAME, strerror(errno));
    else if (pthread_create(&ipc_thread, NULL, ipc_server, att) != 0) perror("pthread_create");
    else printf("Listening for commands on /dev/name/local/%s\n", STABILIZER_IPC_NAME);

    char self[PATH_MAX];
    if (realpath(argv[0], self)) snprintf(exe_dir, sizeof exe_dir, "%s", dirname(self));
    signal(SIGCHLD, SIG_IGN);  /* layer processes are reaped automatically */

    screen_context_t ctx;
    screen_window_t probe;
    screen_event_t ev;
    int disp[2];
    if (screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT) != 0 ||
        screen_create_event(&ev) != 0 ||
        screen_create_window(&probe, ctx) != 0 ||
        screen_get_window_property_iv(probe, SCREEN_PROPERTY_SIZE, disp) != 0) {
        perror("screen setup (is screen running?)");
        return 1;
    }
    screen_destroy_window(probe);

    /* Title bar on top; below it 4 quadrants (the bottom-left one is stabilizer-term).
       Views take pointer input (header click = fullscreen) but never keyboard focus. */
    int hw = disp[0] / 2, hh = (disp[1] - TITLE_H) / 2;
    view_t title, machine, stab, expl, notice;
    if (make_view(ctx, &title, 0, 0, disp[0], TITLE_H, SCREEN_SENSITIVITY_NEVER) != 0 ||
        make_view(ctx, &machine, 0, TITLE_H, hw, hh, SCREEN_SENSITIVITY_MASK_NO_FOCUS) != 0 ||
        make_view(ctx, &stab, hw, TITLE_H, disp[0] - hw, hh, SCREEN_SENSITIVITY_MASK_NO_FOCUS) != 0 ||
        make_view(ctx, &expl, hw, TITLE_H + hh, disp[0] - hw, disp[1] - TITLE_H - hh, SCREEN_SENSITIVITY_MASK_NO_FOCUS) != 0 ||
        make_view(ctx, &notice, 0, 0, disp[0], disp[1], SCREEN_SENSITIVITY_NEVER) != 0) {
        perror("screen window setup");
        return 1;
    }
    int hidden = 0, notice_z = 100;
    screen_set_window_property_iv(notice.win, SCREEN_PROPERTY_VISIBLE, &hidden);
    screen_set_window_property_iv(notice.win, SCREEN_PROPERTY_ZORDER, &notice_z);
    printf("Title %dx%d; views %dx%d: machine, stabilizer, explanation; terminal goes at 0,%d\n",
           disp[0], TITLE_H, hw, hh, TITLE_H + hh);

    /* -w: start with an empty title and the command line full screen; everything else is
       loaded later from the command line (stabilizer title, notice, show). */
    load_pages();
    if (!wait_mode) {
        char path[PATH_MAX + 32];
        snprintf(path, sizeof path, "%s/title.txt", content_dir);
        if (title_override || read_text(path, title_text, sizeof title_text) <= 0)
            snprintf(title_text, sizeof title_text, "%s", title_override ? title_override : BUILTIN_TITLE);
        title_text[strcspn(title_text, "\r\n")] = '\0';
        title_at = 0;
    } else {
        ui.zoom_target = 3;
    }
    int title_drawn = -1;

    view_t *quad[3] = { &machine, &stab, &expl };
    int quad_pos[3][2] = { { 0, TITLE_H }, { hw, TITLE_H }, { hw, TITLE_H + hh } };
    int zoom_applied = -1, notice_shown = 0;
    double sampled = 0;

    for (unsigned tick = 0; running; tick++) {
        double frame_start = now_s();
        pthread_mutex_lock(&lock);

        while (screen_get_event(ctx, ev, 0) == 0) {
            int type = SCREEN_EVENT_NONE;
            screen_get_event_property_iv(ev, SCREEN_PROPERTY_TYPE, &type);
            if (type == SCREEN_EVENT_NONE) break;
            if (type != SCREEN_EVENT_POINTER) continue;
            screen_window_t w = NULL;
            int pos[2] = {0, 0}, buttons = 0;
            screen_get_event_property_pv(ev, SCREEN_PROPERTY_WINDOW, (void **)&w);
            screen_get_event_property_iv(ev, SCREEN_PROPERTY_SOURCE_POSITION, pos);
            screen_get_event_property_iv(ev, SCREEN_PROPERTY_BUTTONS, &buttons);
            int click = (buttons & SCREEN_LEFT_MOUSE_BUTTON) && !(ui.buttons & SCREEN_LEFT_MOUSE_BUTTON);
            for (int q = 0; q < 3; q++) {
                if (w != quad[q]->win) continue;
                if (q == 0) { ui.hover_x = pos[0]; ui.hover_y = pos[1]; ui.hover_at = frame_start; }
                if (click && pos[1] < HDR_H) ui.zoom_target = ui.zoom_target == q ? -1 : q;   /* header: fullscreen */
                else if (click && q == 0) handle_click(&machine.c, pos[0], pos[1], frame_start);
            }
            ui.buttons = buttons;
        }

        if (frame_start - sampled >= 1.0) { sample_system(frame_start); sampled = frame_start; }

        int dev = focus_device();
        double t = dev >= 0 ? dev_time(dev, frame_start) : 0;
        int part_sel = ui.view == VIEW_DEVICE && ui.mode == SEL_PART;
        int inc_sel = ui.view == VIEW_INCIDENTS && ui.inc_sel >= 0;
        int focus = part_sel ? INFO[ui.sel][ui.part].layers
                  : inc_sel ? FAILURE_CLASS[INCIDENTS[ui.inc_sel].cls].layers : 0;
        const char *focus_name = part_sel ? SCEN[ui.sel].parts[ui.part].name
                               : inc_sel ? FAILURE_CLASS[INCIDENTS[ui.inc_sel].cls].label : NULL;

        view_begin(&machine);
        view_begin(&stab);
        view_begin(&expl);
        draw_machine(&machine.c, tick, frame_start);
        draw_stabilizer(&stab.c, dev, t, tick, focus, focus_name);
        draw_explanation(&expl.c, frame_start, tick);
        int visible = title_at < 0 ? 0 : title_at == 0 ? 1 << 20 : (int)((frame_start - title_at) * 45);
        if (visible > (int)strlen(title_text)) visible = 1 << 20;   /* fully typed: stop redrawing */
        if (visible != title_drawn) {
            view_begin(&title);
            draw_title(&title.c, title_text, visible);
            screen_post_window(title.win, title.buf, 1, title.rect, 0);
            title_drawn = visible;
        }
        int show_notice = ui.notice_until > frame_start;
        if (show_notice) { view_begin(&notice); draw_notice(&notice.c, frame_start, tick); }
        int zoom_target = ui.zoom_target;
        char player[sizeof ui.player];
        snprintf(player, sizeof player, "%s", ui.player);
        ui.player[0] = '\0';
        pthread_mutex_unlock(&lock);

        /* Fullscreen: the window keeps its buffer and Screen scales it up (2x) above the others. */
        if (zoom_target != zoom_applied) {
            if (zoom_applied >= 0 && zoom_applied < 3) {
                int z = 0, size[2] = { quad[zoom_applied]->c.w, quad[zoom_applied]->c.h };
                screen_set_window_property_iv(quad[zoom_applied]->win, SCREEN_PROPERTY_POSITION, quad_pos[zoom_applied]);
                screen_set_window_property_iv(quad[zoom_applied]->win, SCREEN_PROPERTY_SIZE, size);
                screen_set_window_property_iv(quad[zoom_applied]->win, SCREEN_PROPERTY_ZORDER, &z);
            }
            if (zoom_applied == 3) send_terminal("zoom off");
            if (zoom_target >= 0 && zoom_target < 3) {
                int z = 50, pos[2] = { 0, TITLE_H }, size[2] = { disp[0], disp[1] - TITLE_H };
                screen_set_window_property_iv(quad[zoom_target]->win, SCREEN_PROPERTY_POSITION, pos);
                screen_set_window_property_iv(quad[zoom_target]->win, SCREEN_PROPERTY_SIZE, size);
                screen_set_window_property_iv(quad[zoom_target]->win, SCREEN_PROPERTY_ZORDER, &z);
            }
            int ok = 1;
            if (zoom_target == 3) {   /* the terminal may still be starting: retry next frame */
                char msg[64];
                snprintf(msg, sizeof msg, "zoom 0 %d %d %d", TITLE_H, disp[0], disp[1] - TITLE_H);
                ok = send_terminal(msg) == 0;
            }
            zoom_applied = ok ? zoom_target : -1;
        }

        /* RUN player: the command line types the sequence; without it, just start the scenario. */
        if (player[0]) {
            char msg[sizeof player + 8];
            snprintf(msg, sizeof msg, "type %s", player);
            if (send_terminal(msg) != 0) {
                const char *st = strstr(player, "stabilizer start ");
                char cmdline[64] = "start all", reply[STABILIZER_REPLY_MAX];
                if (st) sscanf(st + 11, "%63[^\n]", cmdline);
                pthread_mutex_lock(&lock);
                run_command(cmdline, now_s(), reply, sizeof reply);
                pthread_mutex_unlock(&lock);
            }
        }

        screen_post_window(machine.win, machine.buf, 1, machine.rect, 0);
        screen_post_window(stab.win, stab.buf, 1, stab.rect, 0);
        screen_post_window(expl.win, expl.buf, 1, expl.rect, 0);
        if (show_notice) {
            int on = 1;
            if (!notice_shown) screen_set_window_property_iv(notice.win, SCREEN_PROPERTY_VISIBLE, &on);
            screen_post_window(notice.win, notice.buf, 1, notice.rect, 0);
            notice_shown = 1;
        } else if (notice_shown) {
            screen_set_window_property_iv(notice.win, SCREEN_PROPERTY_VISIBLE, &hidden);
            screen_post_window(notice.win, notice.buf, 1, notice.rect, 0);
            notice_shown = 0;
        }

        double spent = now_s() - frame_start;
        if (spent < 1.0 / FPS) usleep((useconds_t)((1.0 / FPS - spent) * 1e6));
    }

    unload_layers();
    if (att) name_detach(att, 0);
    screen_destroy_event(ev);
    screen_destroy_window(title.win);
    screen_destroy_window(machine.win);
    screen_destroy_window(stab.win);
    screen_destroy_window(expl.win);
    screen_destroy_window(notice.win);
    screen_destroy_context(ctx);
    return 0;
}
