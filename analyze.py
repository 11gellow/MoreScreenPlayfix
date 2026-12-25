"""Compare window coordinates across display changes. No Windows API required."""
import csv
import sys
from collections import defaultdict
from pathlib import Path


def rows(folder, name):
    with (folder / (name + ".csv")).open(encoding="utf-8-sig", newline="") as f:
        yield from csv.DictReader(f)


def pair(row, a="x", b="y"):
    return int(row[a]), int(row[b])


def delta(new, old):
    return tuple(a - b for a, b in zip(new, old))


def signature(displays):
    return sorted((k, d["x"], d["y"], d["w"], d["h"], d["dpi"], d["primary"])
                  for k, d in displays.items())


def classify(first, samples, target, shift):
    if not samples or samples[-1] is None:
        return "unavailable"
    last = samples[-1]
    if last["state"] != first["state"]:
        return "state-change"
    if last["monitor"] != first["monitor"]:
        return "changed-screen"
    if pair(last, "w", "h") != pair(first, "w", "h"):
        return "resized"
    if target["w"] != first["screen_w"] or target["h"] != first["screen_h"] or target["dpi"] != first["dpi"]:
        return "mode-change"
    if pair(last, "rel_x", "rel_y") == pair(first, "rel_x", "rel_y"):
        if any(s and (s["monitor"] != first["monitor"] or
                      pair(s, "rel_x", "rel_y") != pair(first, "rel_x", "rel_y")) for s in samples):
            return "recovered"
        return "followed" if shift != (0, 0) else "stable"
    if pair(last) == pair(first):
        return "old-coordinates"
    return "relative-drift"


def analyze(folder):
    layouts, windows = defaultdict(dict), defaultdict(dict)
    for d in rows(folder, "displays"):
        layouts[d["layout"]][d["monitor"]] = d
    for w in rows(folder, "windows"):
        if w.get("rel_y") is not None:
            windows[w["frame"]][w["pid"], w["hwnd"]] = w
    frames = [f for f in rows(folder, "frames") if f.get("scan_ms") and
              len(windows[f["frame"]]) == int(f["windows"])]
    changes = [n for n in range(1, len(frames)) if
               signature(layouts[frames[n-1]["layout"]]) != signature(layouts[frames[n]["layout"]])]
    for n, end in zip(changes, changes[1:] + [len(frames)]):
        before, after = frames[n-1], frames[n]
        old, new = layouts[before["layout"]], layouts[after["layout"]]
        # Ignore long idle periods where the user might reposition windows.
        segment = [f for f in frames[n:end] if int(f["ms"]) - int(after["ms"]) <= 4000]
        for key, w in windows[before["frame"]].items():
            if w["state"] == "min":
                continue
            mon = w["monitor"]
            entry = dict(time=after["local"], app=w["app"], hwnd=w["hwnd"], monitor=mon,
                         before_frame=before["frame"], last_frame=segment[-1]["frame"],
                         observed_ms=int(segment[-1]["ms"]) - int(after["ms"]))
            if mon not in new or mon not in old:
                yield dict(entry, result="screen-missing")
                continue
            first = dict(w, screen_w=old[mon]["w"], screen_h=old[mon]["h"], dpi=old[mon]["dpi"])
            shift = delta(pair(new[mon]), pair(old[mon]))
            samples = [windows[f["frame"]].get(key) for f in segment]
            samples = [s if s and s["state"] != "min" else None for s in samples]
            result = classify(first, samples, new[mon], shift)
            entry.update(result=result, screen_dx=shift[0], screen_dy=shift[1])
            # Project onto the original monitor even if the window crossed a boundary.
            moves = [(int(f["ms"]) - int(after["ms"]), delta(pair(s), pair(w)))
                     for f, s in zip(segment, samples) if s]
            if moves:
                errors = [(ms, delta(move, shift)) for ms, move in moves]
                peak = max(errors, key=lambda e: max(map(abs, e[1])))
                entry.update(peak_ms=peak[0], peak_dx=peak[1][0], peak_dy=peak[1][1])
                if samples[-1]:
                    entry.update(window_dx=moves[-1][1][0], window_dy=moves[-1][1][1],
                                 relative_dx=errors[-1][1][0], relative_dy=errors[-1][1][1])
            yield entry


if __name__ == "__main__":
    root = Path(__file__).resolve().parent
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else max(
        (p.parent for p in (root / "logs").glob("*/frames.csv")), default=None)
    if folder is None:
        sys.exit("No sessions found.")
    data = list(analyze(folder))
    keys = "time app hwnd monitor result screen_dx screen_dy window_dx window_dy relative_dx relative_dy peak_ms peak_dx peak_dy before_frame last_frame observed_ms".split()
    with (folder / "report.csv").open("w", encoding="utf-8-sig", newline="") as f:
        writer = csv.DictWriter(f, keys)
        writer.writeheader()
        writer.writerows(data)
    for row in data:
        if row["result"] not in {"stable", "mode-change"}:
            print(row["time"], row["app"], row["result"], row.get("relative_dx"), row.get("relative_dy"))
    print(len(data), "observations in", folder / "report.csv")
