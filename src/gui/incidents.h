/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/*
 * Public incidents analysed for Stabilizer, grouped by domain (same order as the demo devices).
 * Facts come from official investigation reports or reputable outlets; see docs/INCIDENTS.md
 * for sources. How Stabilizer integrates these lessons at the lower level is not part of this
 * repository.
 *
 * Included by demo.c after the L_* layer bits are defined.
 */
#ifndef STABILIZER_INCIDENTS_H
#define STABILIZER_INCIDENTS_H

typedef enum {
    FC_SENSOR, FC_SPOF, FC_SOFTWARE, FC_LINK, FC_OVERSPEED, FC_UNITS, FC_TIMING, FC_CYBER, FC_PROPULSION,
    FC_COUNT
} failure_class_t;

/* Failure class -> Stabilizer layers that address it (high level only). */
static const struct { const char *label; int layers; } FAILURE_CLASS[FC_COUNT] = {
    [FC_SENSOR]     = { "SENSOR FAULT",      L_OBS | L_CAL | L_PREV },
    [FC_SPOF]       = { "SINGLE POINT",      L_OBS | L_PREV | L_DEC },
    [FC_SOFTWARE]   = { "SOFTWARE DEFECT",   L_OBS | L_PREV | L_VER },
    [FC_LINK]       = { "LINK / GNSS LOSS",  L_OBS | L_PRED | L_DEC },
    [FC_OVERSPEED]  = { "NO AUTO PROTECT",   L_PRED | L_DEC | L_ACT },
    [FC_UNITS]      = { "DATA MISMATCH",     L_CAL | L_VER },
    [FC_TIMING]     = { "TIMING / PRIORITY", L_OBS | L_PREV | L_ACT },
    [FC_CYBER]      = { "REMOTE ACCESS",     L_PREV | L_DEC },
    [FC_PROPULSION] = { "PROPULSION LOSS",   L_PRED | L_PREV | L_ACT },
};

typedef struct {
    int domain;             /* 0 aircraft, 1 train, 2 car, 3 drone, 4 space */
    int year;
    const char *name;       /* <= 30 chars */
    const char *what;       /* what failed, <= 66 chars */
    const char *figure;     /* key number, <= 66 chars */
    failure_class_t cls;
} incident_t;

static const incident_t INCIDENTS[] = {
    /* aircraft */
    { 0, 2008, "Qantas 72 (A330)", "ADIRU data spikes; flight computer software commanded pitch-down",
      "At least 110 of 303 passengers injured, 12 seriously", FC_SOFTWARE },
    { 0, 2009, "Air France 447 (A330)", "Pitot probes likely iced; unreliable airspeed, autopilot off",
      "228 killed (all aboard)", FC_SENSOR },
    { 0, 2018, "Lion Air 610 (737 MAX 8)", "AoA sensor with 21 deg bias; MCAS repeated nose-down trim",
      "189 killed (all aboard)", FC_SENSOR },
    { 0, 2019, "Ethiopian 302 (737 MAX 8)", "Erroneous AoA data; repeated uncommanded MCAS nose-down",
      "157 killed (all aboard)", FC_SPOF },
    /* train */
    { 1, 2013, "Santiago de Compostela (Spain)", "179 km/h into an 80 km/h curve; no automatic braking",
      "80 dead, 152 injured (CIAF)", FC_OVERSPEED },
    { 1, 2015, "Amtrak 188, Philadelphia", "106 mph into a 50 mph curve; no positive train control",
      "8 killed, 185 taken to hospital", FC_OVERSPEED },
    { 1, 2017, "Amtrak 501, DuPont", "Entered a 30 mph curve at 78 mph; PTC not in place",
      "3 killed, 65 injured, over $25.8M damage", FC_OVERSPEED },
    { 1, 2023, "Balasore, Odisha (India)", "Signalling circuit error: green signal, route set to loop line",
      "295 dead (official), over 1,000 injured", FC_UNITS },
    /* car */
    { 2, 2015, "Jeep Uconnect remote exploit", "Radio software flaw allowed remote access to vehicle networks",
      "1,416,903 vehicles recalled (NHTSA 15V461)", FC_CYBER },
    { 2, 2016, "Tesla Autopilot, Williston", "System did not detect crossing truck; no AEB or warning",
      "Driver killed at 74 mph (NTSB HAR-17/02)", FC_SENSOR },
    { 2, 2018, "Uber ATG test vehicle, Tempe", "Pedestrian never classified; emergency braking disabled by design",
      "Detected 5.6 s before impact; pedestrian killed", FC_SOFTWARE },
    { 2, 2023, "Cruise robotaxi, San Francisco", "Impact misclassified; car pulled over, dragging pedestrian ~20 ft",
      "950 vehicles recalled; $1.5M penalty (crash reporting)", FC_SOFTWARE },
    /* drone */
    { 3, 2006, "CBP Predator B, Nogales", "Console lockup; switchover cut fuel, engine lost power",
      "Crashed ~100 yd from a house; 9 lockups in 3 months", FC_SPOF },
    { 3, 2018, "Hong Kong drone show", "GPS signals interfered with by outside parties",
      "Over 40 of ~100 drones fell; ~HK$1M damage", FC_LINK },
    { 3, 2018, "Gatwick Airport, UK", "Drone sightings near runway; airport closed repeatedly",
      "~1,000 flights affected, ~140,000 passengers", FC_OVERSPEED },
    { 3, 2024, "Orlando drone show, Florida", "Show misaligned, geofence margin not updated; drones fell",
      "1 child seriously injured (NTSB DCA25LA065)", FC_SOFTWARE },
    /* space */
    { 4, 1996, "Ariane 5 Flight 501", "Inertial reference software error; guidance and attitude lost",
      "Launcher lost ~37 s after ignition", FC_SOFTWARE },
    { 4, 1997, "Mars Pathfinder", "Priority inversion on the RTOS caused repeated system resets",
      "Fixed by an in-flight software upload", FC_TIMING },
    { 4, 1999, "Mars Climate Orbiter", "Ground software used lbf*s instead of N*s for thruster impulse",
      "Error factor 4.45; spacecraft lost", FC_UNITS },
    { 4, 2016, "Schiaparelli (ExoMars)", "IMU saturation; ~165 deg attitude error, early chute release",
      "Thrusters fired 3 s instead of 30 s; lander lost", FC_SENSOR },
};
#define NINCIDENTS (int)(sizeof INCIDENTS / sizeof INCIDENTS[0])

/* Ballpark figures shown with the analysis (sourced in docs/INCIDENTS.md). */
static const char *const DRONE_BALLPARK[] = {
    "FAA: more than 100 drone sighting reports near airports per month",
    "UK Airprox Board 2024: 90 of 298 Airprox involved drones/other",
    "UK drone Airprox peak: 139 reports in 2018",
};

#endif
