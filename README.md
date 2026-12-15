# 🛡️ System Stabilizer

*Codename: Satrap's Divan*

**Machine cognition with operator override, built on QNX OS 8.0**

Stabilizer is a seven-layer real-time stabilization system. It watches a machine, learns its
normal behaviour, predicts failures, contains faults and repairs what it can, while the local
operator always keeps the final say. Each layer runs as its own QNX process in its own address
space, and the layers talk to each other through QNX native message passing.

![Aircraft scenario on QNX: the fault, the seven layers and the fault path through QNX](docs/images/aircraft-during.png)

> 📌 **Start here:** [docs/BLUEPRINT.md](docs/BLUEPRINT.md) lists what is built and verified,
> and what is not covered yet.

## 🔗 Links

| | |
|---|---|
| 🗳️ Devpost entry | https://devpost.com/software/system-stabilizer |
| 🏆 QNX Global Hackathon | https://qnx.devpost.com/ · [project gallery](https://qnx.devpost.com/project-gallery) |
| ▶️ Demo video (2:55) | https://youtu.be/V1QtQhUwodQ |
| 🎞️ Full tour (5:48) | https://youtu.be/IQvWw5Pn8qg |
| 📺 YouTube channel | https://www.youtube.com/@MaheriNetwork |
| 📦 Release v1.0.0 | https://github.com/MaheriNet/stabilizer/releases/tag/v1.0.0 |
| 📌 Start here | [docs/BLUEPRINT.md](docs/BLUEPRINT.md): what is built, verified and not covered |
| 📚 Incidents and sources | [docs/INCIDENTS.md](docs/INCIDENTS.md) |
| 🎬 Video contents and credits | [docs/VIDEO.md](docs/VIDEO.md) |
| ⚖️ Licence and notices | [LICENSE](LICENSE) (MIT) · [NOTICE](NOTICE) |
| 🧰 Get QNX SDP 8.0 (free, non-commercial) | https://qnx.software/en/developers/get-started/qnx-everywhere |
| 📖 QNX SDP 8.0 quick start | https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxsdp.quickstart/topic/about.html |
| 👤 Author | [github.com/MaheriNet](https://github.com/MaheriNet) · [maheri.net](https://maheri.net) |

## ✨ Highlights

- 🧩 **Seven isolated QNX processes**: Observation, Calibration, Prediction, Prevention,
  Decision, Actuation, Verification.
- 🧑‍✈️ **Operator override first**: decisions are confirmed locally; with no operator, a safe
  default is applied on the machine itself. Machines without a link decide onboard.
- 🔁 **Five incident re-enactments**, one per machine, each shown before, during and after the
  fault, with and without Stabilizer.
- 🔍 **Fault path through QNX**: sensor → driver / resource manager → IPC → control process →
  actuator, and where Stabilizer stops it.
- 🖥️ **Native QNX Screen apps**: a four-part live demo and a terminal running a real QNX shell.
- 🧪 **Tested**: 762 host checks, including every scenario in both modes and the timing of every
  presenter script.

## 🧠 Seven-layer architecture

| # | Layer | Role | Source |
|---|-------|------|--------|
| 1 | 👁️ Observation | Watches IPC, thermal and sensors (QNX `TraceEvent`) | `src/observation/trace_reader.c` |
| 2 | 📏 Calibration | Learns each machine's own baseline | `src/calibration/baseline.c` |
| 3 | 🔮 Prediction | Quantum backend with a classical onboard fallback | `src/prediction/quantum_interface.c` |
| 4 | 🧱 Prevention | Isolates bad data, sheds load before it fails | `src/prevention/load_shedding.c` |
| 5 | ⚖️ Decision | Weighs all inputs; the local operator decides first | `src/decision/override_handler.c` |
| 6 | 🔧 Actuation | Self-repair and redistribution of resources | `src/actuation/process_manager.c` |
| 7 | ✅ Verification | Feedback loop and forward software development | `src/verification/feedback_loop.c` |

![Where Stabilizer sits in QNX: next to the system services around the microkernel](docs/images/qnx-core.png)

## 🚦 Scenarios

Each scenario is a **simulated re-enactment** of a public incident. It runs for 26 seconds:
**before** the fault (all layers watching), **during** it (layers 1 to 7 act one after another)
and **after** it (each layer's follow-up).

| Machine | Re-enacted incident (public report) | Fault in the demo | Where Stabilizer stops it |
|---|---|---|---|
| Aircraft (airliner) | Lion Air 610, 2018 | One AoA sensor reads 21° too high; auto trim pushes the nose down | Prevention at IPC: no auto trim from a single sensor; pilot confirms |
| Train (high speed) | Santiago de Compostela, 2013 | 179 km/h toward an 80 km/h curve, no automatic braking after ERTMS ended | Onboard speed supervision from the track map; safe default if the driver does not respond |
| Car (self-driving test) | Uber ATG, Tempe, 2018 | Object 5.6 s ahead, classification keeps changing, emergency braking off | Unknown object treated as an obstacle; emergency brake; safety driver confirms |
| Drone (light-show fleet) | Hong Kong drone show, 2018 | GPS interfered with, position jumps | GPS ranked below IMU + camera; the drone decides alone and lands (quantum link down: onboard fallback) |
| Spacecraft (Mars lander) | Mars Pathfinder, 1997 | Priority inversion: high-priority bus task blocked by a low-priority task | Priority inheritance on the mutex (QNX mutexes inherit priority); no ground contact needed |

Re-enactments use simulated values. They do not claim that Stabilizer would have prevented the
real accidents. Behind every one of these reports are people who are no longer with us; this
work is dedicated to preventing similar outcomes.

| 🛰️ Mars lander, priority inversion | ⚖️ Without vs with Stabilizer |
|---|---|
| ![Mars lander scenario](docs/images/mars-lander.png) | ![Comparison of all five scenarios](docs/images/compare.png) |

## 📚 Incident analysis

Twenty public incidents across aircraft, trains, cars, drones and spacecraft were analysed and
mapped to failure classes and Stabilizer layers, with official sources:
[docs/INCIDENTS.md](docs/INCIDENTS.md). How Stabilizer integrates these lessons at the lower
level is a trade secret (see [Intellectual property](#-intellectual-property)).

![Incident analysis view](docs/images/incidents.png)

## 🎬 Demo video

▶️ **[Watch the demo on YouTube](https://youtu.be/V1QtQhUwodQ)** (2:55, recorded live from QNX OS 8.0) ·
🎞️ [Full tour](https://youtu.be/IQvWw5Pn8qg) (5:48, all five scenarios) ·
🗳️ [Devpost entry](https://devpost.com/software/system-stabilizer) ·
what the video shows and the credits: [docs/VIDEO.md](docs/VIDEO.md).

### 🏛️ Why "Satrap's Divan"

The codename and the video's original score, *Satrap's Divan (The Governor's Council)* by
Kourosh Maheri, describe the core idea: **local authority with structured multi-layer
oversight**. A satrap governed his province locally, so decisions never waited on a distant
capital: Stabilizer keeps control on the machine, with the local operator in command. In
engineering, a *governor* stops a machine from running away. A *divan* was a council of
specialists who checked each other's facts: here, seven isolated QNX processes coordinating
over message passing, so no single fault can take over the machine.

## 🔨 Build and test

```sh
# QNX target (requires QNX SDP 8.0)
source ~/qnx800/qnxsdp-env.sh
make                 # aarch64le -> build/aarch64le/
make ARCH=x86_64     # x86_64    -> build/x86_64/

# Host build and tests (no QNX needed)
make HOST=1          # -> build/host/
make test            # every scenario without and with Stabilizer, all commands, screen text, script timing
```

QNX binaries run on a QNX target (a QEMU or VMware VM, or hardware), not on the Linux host.

## 🖥️ Run on QNX

**Headless (QEMU):** runs the seven layer processes.

```sh
scripts/qnx-vm.sh run      # builds the VM image if needed, boots it, deploys and runs all 7 layers
scripts/qnx-vm.sh ssh      # shell on the VM (root@127.0.0.1:2222)
scripts/qnx-vm.sh stop
```

**Graphical (VMware Workstation):** the QNX display has a title bar and four parts.

| Top left: **MACHINE** | Top right: **STABILIZER** |
|---|---|
| All devices, or one machine with live part values | The seven layers, phase by phase, and the operator banner |
| **Bottom left: COMMAND LINE** | **Bottom right: EXPLANATION** |
| `/bin/sh` on a QNX pty as a real QNX user, with the `stabilizer` command | Incident, fault path, timeline, part details, comparison |

- `stabilizer-demo` (`src/gui/demo.c`) draws the views and serves commands over QNX message
  passing (`name_attach` / `MsgReceive` / `MsgReply`).
- `stabilizer` (`src/cli/stabilizer.c`) is the command-line client (`name_open` / `MsgSend`).
- `stabilizer-term` (`src/gui/terminal.c`) is the terminal; `-r SCRIPT` types a presenter
  script by itself (`scripts/demo/*.txt`).

```sh
# one-time: SDP package "Screen Board Support VMware (vmwgfx)"
~/qnx/qnxsoftwarecenter/qnxsoftwarecenter_clt -destination ~/qnx800 \
  -installPackage com.qnx.qnx800.target.screen.board.vmwgfx   # add -myqnx.user/-myqnx.password if needed

scripts/qnx-gui.sh run          # builds image if needed, opens VMware, starts the demo
scripts/qnx-gui.sh video --boot # reboot QNX, then the tour: the command line starts full screen,
                                # loads title + notice from /data/stabilizer, then shows the views
scripts/qnx-gui.sh video train  # one scenario: aircraft, train, car, drone, space
scripts/qnx-gui.sh record --boot   # same as video, and records the QNX display to an MP4 in
                                # ../stabilizer-media/raw (VMware VNC on 127.0.0.1, GStreamer, ffmpeg)
scripts/qnx-gui.sh resources 768M 1   # shrink the VM (RAM, vCPUs); default 1G 2
scripts/qnx-gui.sh stress       # 7 layers + 5 scenarios at once, measured on QNX
scripts/host-showcase.sh        # host capacity vs VM allocation, build, tests, 7 layers locally
scripts/qnx-gui.sh stop
```

QEMU can't be used for the GUI: QNX's vmwgfx driver rejects QEMU's `vmware-svga` (probe error
-89). The VM user's random password is written outside the repository (mode 600).

### ⌨️ Commands

```sh
stabilizer list                 # devices and state
stabilizer start train without  # baseline: same fault, Stabilizer bypassed -> FAILED
stabilizer start train          # inject the fault; layers respond -> STABILIZED (or: start all)
stabilizer compare train        # WITHOUT vs WITH table (no device: all five)
stabilizer status train         # layers + live part values
stabilizer confirm train        # operator presence + confirmation, local console only
stabilizer filter car           # show one device;  stabilizer global  for all
stabilizer incidents drone      # real incidents analyzed (see docs/INCIDENTS.md)
stabilizer monitor              # live QNX system data and loaded Stabilizer modules
stabilizer arch                 # where Stabilizer runs in QNX: microkernel, services, layers, libraries
stabilizer boot                 # QNX boot sequence from real process start times (kernel -> services -> Stabilizer)
stabilizer title                # load the title bar from /data/stabilizer/title.txt
stabilizer show                 # leave the full-screen command line, show all views
stabilizer load                 # start the 7 layer programs as resident QNX processes
stabilizer run train            # player: the command line types monitor, load, start, zoom...
stabilizer zoom machine         # fullscreen: machine | stabilizer | explanation | terminal | off
stabilizer notice               # fullscreen trade secret + disclaimer, 15 s (video opening)
stabilizer reset all
```

Mouse: the buttons GLOBAL / AIR / TRAIN / CAR / DRONE / SPACE / INCIDENTS / CORE / RUN; click a
view's header for full screen, a part for its details, or the machine for an overview. The
texts shown on QNX (title bar, trade-secret and disclaimer pages) live in [content/](content/)
and are loaded from `/data/stabilizer` at runtime.

## 🔐 Right to Repair (design goals)

- Presence-gated operator override (cryptographic key and physical co-location). Today: a
  local-console `stabilizer confirm`; no key or presence check yet.
- No remote control possible. Today: a design goal, not yet enforced (the demo VM runs `sshd`).
- Local-only decision making.

## 🏛️ Intellectual property

Stabilizer is © 2026 Kourosh Maheri. The code in this repository is open source under the
[MIT License](LICENSE); copies must keep the copyright notice. Using it with QNX software also
requires a licence for that software from BlackBerry (QNX).

The deeper levels are proprietary and not part of this repository: scheduling, IPC, latency
budgets, drivers, partitions, additional scenarios, training data and more, including the
lower-level integration of the incident lessons. **Available upon cooperation with QNX:** they
can be provided to QNX or to selected stakeholders under agreement / NDA.

## ⚠️ Disclaimer and trademarks

Stabilizer is an independent project by Kourosh Maheri, not affiliated with, sponsored or
endorsed by BlackBerry Limited or QNX. QNX OS 8.0 and QNX SDP 8.0 are © BlackBerry Limited; QNX
is a division of BlackBerry Limited, and QNX, BlackBerry and related marks are trademarks of
BlackBerry Limited, used here only to identify the platform. The demo data is simulated and
Stabilizer is not a certified safety product. Full text: [NOTICE](NOTICE). The terminal font is
the public-domain X11 misc-fixed 9x15.

## 📄 License

[MIT](LICENSE), © 2026 Kourosh Maheri. Trademarks and disclaimer: [NOTICE](NOTICE).

## 👤 Author

**Kourosh Maheri**, Foresight Researcher and Senior System Architect ·
[github.com/MaheriNet](https://github.com/MaheriNet) · [maheri.net](https://maheri.net) ·
[YouTube: Maheri Network](https://www.youtube.com/@MaheriNetwork)
