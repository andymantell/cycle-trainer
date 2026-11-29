#!/usr/bin/env python3
"""Reads a FIT file written by the game with Garmin's FIT SDK
(pip install garmin-fit-sdk) and checks what it says: an independent
reading, so a wrong field number or size shows up here rather than on
Strava. The file is the one strava_upload_test writes when
FIT_SAMPLE_OUT is set: ten minutes at 210 W, 88 rpm, 7.5 m/s.

  FIT_SAMPLE_OUT=sample.fit build/strava_upload_test && python3 test/fit_decode.py sample.fit
"""
import sys

from garmin_fit_sdk import Decoder, Stream

stream = Stream.from_file(sys.argv[1])
decoder = Decoder(stream)
if not decoder.is_fit() or not decoder.check_integrity():
    sys.exit("not a FIT file, or its checksums are wrong")
# A fresh decoder for the read: the integrity check leaves the first one at the end of the file.
messages, errors = Decoder(Stream.from_file(sys.argv[1])).read()
if errors:
    sys.exit(f"the SDK reported errors: {errors}")

fails = []


def check(what, ok):
    if not ok:
        fails.append(what)


def near(a, b, tol=0.01):
    return a is not None and abs(a - b) <= tol


records = messages.get("record_mesgs", [])
check("600 records", len(records) == 600)
if records:
    r = records[10]
    check("record power", r.get("power") == 210)
    check("record cadence", r.get("cadence") == 88)
    check("record speed", near(r.get("speed", r.get("enhanced_speed")), 7.5))
    check("record distance", near(r.get("distance"), 75.0))
    check("record altitude", near(r.get("altitude", r.get("enhanced_altitude")), 1200.5, 0.2))
    gaps = {(b["timestamp"] - a["timestamp"]).total_seconds() for a, b in zip(records, records[1:])}
    check("a record a second", gaps == {1.0})

for kind in ("session_mesgs", "lap_mesgs"):
    ms = messages.get(kind, [])
    check(f"one of {kind}", len(ms) == 1)
    if not ms:
        continue
    m = ms[0]
    check(f"{kind} sport", m.get("sport") == "cycling" and m.get("sub_sport") == "indoor_cycling")
    check(f"{kind} time", near(m.get("total_elapsed_time"), 599) and near(m.get("total_timer_time"), 599))
    check(f"{kind} distance", near(m.get("total_distance"), 4492))
    check(f"{kind} ascent", m.get("total_ascent") == 30)
    check(f"{kind} power", m.get("avg_power") == 210 and m.get("max_power") == 230 and m.get("normalized_power") == 212)
    check(f"{kind} speed", near(m.get("avg_speed", m.get("enhanced_avg_speed")), 4492 / 599, 0.002)
          and near(m.get("max_speed", m.get("enhanced_max_speed")), 7.5))
    check(f"{kind} cadence", m.get("avg_cadence") == 88 and m.get("max_cadence") == 88)

check("file_id is an activity", messages.get("file_id_mesgs", [{}])[0].get("type") == "activity")
check("one activity message", len(messages.get("activity_mesgs", [])) == 1)
check("timer start and stop", len(messages.get("event_mesgs", [])) == 2)

if fails:
    sys.exit("FIT file is wrong: " + "; ".join(fails))
print("fit_decode: all good")
