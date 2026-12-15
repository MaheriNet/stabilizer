# Stabilizer: project blueprint

This document lists what exists in this repository, how it fits together, what has been
built and verified, and what is **not** covered yet. It is meant to be read before
evaluating or extending the project.

## 1. In one paragraph

Stabilizer is a design for machine cognition with operator override on **QNX OS 8.0**: seven
supervisory layers (observation → verification) that detect, contain and recover from faults
in safety-critical machines, while the local operator keeps the final say and no remote party
can take control. This repository contains the QNX build, the 7-layer program skeleton, a
working **QNX Screen** demonstration with a **QNX message-passing** control CLI, five
simulated fault scenarios run **without and with** Stabilizer, an analysis of 20 real public
incidents, and host-side automated tests.

## 2. What is in the repository

| Path | What it is |
|---|---|
| `src/observation/trace_reader.c` | Layer 1. Calls the QNX `TraceEvent()` kernel API; when resident, emits a heartbeat trace event every second (verified on QNX 8.0). |
| `src/calibration`, `prediction`, `prevention`, `decision`, `actuation`, `verification` | Layers 2–7: **skeletons**. They run as separate resident QNX processes (`-r`) but contain no logic yet. |
| `src/common/stabilizer.h` | Version/banner helper and the resident layer main loop. |
| `src/common/stabilizer_ipc.h` | Message format of the control protocol (QNX native message passing). |
| `src/cli/stabilizer.c` | `stabilizer` command: `name_open()` + `MsgSend()` to the demo. |
| `src/gui/demo.c` | QNX Screen demo: MACHINE, STABILIZER, EXPLANATION views, title bar, mouse input, and the message-passing server (`name_attach()` / `MsgReceive()` / `MsgReply()`). Contains the 5 scenarios and per-part data. |
| `src/gui/terminal.c` | Native QNX Screen terminal: `/bin/sh` on a QNX pty, runs as a real non-root user, types presenter scripts or RUN sequences by itself, fullscreen on request. Serves `stabilizer-term` over message passing. |
| `src/tools/screenshot.c` | `stabilizer-shot`: captures the QNX display (`screen_read_display`) to verify what is on screen. |
| `src/gui/incidents.h` | The 20 analysed incidents and failure-class → layer mapping. |
| `src/gui/draw.h`, `src/gui/font9x15.h` | Software drawing primitives and a public-domain bitmap font. |
| `tests/test_scenarios.c`, `tests/stubs/` | Host tests (`make test`) with stand-ins for the QNX headers. |
| `scripts/qnx-vm.sh` | Headless QNX 8.0 VM on QEMU/KVM (works with RHEL's `qemu-kvm`, no bridge needed). |
| `scripts/qnx-gui.sh` | Graphical QNX 8.0 VM on VMware Workstation: build image, deploy, run, video mode, recording to MP4, VM resources, stress test, clean shutdown. |
| `scripts/host-showcase.sh` | Host capacity vs VM allocation (no vendor names), build + tests, the 7 layers running locally. |
| `scripts/demo/*.txt` | Presenter scripts typed into the QNX command line for the video. |
| `tools/gen_font.py` | Converts the X11 misc-fixed font into `font9x15.h`. |
| `content/` | Title bar, trade-secret and disclaimer texts, loaded on QNX from `/data/stabilizer`. |
| `docs/images/` | Screenshots taken from the recorded QNX display. |
| `LICENSE`, `NOTICE` | MIT License; trademark and disclaimer notice. |
| `docs/INCIDENTS.md` | The incident analysis with official sources. |
| `Makefile` | `make` (aarch64le), `make ARCH=x86_64`, `make HOST=1`, `make test`. |

**Deliberately not in the repository**

- The QNX SDP 8.0 itself (licensed by QNX; each user needs their own).
- VM images, SSH keys and the generated QNX user password (kept outside the repo).
- Deeper levels: scheduling, IPC, latency budgets, drivers, partitions, additional
  scenarios, training data and more, including the lower-level integration of the
  incident lessons.
  These are a **trade secret**, © Kourosh Maheri; **available upon cooperation with QNX**:
  they can be provided to QNX or to selected stakeholders under agreement / NDA. The code in this repository is open source under the MIT License (see `LICENSE`).

## 3. Architecture as built

```mermaid
flowchart LR
    subgraph QNX["QNX OS 8.0 (VMware VM, x86_64)"]
        term["stabilizer-term<br/>/bin/sh on a pty<br/>user kouroshmaheri"]
        cli["stabilizer (CLI)<br/>name_open + MsgSend"]
        demo["stabilizer-demo<br/>name_attach 'stabilizer'<br/>MsgReceive / MsgReply"]
        screen["QNX Screen<br/>+ drm-vmwgfx"]
        layers["stabilizer-observation ... -verification<br/>7 resident processes (no logic yet)"]
        term -- "types command" --> cli
        cli -- "QNX message passing" --> demo
        demo -- "RUN: type these lines / zoom" --> term
        demo -- "stabilizer load: posix_spawn" --> layers
        demo -- "5 windows" --> screen
        term -- "1 window" --> screen
    end
    host["Linux host<br/>qcc build, scp deploy, VMware"] -- "make + scripts/qnx-gui.sh" --> QNX
```

Display (1280×768): a title bar on top, then four quadrants:

| MACHINE (clickable) | STABILIZER (7 layers + operator banner) |
|---|---|
| **COMMAND LINE** (`stabilizer-term`) | **EXPLANATION** (timeline, part details, compare, incidents) |

Scenario timeline (same for every machine, 26 s): **BEFORE** the fault (0–5 s, every layer
shows its normal job) → fault at T+5.0 s → **DURING**: layers 1–7 act one after another (1.8 s
each) → **AFTER**: stabilized at T+18.6 s, every layer shows its follow-up. The operator can
confirm the decision from the local console (`stabilizer confirm`); without confirmation a
safe default is applied locally. The EXPLANATION view shows the re-enacted incident and how the
fault travels through the QNX system (source → driver → IPC → process → actuator), turning
gold where Stabilizer stops it.

## 4. What was done

1. **Toolchain.** Installed QNX SDP 8.0 (build 141) as a normal user, `qcc` builds for
   `aarch64le` and `x86_64`.
2. **Headless QNX VM.** `mkqnximage` image on QEMU/KVM. RHEL 10 lacks `brctl`, so the VM uses
   QEMU user-mode networking with SSH forwarding. All 7 layer binaries run on QNX 8.0 and the
   `TraceEvent()` call succeeds.
3. **Graphical QNX VM.** QEMU's `vmware-svga` is rejected by QNX's vmwgfx DRM driver (probe
   error −89) and the VirtIO Screen package is not available for this account, so the GUI runs
   on VMware Workstation with the "Screen Board Support VMware (vmwgfx)" package.
4. **QNX Screen applications.** Software-rendered demo views and a terminal emulator, with
   mouse input that never steals keyboard focus from the terminal.
5. **Scenarios.** One per machine, each a simulated re-enactment of a public incident:
   aircraft (Lion Air 610, AoA sensor), train (Santiago de Compostela, curve overspeed), car
   (Uber ATG Tempe, object classification), drone (Hong Kong show, GPS interference), Mars
   lander (Pathfinder, priority inversion). 30 parts with live values, roles, links to other
   parts, and the layers that act on them; before / during / after text for every layer; the
   fault path through the QNX system.
6. **Control over QNX message passing.** `stabilizer list | global | filter | start [without] |
   status | confirm | compare | incidents | reset`, served by the demo, used from the QNX shell.
7. **Without vs with.** Every scenario can run with Stabilizer bypassed (ends FAILED) and with it
   (ends STABILIZED); `compare` shows both side by side.
8. **Incident analysis.** 20 public incidents (4 per domain), checked against official reports,
   plus sourced drone-incident figures; see `docs/INCIDENTS.md`.
9. **Real user.** The command line runs as the non-root QNX user `kouroshmaheri` on host `qnx`.
10. **Video tooling.** Presenter scripts typed by the terminal itself, received commands shown
    zoomed in, one-command start: `scripts/qnx-gui.sh video [name]`.
11. **Tests.** `make test`: host checks of every scenario in both modes, all commands, the
    content files and text layout.
12. **RUN player and system view.** RUN (or `stabilizer run <device>`) makes the command line
    type `monitor` (live QNX data: CPUs, memory, processes, modules), `load` (the 7 layers start
    as resident QNX processes with real PIDs), `start`, fullscreen, `confirm`, `compare`.
13. **Fullscreen.** Any of the 4 views can be shown full screen (`stabilizer zoom …` or a header
    click); Screen scales the window, the content keeps running.
14. **IP notice.** `stabilizer notice` shows the trade-secret statement full screen (video opening).
15. **Where it runs in QNX.** CORE view / `stabilizer arch`: own ring diagram of the QNX
    microkernel architecture filled with live data: `procnto` (pid 1) in kernel space, the system
    services found in `/proc` (drivers, file systems, networking, graphics, logging) and the 7
    Stabilizer layers as a user-space ring sector beside them, with real PIDs, what each layer
    works with (now / planned), and the libraries actually loaded (`pidin -p PID mem`): layers
    `ldqnx-64.so.2 libc.so.6 libgcc_s.so.1`, demo adds `libscreen.so.1 libm.so.3`.
16. **Loaded from the command line.** The title bar, trade-secret page and disclaimer are text
    files ([content/](../content/)) copied into the QNX file system (`/data/stabilizer/`). In video
    mode the demo starts bare (`-w`): the command line is full screen and types `stabilizer title`,
    `stabilizer notice` and `stabilizer show` to load them and reveal the views.
17. **Boot sequence.** `stabilizer boot` reads each process's real start time from procfs
    (`DCMD_PROC_INFO`) relative to the kernel's boot time: kernel at T+0, drivers, file systems,
    networking and graphics within ~0.8 s, then the Stabilizer processes. The VMware console stays
    black while QNX boots, so the boot is shown from this data; `video --boot` reboots first.
18. **Display capture.** `stabilizer-shot` captures the real QNX display, used to verify all of the above.

## 5. Covered (built and verified)

| Item | How it was verified |
|---|---|
| QNX build for aarch64le and x86_64 | `qcc` builds without warnings; `file` shows QNX ELF executables |
| 7 layer processes start on QNX 8.0 | Run on the QEMU VM over SSH |
| `TraceEvent()` kernel call | Succeeds on QNX 8.0 |
| QNX Screen GUI (4 views + title + terminal) | Running in VMware; layouts also rendered on the host and checked |
| QNX message passing (`name_attach` / `MsgSend`) | `/dev/name/local/stabilizer` registered; all commands tested on QNX as root and as `kouroshmaheri` |
| Without/with behaviour of all 5 scenarios | `make test` (both modes per scenario) and on QNX (car: FAILED vs STABILIZED) |
| Operator confirmation rules | Tests: refused before the fault, after the decision window, and when bypassed |
| Presenter mode | Train script run on QNX; confirmation landed inside the decision window |
| Text fits on screen | `make test` layout checks (caught and fixed 3 overflows) |
| 7 layers as resident QNX processes | `stabilizer load` on QNX: 7 PIDs, shown in `monitor`, the STABILIZER view and `pidin` |
| Live system monitor | `stabilizer monitor` on QNX (CPUs, RAM from the syspage, free memory, process count) |
| RUN player, fullscreen, notice | Run on QNX and checked on captured screenshots of the QNX display |
| Placement in QNX + libraries | `stabilizer arch` on QNX: kernel `procnto-smp-instr` pid 1, 18 system services found, 7 layer PIDs, libraries from `pidin`; `ldd` as the non-root user confirms `libc.so.6`, `libgcc_s.so.1`. As non-root, QNX refuses to inspect other processes (`Operation not permitted`). |
| Small footprint under load | `scripts/qnx-gui.sh stress` with the VM cut to **1 vCPU / 768 MB**: 7 layers loaded + 5 scenarios at once with the GUI → all 5 STABILIZED, QNX CPU 88% idle, ~250 MB used in total (OS + GUI + Stabilizer), each layer process ~600 KB. 512 MB does not boot this graphical image. |
| Incident facts | Research against official reports; corrections applied (e.g. Angrois 80 dead, Amtrak 188 at 106 mph, Balasore 295) |

### Verification run (latest)

| Check | Result |
|---|---|
| Strict builds (`-Wall -Wextra -Wshadow`), QNX x86_64 + aarch64le and host | no warnings (except intentional table-driven format strings) |
| `make test` | all checks pass |
| Tests under AddressSanitizer + UBSan (Fedora container) | no memory or undefined-behaviour errors |
| Tests under Valgrind | no memory errors, no leaks |
| cppcheck | no findings in real code (only artefacts of the host test stubs) |
| ShellCheck on `scripts/*.sh` | clean |
| Every `stabilizer` command on QNX as the non-root user | correct output and exit codes, including invalid input |
| 10x load/arch/boot/monitor/unload + 30x arch on QNX | no leftover processes, demo heap stable |
| Full tour with `video --boot` on QNX | runs end to end; checked on captured screens |

Fixed during this review: stack overflow in two views on displays ≥1600 px wide (test now
draws all views at 300–1920 px under ASan), `stabilizer title` could make the root demo read any
file (now only file names inside `/data/stabilizer`), `status` ignored bypassed runs, the title bar
was redrawn every frame, `stabilizer-shot` could overflow with several displays, a layer that
failed to start could count as loaded.

## 6. Not covered (yet)

Be explicit about these when presenting.

- **Layers 2–7 have no logic yet.** They run as resident QNX processes (real PIDs after
  `stabilizer load`) but do no work; layer 1 only emits a trace heartbeat. The layer behaviour
  shown in the demo is **simulated inside `stabilizer-demo`**, not produced by the seven
  processes talking to each other.
- **Scenario data is simulated.** No real sensors, ECUs, vehicles or hardware-in-the-loop.
  The screens say "simulated re-enactment". The re-enactments follow the public reports but do
  not claim that Stabilizer would have prevented the real accidents.
- **The QNX fault path is illustrative.** The driver / IPC / process chain shows where such a
  fault would travel in a QNX system; the demo does not intercept real messages.
- **Real-time properties are not measured.** No thread priorities, adaptive partitioning,
  deadlines, worst-case latency or jitter measurements yet.
- **Observation is minimal.** Layer 1 inserts one trace event; it does not yet read the trace
  stream, IPC statistics or thermal data.
- **No quantum backend.** "Quantum + classical fallback" is a design element; only the idea of
  a fallback is shown in the drone scenario.
- **Operator override is not cryptographic.** `stabilizer confirm` is a console command. There
  is no key, no physical-presence check, and no authentication beyond the QNX user account.
- **"No remote control" is a design goal, not enforced.** The demo VM runs `sshd` for
  deployment, and the control channel is local message passing without access control.
- **Self-repair / hardware resource redistribution** (actuation) is not implemented.
- **Forward software development (FSD)** in layer 7 is not implemented.
- **No safety certification** or standards work (ISO 26262, DO-178C, EN 50128, IEC 61508).
- **Targets.** aarch64 binaries build but were not run on aarch64 hardware. The GUI runs only on
  the VMware x86_64 image; the QEMU GUI path is not supported (see §4.3).
- **Tests run on the host** with header stand-ins. There are no automated on-target tests; the
  QNX checks above were run by hand over SSH.
- **Incident analysis is high level.** 20 major incidents were analysed in detail, informed by
  public reporting on thousands of events. Nothing in this repository is trained on incident
  data. It maps public failure classes to layers and does not claim Stabilizer would have
  prevented any accident. The lower-level integration is withheld (trade secret).
- **IDE projects.** No QNX Momentics (Eclipse) or VS Code QNX Toolkit project files.
- **Final video** is not produced yet (scripts and tooling are ready).

## 7. Reproduce

```sh
source ~/qnx800/qnxsdp-env.sh
make ARCH=x86_64 && make test
scripts/qnx-vm.sh run          # headless QEMU: runs the 7 layer processes
scripts/qnx-gui.sh run         # VMware GUI: demo + command line (needs the vmwgfx package)
scripts/qnx-gui.sh video       # same, and the command line types the tour (about 5.5 minutes)
scripts/qnx-gui.sh record --boot   # reboot, play the tour and record the QNX display to MP4
```

## 8. Suggested next steps

1. Give layers 1–7 real logic and connect them with QNX message passing (replace the simulation).
2. Observation: read the QNX trace stream and `pidin`/system statistics for real inputs.
3. Real-time: priorities, adaptive partitioning, and measured latency per layer.
4. Operator override: key-based, presence-gated confirmation; remove remote paths in the target image.
5. On-target automated tests, and an aarch64 hardware run.
