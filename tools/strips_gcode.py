#!/usr/bin/env python3
"""G-code for the probe calibration strips, straight from the
OrcaSlicer printer, filament and process profiles.

Every line runs along the strip, the outline too. Width = lines x line width and thickness =
the layers, both exact, so the strip matches the bend formula without a slicer's gaps, seams
or crosswise skin. Both strips of the material (6 and 9 mm belt) go on one plate.

    python tools/strips_gcode.py --printer "Creality K1C 0.4" --filament "Fiberlogy ASA" \
        --process "0.20mm Standard @Creality K1C - Speed" -o asa.gcode

From the profiles:
  printer   nozzle (nozzle_diameter, or the size in its name or its parent's), bed size,
            start/end G-code, retraction, z hop
  filament  temperatures, flow ratio, fan, max volumetric speed, filament diameter
  process   layer heights, solid-infill line width, speeds, accelerations

Orca keeps only your changes in a user profile; the rest comes from its packed system
profiles, which this script can't read. Missing values fall back to the defaults below and
the header and console list which ones were used. Pressure advance is left to the firmware.
"""

import argparse
import json
import math
import os
import re
import sys
from pathlib import Path

# Bend model, three-point bend over the probe: F = kb * E * w * t^3 (N, MPa, mm).
SPAN, DEFL = 80.0, 2.5                       # probe outer bearings, nose deflection
KB = 4 * DEFL / SPAN**3
F_TARGET = {"6": 0.1248 * 8.4, "9": 0.1248 * 12.5}   # N at the probe, GT2 6 / 9 mm targets
STRIP_L = 120.0
STRIP_GAP = 15.0

# Per material: E (MPa, printed with every line along the strip), thickness per belt size,
# and fallbacks for the profile. PLA 2750 is the Bambu PLA Basic TDS bending modulus X-Y
# (printed 100%, ISO 178), the anchor; ASA and PETG were measured with strips against it.
MATERIALS = {
    "PLA":  {"E": 2750, "t": {"6": 1.4, "9": 1.4}, "nozzle": 215, "bed": 60,  "fan": 100, "fan_off_layers": 1, "density": 1.24},
    "ASA":  {"E": 2080, "t": {"6": 1.6, "9": 1.6}, "nozzle": 260, "bed": 100, "fan": 15,  "fan_off_layers": 3, "density": 1.07},
    "PETG": {"E": 2200, "t": {"6": 1.6, "9": 1.8}, "nozzle": 240, "bed": 75,  "fan": 40,  "fan_off_layers": 2, "density": 1.27},
}
PRINTER_DEFAULTS = {"bed": (300.0, 300.0), "retract": 0.5, "retract_speed": 35.0, "z_hop": 0.4, "end": "PRINT_END"}
PROCESS_DEFAULTS = {"speed": 100.0, "speed0": 30.0, "travel": 200.0, "accel": 3000.0, "accel0": 1000.0}


def orca_user_dir(arg):
    if arg:
        return Path(arg)
    root = Path(os.path.expandvars(r"%APPDATA%")) / "OrcaSlicer" / "user"
    ids = [p for p in root.iterdir() if p.is_dir() and p.name != "default"] if root.is_dir() else []
    if len(ids) != 1:
        sys.exit(f"can't pick the Orca user folder under {root}; give --orca-dir")
    return ids[0]


def load_profile(folder, name):
    """User profile merged over the user profiles it inherits from; stops at a system one.
    Looks in the folder and its subfolders (Orca keeps some under base/)."""
    files = {p.stem: p for p in folder.rglob("*.json")}
    chain, n = [], name
    while n:
        if n not in files:
            if not chain:
                sys.exit(f"no profile '{name}' in {folder}")
            break
        d = json.loads(files[n].read_text(encoding="utf-8"))
        chain.append(d)
        n = d.get("inherits")
    merged = {}
    for d in reversed(chain):
        merged.update(d)
    return merged


def first(v):
    return v[0] if isinstance(v, list) else v


class Reader:
    """Reads numbers from one profile and notes the defaults it falls back to."""

    def __init__(self, profile, used):
        self.p, self.used = profile, used

    def has(self, key):
        return key in self.p and first(self.p[key]) not in (None, "", "nil")

    def get(self, key, default, label=None, of=None):
        """A number; 'N%' is a percentage of `of`. Missing: default (noted unless label is None)."""
        if self.has(key):
            v = str(first(self.p[key])).strip()
            if v.endswith("%"):
                return float(v[:-1]) / 100 * of
            return float(v)
        if label:
            self.used.append(f"{label}={default}")
        return default


def material_of(fil, forced):
    if forced:
        return forced.upper()
    for src in (first(fil.get("filament_type", "")), fil.get("name", ""), fil.get("inherits", "")):
        s = str(src).upper()
        for m in ("PETG", "ASA", "PLA"):
            if m in s:
                return m
    sys.exit("can't tell the material from the profile; give --material PLA|PETG|ASA")


def nozzle_of(printer):
    """nozzle_diameter if the profile has it, else the size in its name or its parent's
    ("Voron Trident 300 0.4 nozzle", "Creality K1C 0.6")."""
    if printer.get("nozzle_diameter"):
        return float(first(printer["nozzle_diameter"])), "profile"
    for src in (printer.get("name", ""), printer.get("inherits", "")):
        hit = re.search(r"(?<![\d.])(0\.[1-9]\d?|1\.[02])(?:\s*mm)?(?:\s*nozzle)?\s*$", str(src))
        if hit:
            return float(hit.group(1)), f"name '{src}'"
    sys.exit("can't find the nozzle size in the printer profile; give --nozzle")


def bed_size(printer):
    area = printer.get("printable_area")
    if not area:
        return None
    pts = [tuple(float(c) for c in p.split("x")) for p in area]
    return max(p[0] for p in pts), max(p[1] for p in pts)


def fill_placeholders(gcode, values):
    def sub(m):
        key = m.group(1)
        base = re.sub(r"\[.*\]$", "", key)
        if base in values:
            return str(values[base])
        sys.exit(f"start/end G-code uses {key}, which this script doesn't fill; add it to `values`")
    gcode = re.sub(r"\{([a-z_]+(?:\[[a-z_0-9]+\])?)\}", sub, gcode)   # {name} / {name[0]}
    return re.sub(r"\[([a-z_]+)\]", sub, gcode)                       # [name], the older form


def layer_heights(t, h0, h):
    """First layer h0, the rest even and as close to h as whole layers allow, summing to t."""
    n = max(1, round((t - h0) / h))
    return [h0] + [(t - h0) / n] * n


def line_fit(w, n, h):
    """Line width and pitch so n lines' outer edges land exactly on w (Slic3r line model:
    pitch = width - h*(1 - pi/4))."""
    k = h * (1 - math.pi / 4)
    lw = (w + (n - 1) * k) / n
    return lw, lw - k


class Writer:
    def __init__(self, e_per_mm3, retract, retract_speed, z_hop, travel):
        self.out, self.e_mm3 = [], e_per_mm3
        self.retract, self.retract_f, self.z_hop, self.travel_f = retract, retract_speed * 60, z_hop, travel * 60
        self.x = self.y = self.z = 0.0
        self.retracted = False
        self.filament_mm = 0.0

    def g(self, s):
        self.out.append(s)

    def travel(self, x, y, z=None):
        if not self.retracted:
            self.g(f"G1 E{-self.retract:.3f} F{self.retract_f:.0f}")
            self.retracted = True
        zz = self.z if z is None else z
        self.g(f"G1 Z{zz + self.z_hop:.3f} F1200")
        self.g(f"G1 X{x:.3f} Y{y:.3f} F{self.travel_f:.0f}")
        self.g(f"G1 Z{zz:.3f} F1200")
        self.x, self.y, self.z = x, y, zz

    def extrude(self, x, y, area, speed):
        if self.retracted:
            self.g(f"G1 E{self.retract:.3f} F{self.retract_f:.0f}")
            self.retracted = False
        e = math.hypot(x - self.x, y - self.y) * area * self.e_mm3
        self.filament_mm += e
        self.g(f"G1 X{x:.3f} Y{y:.3f} E{e:.5f} F{speed * 60:.0f}")
        self.x, self.y = x, y


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--printer", required=True, help="Orca printer profile name (gives the nozzle)")
    ap.add_argument("--filament", required=True, help="Orca filament profile name")
    ap.add_argument("--process", required=True, help="Orca process profile name (layers, line width, speeds)")
    ap.add_argument("--nozzle", type=float, help="nozzle mm, if the printer profile doesn't say")
    ap.add_argument("--material", help="PLA, PETG or ASA, if the filament profile doesn't say")
    ap.add_argument("--modulus", type=float, help="the spool's bending modulus, MPa (TDS ISO 178 X-Y); sizes the strips")
    ap.add_argument("--temp", type=float, help="nozzle C for every layer, e.g. the TDS test print's")
    ap.add_argument("--bed", type=float, help="bed C, e.g. the TDS test print's")
    ap.add_argument("--sizes", default="6,9", help="belt sizes to print: 6, 9 or 6,9")
    ap.add_argument("--orca-dir", help="Orca user profile folder (the one with filament/, machine/, process/)")
    ap.add_argument("-o", "--out", help="output file (default: strips-<filament>.gcode)")
    a = ap.parse_args()

    udir = orca_user_dir(a.orca_dir)
    prn_p = load_profile(udir / "machine", a.printer)
    fil_p = load_profile(udir / "filament", a.filament)
    pro_p = load_profile(udir / "process", a.process)
    mat = material_of(fil_p, a.material)
    m = dict(MATERIALS[mat])
    if a.modulus:
        m["E"] = a.modulus
    used = []
    prn, fil, pro = Reader(prn_p, used), Reader(fil_p, used), Reader(pro_p, used)

    # Printer
    noz_d, noz_src = (a.nozzle, "--nozzle") if a.nozzle else nozzle_of(prn_p)
    bed_w, bed_d = bed_size(prn_p) or PRINTER_DEFAULTS["bed"]
    if not bed_size(prn_p):
        used.append(f"bed_size={bed_w:.0f}x{bed_d:.0f}")
    retract_speed = prn.get("retraction_speed", PRINTER_DEFAULTS["retract_speed"], "retract_speed")
    z_hop = prn.get("z_hop", PRINTER_DEFAULTS["z_hop"], "z_hop")

    # Filament
    nozzle = fil.get("nozzle_temperature", m["nozzle"], "nozzle")
    nozzle0 = fil.get("nozzle_temperature_initial_layer", nozzle, "nozzle0" if not fil.has("nozzle_temperature") else None)
    bed = fil.get("textured_plate_temp", None) or fil.get("hot_plate_temp", m["bed"], "bed")
    if a.temp:
        nozzle = nozzle0 = a.temp
        used[:] = [u for u in used if not u.startswith("nozzle")]
    if a.bed:
        bed = a.bed
        used[:] = [u for u in used if not u.startswith("bed=")]
    flow = fil.get("filament_flow_ratio", 1.0, "flow")
    dia = fil.get("filament_diameter", 1.75, "filament_diameter")
    fan = fil.get("fan_max_speed", m["fan"], "fan")
    fan_off = int(fil.get("close_fan_the_first_x_layers", m["fan_off_layers"], "fan_off_layers"))
    mvs = fil.get("filament_max_volumetric_speed", None)
    retract = fil.get("filament_retraction_length", None) or prn.get("retraction_length", PRINTER_DEFAULTS["retract"], "retract")

    # Process
    h = pro.get("layer_height", 0.2 if noz_d >= 0.4 else 0.1, "layer_height")
    h0 = pro.get("initial_layer_print_height", h, "initial_layer_height")
    line_w = pro.get("internal_solid_infill_line_width", None, None, of=noz_d) \
        or pro.get("line_width", 1.125 * noz_d, "line_width", of=noz_d)
    speed = pro.get("internal_solid_infill_speed", PROCESS_DEFAULTS["speed"], "solid_infill_speed")
    speed0 = pro.get("initial_layer_infill_speed", None) or pro.get("initial_layer_speed", PROCESS_DEFAULTS["speed0"], "first_layer_speed")
    travel = pro.get("travel_speed", PROCESS_DEFAULTS["travel"], "travel_speed")
    accel = pro.get("default_acceleration", PROCESS_DEFAULTS["accel"], "acceleration")
    accel = pro.get("internal_solid_infill_acceleration", accel, None, of=accel)
    accel0 = pro.get("initial_layer_acceleration", PROCESS_DEFAULTS["accel0"], "first_layer_acceleration", of=accel)
    if h > noz_d * 0.75 or h0 > noz_d * 0.8:
        sys.exit(f"layer {h}/{h0} mm is too thick for a {noz_d} mm nozzle")

    start = first(prn_p.get("machine_start_gcode")) or ""
    end = first(prn_p.get("machine_end_gcode")) or ""
    if not end:
        # The end macro pairs with the start one: START_PRINT (Creality K1) / PRINT_START (Voron).
        end = "END_PRINT" if "START_PRINT" in start else PRINTER_DEFAULTS["end"]
        used.append(f"end_gcode={end}")

    # Strips: one line count per strip (from the profile's line width), each layer's
    # width and pitch fitted to its height so the edges stay on w.
    strips = []
    for s in [x.strip() for x in a.sizes.split(",") if x.strip()]:
        t = m["t"][s]
        w = F_TARGET[s] / (KB * m["E"] * t**3)
        n = max(2, round(w / line_w))
        hs = layer_heights(t, h0, h)
        strips.append({"name": f"{mat.lower()}_{s}mm", "size": s, "t": t, "w": w, "n": n, "hs": hs})
    layers = max(len(s["hs"]) for s in strips)

    def capped(v, lw, hh):
        """Speed limited by the filament's max volumetric speed."""
        return min(v, mvs / (lw * hh)) if mvs else v

    values = {"total_layer_count": layers,
              "bed_temperature_initial_layer_single": int(bed), "bed_temperature": int(bed),
              "first_layer_temperature": int(nozzle0), "nozzle_temperature_initial_layer": int(nozzle0),
              "temperature": int(nozzle), "nozzle_temperature": int(nozzle)}
    start, end = fill_placeholders(start, values), fill_placeholders(end, values)

    wr = Writer(flow / (math.pi * dia**2 / 4), retract, retract_speed, z_hop, travel)
    x0 = (bed_w - STRIP_L) / 2
    y = (bed_d - (sum(s["w"] for s in strips) + STRIP_GAP * (len(strips) - 1))) / 2
    for s in strips:
        s["y0"] = y
        y += s["w"] + STRIP_GAP

    hdr = [f"; HX2 probe calibration strips: {', '.join(s['name'] for s in strips)}",
           f"; printer: {prn_p.get('name', a.printer)}, nozzle {noz_d} mm (from {noz_src})",
           f"; filament: {fil_p.get('name', a.filament)} ({mat}), {nozzle0:.0f}/{nozzle:.0f} C, bed {bed:.0f} C, "
           f"flow {flow}, fan {fan:.0f}% from layer {fan_off + 1}, max {mvs or '-'} mm3/s",
           f"; process: {pro_p.get('name', a.process)}, layers {h0}/{h} mm, line {line_w:.3f} mm, "
           f"speed {speed0:.0f}/{speed:.0f} mm/s, travel {travel:.0f}, accel {accel0:.0f}/{accel:.0f}",
           f"; defaults used (not in the profiles): {', '.join(used) or 'none'}",
           f"; bend model: F = {KB:.4e} * E * w * t^3, E assumed {m['E']} MPa"]
    for s in strips:
        lw, _ = line_fit(s["w"], s["n"], s["hs"][-1])
        hdr.append(f"; {s['name']}: {STRIP_L:.0f} x {s['w']:.3f} x {s['t']:.2f} mm, {s['n']} lines (~{lw:.3f}), "
                   f"{len(s['hs'])} layers ({s['hs'][0]:.3f} + {s['hs'][-1]:.3f}), target F {F_TARGET[s['size']]:.3f} N")
    wr.g("\n".join(hdr))
    # Klipper objects, as Orca writes them: before the start macro, so an adaptive bed mesh
    # (KAMP / Creality's) probes only the strips' area, and each strip can be cancelled.
    for s in strips:
        xa, xb, ya, yb = x0, x0 + STRIP_L, s["y0"], s["y0"] + s["w"]
        wr.g(f"EXCLUDE_OBJECT_DEFINE NAME={s['name']} CENTER={(xa + xb) / 2:.3f},{(ya + yb) / 2:.3f} "
             f"POLYGON=[[{xa:.3f},{ya:.3f}],[{xb:.3f},{ya:.3f}],[{xb:.3f},{yb:.3f}],[{xa:.3f},{yb:.3f}]]")
    wr.g("G21\nG90\nM83")
    wr.g(start)
    wr.g("G90\nM83\nG92 E0")

    # Prime line along the front edge.
    wr.g(f"M204 S{accel0:.0f}")
    pw = 1.5 * line_w
    wr.travel(x0, 5.0, h0)
    wr.extrude(x0 + STRIP_L, 5.0, (pw - h0) * h0 + math.pi * h0**2 / 4, capped(speed0, pw, h0))

    for li in range(layers):
        wr.g(f";LAYER:{li}")
        if li == 1:
            wr.g(f"M204 S{accel:.0f}")
        if li == fan_off:
            wr.g(f"M106 S{round(fan / 100 * 255)}")
        for s in strips:
            if li >= len(s["hs"]):
                continue
            hh = s["hs"][li]
            z = sum(s["hs"][:li + 1])
            lw, sp = line_fit(s["w"], s["n"], hh)
            v = capped(speed0 if li == 0 else speed, sp, hh)
            area = sp * hh
            wr.g(f"EXCLUDE_OBJECT_START NAME={s['name']}")
            wr.g(f"; {s['name']} layer {li + 1}/{len(s['hs'])}, h {hh:.3f}, line {lw:.3f}, {v:.0f} mm/s")
            ys = [s["y0"] + lw / 2 + i * sp for i in range(s["n"])]
            if li % 2:
                ys.reverse()          # alternate the start side each layer
            xa, xb = (x0 + lw / 2, x0 + STRIP_L - lw / 2)
            if li % 2:
                xa, xb = xb, xa
            wr.travel(xa, ys[0], z)
            for i, yy in enumerate(ys):
                if i:
                    wr.extrude(wr.x, yy, area, v)   # short link across the (unloaded) end
                wr.extrude(xb if wr.x == xa else xa, yy, area, v)
            wr.g(f"EXCLUDE_OBJECT_END NAME={s['name']}")
    wr.g("M107")
    wr.g(end)

    grams = wr.filament_mm * math.pi * dia**2 / 4 / 1000 * m["density"]
    wr.out.insert(1, f"; filament used: {wr.filament_mm / 1000:.3f} m, ~{grams:.1f} g")
    out = Path(a.out or f"strips-{re.sub(r'[^A-Za-z0-9]+', '-', a.filament).strip('-')}.gcode")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(wr.out) + "\n", encoding="utf-8")
    print(f"{out}: {', '.join(s['name'] for s in strips)}; {wr.filament_mm / 1000:.2f} m; "
          f"speed {speed0:.0f}/{speed:.0f} mm/s; defaults used: {', '.join(used) or 'none'}")


if __name__ == "__main__":
    main()
