# Incident analysis

Stabilizer's scenarios are based on public safety incidents in which a sensor, software,
link or control failure, or a missing automatic safeguard, played a role. **20 incidents
across 5 domains** were analyzed. Each one is mapped to a failure class and to the Stabilizer
layers that address that class.

The facts below come from official investigation reports or reputable outlets. Wording
follows the official findings, and many of these reports also cite human, organizational or
design factors. This list does not claim that Stabilizer would have prevented any of these
accidents. It shows the classes of failure that Stabilizer is designed to handle.

One incident per domain is re-enacted as the demo scenario for that machine (simulated
values): Lion Air 610 (aircraft), Santiago de Compostela (train), Uber ATG Tempe (car), Hong
Kong drone show (drone) and Mars Pathfinder (space). `stabilizer incidents <domain>` marks it
`[scenario]`.

> **Trade secret.** *How* Stabilizer integrates these lessons at the lower level is
> proprietary, © Kourosh Maheri, and is **not** part of this repository: scheduling, IPC,
> latency budgets, drivers, partitions, additional scenarios, training data and more. **Available upon cooperation
> with QNX:** it can be provided to QNX or to selected stakeholders under agreement / NDA.

## Failure classes → Stabilizer layers

| Failure class | Layers |
|---|---|
| Sensor fault | Observation, Calibration, Prevention |
| Single point of failure | Observation, Prevention, Decision |
| Software defect | Observation, Prevention, Verification |
| Link / GNSS loss | Observation, Prediction, Decision |
| No automatic protection | Prediction, Decision, Actuation |
| Data / unit mismatch | Calibration, Verification |
| Timing / priority | Observation, Prevention, Actuation |
| Remote access | Prevention, Decision |
| Propulsion loss | Prediction, Prevention, Actuation |

## Aircraft

| Year | Incident | What failed | Key numbers | Class | Source |
|---|---|---|---|---|---|
| 2008 | Qantas 72 (A330), near Learmonth, Australia | ADIRU data spikes; flight control primary computer software design limitation commanded pitch-down | At least 110 of 303 passengers injured, 12 seriously | Software defect | [ATSB AO-2008-070](https://www.atsb.gov.au/investigations/ao-2008-070) |
| 2009 | Air France 447 (A330), Atlantic | Pitot probes likely obstructed by ice crystals; inconsistent airspeeds, autopilot disconnected | 228 killed | Sensor fault | [BEA final report](https://bea.aero/fileadmin/documents/docspa/2009/f-cp090601.en/pdf/f-cp090601.en.pdf) |
| 2018 | Lion Air 610 (737 MAX 8), Java Sea | AoA sensor with 21° bias; MCAS repeated nose-down trim | 189 killed | Sensor fault | [KNKT record](https://dev.knkt.go.id/investigasi/penerbangan/b005fa0a-3b36-4b44-ab9c-e2c01872ee5f) |
| 2019 | Ethiopian 302 (737 MAX 8), near Bishoftu | Erroneous AoA data; repetitive uncommanded MCAS nose-down inputs | 157 killed | Single point of failure | [EAIB final report (via BEA)](https://bea.aero/fileadmin/user_upload/ET_302__B737-8MAX_ACCIDENT_FINAL_REPORT.pdf) |

## Train

| Year | Incident | What failed | Key numbers | Class | Source |
|---|---|---|---|---|---|
| 2013 | Santiago de Compostela (Angrois), Spain | 179 km/h into an 80 km/h curve; no automatic braking | 80 dead, 152 injured | No automatic protection | [CIAF final report](https://www.transportes.gob.es/recursos_mfom/pdf/0ADE7F17-84BB-4CBD-9451-C750EDE06170/125127/IF240713200514CIAF.pdf) |
| 2015 | Amtrak 188, Philadelphia, USA | 106 mph into a 50 mph curve; no positive train control | 8 killed, 185 taken to hospital | No automatic protection | [NTSB RAR-16/02](https://www.ntsb.gov/investigations/pages/DCA15MR010.aspx) |
| 2017 | Amtrak 501, DuPont, USA | Entered a 30 mph curve at 78 mph; PTC not in place | 3 killed, 65 injured, over $25.8M damage | No automatic protection | [NTSB RAR-19/01](https://www.ntsb.gov/investigations/pages/rrd18mr001.aspx) |
| 2023 | Balasore, Odisha, India | Signalling circuit error: green signal while route set to loop line | 295 dead (official), over 1,000 injured | Data mismatch | [Rajya Sabha answer citing CRS](https://www.sansad.in/getFile/annex/260/AU270.pdf?source=pqars), [BBC](https://www.bbc.com/news/world-asia-india-65807252) |

## Car

| Year | Incident | What failed | Key numbers | Class | Source |
|---|---|---|---|---|---|
| 2015 | Jeep / FCA Uconnect remote exploit, USA | Radio software vulnerability allowed remote access to vehicle networks | 1,416,903 vehicles recalled | Remote access | [NHTSA 15V461](https://api.nhtsa.gov/recalls/campaignNumber?campaignNumber=15V461) |
| 2016 | Tesla Autopilot, Williston, USA | System did not detect the crossing truck; no automatic emergency braking or warning | Driver killed at 74 mph | Sensor fault | [NTSB HAR-17/02](https://www.ntsb.gov/investigations/AccidentReports/Reports/HAR1702.pdf) |
| 2018 | Uber ATG test vehicle, Tempe, USA | Pedestrian never classified correctly; emergency braking disabled by design | Detected 5.6 s before impact; pedestrian killed | Software defect | [NTSB HWY18MH010](https://www.ntsb.gov/investigations/Pages/HWY18MH010.aspx) |
| 2023 | Cruise robotaxi, San Francisco, USA | Collision misclassified; vehicle pulled over, dragging the pedestrian about 20 ft | 950 vehicles recalled; $1.5M penalty (crash reporting) | Software defect | [NHTSA recall 23E-086](https://static.nhtsa.gov/odi/rcl/2023/RMISC-23E086-4326.pdf), [NHTSA consent order](https://www.nhtsa.gov/press-releases/consent-order-cruise-crash-reporting) |

## Drone (UAS)

| Year | Incident | What failed | Key numbers | Class | Source |
|---|---|---|---|---|---|
| 2006 | CBP Predator B, Nogales, USA | Control console lockup; switchover left fuel at cutoff, engine lost power | Crashed ~100 yd from a house; 9 lockups in 3 months | Single point of failure | [NTSB CHI06MA121](https://data.ntsb.gov/carol-repgen/api/Aviation/ReportMain/GenerateFinalReport/63577/pdf) |
| 2018 | Hong Kong drone show, Victoria Harbour | GPS signals interfered with by external parties | Over 40 of ~100 drones fell; ~HK$1M damage | Link / GNSS loss | [Inside GNSS](https://insidegnss.com/criminal-investigation-underway-in-gps-jamming-incident-that-crashed-drones-caused-hk1m-in-damage/) |
| 2018 | Gatwick Airport, UK | Drone sightings near the runway; airport closed repeatedly | ~1,000 flights affected, ~140,000 passengers | No automatic protection | [Reuters via Euronews](https://www.euronews.com/2018/12/23/police-arrest-man-and-woman-over-gatwick-drone-disruption) |
| 2024 | Orlando drone show, USA | Show misaligned; geofence margin not updated; drones collided and fell | 1 child seriously injured | Software defect | [NTSB DCA25LA065](https://data.ntsb.gov/carol-repgen/api/Aviation/ReportMain/GenerateFactualReport/199458/pdf) (factual) |

### Ballpark: how often drones are a problem

- **FAA (USA):** "The FAA receives more than 100 such reports near airports each month."
  These are sighting reports from pilots, citizens and law enforcement, not collisions.
  [Source](https://www.faa.gov/uas/resources/public_records/uas_sightings_report)
- **UK Airprox Board, 2024:** 90 of 298 assessed Airprox involved "UA/Other" (drones,
  balloons, kites, unknown objects). Drone reports were up 7% on 2023. The peak was 139
  in 2018. [Blue Book 40](https://www.airproxboard.org.uk/media/abjbuczf/bluebook40.pdf)

## Space

| Year | Incident | What failed | Key numbers | Class | Source |
|---|---|---|---|---|---|
| 1996 | Ariane 5 Flight 501, Kourou | Specification and design errors in inertial reference software; guidance and attitude lost | Launcher lost ~37 s after ignition | Software defect | [ESA Inquiry Board](https://www.esa.int/media-advisories/news-media/media/media-advisories/n-33-1996-ariane-501-presentation-of-inquiry-board-report) |
| 1997 | Mars Pathfinder | Priority inversion (mutex without priority inheritance) on the RTOS caused system resets | Fixed by an in-flight software upload | Timing / priority | [G. Reeves, JPL](https://web.archive.org/web/2015/http://research.microsoft.com/en-us/um/people/mbj/mars_pathfinder/authoritative_account.html) |
| 1999 | Mars Climate Orbiter | Ground software produced thruster impulse in lbf·s instead of N·s | Error factor 4.45; spacecraft lost | Data mismatch | [NASA MIB report](https://discovery.larc.nasa.gov/discovery/PDF_FILES/MCO_report_2.pdf) |
| 2016 | Schiaparelli (ExoMars) | IMU saturation; ~165° attitude error led to early parachute release | Thrusters fired 3 s instead of 30 s; lander lost | Sensor fault | [ESA investigation](https://www.esa.int/Science_Exploration/Human_and_Robotic_Exploration/Exploration/ExoMars/Schiaparelli_landing_investigation_completed) |

The same data is in [`src/gui/incidents.h`](../src/gui/incidents.h). On the QNX demo, run
`stabilizer incidents [domain]` or press **INCIDENTS** to see it.
