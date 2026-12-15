# 🎬 Demo video

▶️ **YouTube (3 min):** https://youtu.be/V1QtQhUwodQ · 🎞️ **Full tour (5:48):** https://youtu.be/IQvWw5Pn8qg · 🗳️ **Devpost:** https://devpost.com/software/system-stabilizer
· 📺 **Channel:** https://www.youtube.com/@MaheriNetwork · 💻 **Code:** https://github.com/MaheriNet/stabilizer

The video shows Stabilizer running live on QNX OS 8.0 in a VMware virtual machine. Everything
on screen is the real QNX display, recorded straight from the VM (`scripts/qnx-gui.sh record
tour --boot`): the QNX boot, a real QNX user at the QNX command line, and the Stabilizer views
driven over QNX message passing. Scenario values are simulated.

## What the video shows

| Part | What you see |
|---|---|
| Intro | QNX boot, the QNX command line, the title and notices loaded from the QNX file system |
| Notice | Trade secret, then disclaimer and copyright (fades out) |
| System | Real QNX boot sequence, the seven layers loaded as QNX processes, where Stabilizer sits in QNX |
| Incidents | Twenty public incidents in five domains, with official sources |
| Five machines | Aircraft, train, car, drone, Mars lander: each before, during and after its incident |
| Without Stabilizer | The same five faults with Stabilizer bypassed: every machine fails |
| Close | Comparison of all five, without and with Stabilizer |

## Credits

- **Concept, design, code and scenarios:** Kourosh Maheri.
- **Original score:** "Satrap's Divan (The Governor's Council)" by Kourosh Maheri.
- **Voice-over and partial editing:** made with Antigravity (AI voice).
- **Platform:** QNX OS 8.0 and QNX SDP 8.0, © BlackBerry Limited (QNX is a division of
  BlackBerry Limited), used under licence.
- **Incident facts:** public investigation reports and reputable outlets, including NTSB, NHTSA,
  BEA, ATSB, KNKT, CIAF, ESA and NASA; see [INCIDENTS.md](INCIDENTS.md). The reports remain
  copyright of their owners.
- **Font:** X11 misc-fixed 9x15 (public domain).
- **Recording tools:** VMware Workstation, GStreamer and FFmpeg.
- **Captions:** English, on YouTube.

In memory of everyone who lost their lives in these accidents. Their presence stays with us in
every system we make safer.

Stabilizer is an independent project, not affiliated with, sponsored or endorsed by BlackBerry
Limited or QNX. © 2026 Kourosh Maheri. Code licensed under the MIT License.
