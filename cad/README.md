# cad/

Probe models, made in [SolidCraft](https://github.com/tangency-labs/solidcraft) 0.42.0.
Use that version or newer: older versions refuse files saved by newer ones.

![HX2 probe v1, assembled](../docs/img/hx2-probe-v1.png)
![HX2 probe v1, lids off: ESP32-S3 in the right bay, HX711 over the OLED in the left bay](../docs/img/hx2-probe-v1-open.png)

| File | What |
|---|---|
| `hx2-probe.sc` | Parametric source: frame, nose, cell plug, lids, OLED spacers, axle spacers, load cell, bearings, HX711, OLED and ESP32-S3 |
| `export/hx2-probe-v1.step` | The probe as a STEP assembly, for any CAD (without the bearings) |
| `export/hx2-probe-v1-frame.stl` | Print: frame |
| `export/hx2-probe-v1-nose.stl` | Print: nose sleeve, reaching to the frame front, with a 0.3 mm crown that fixes the load point on the cell. Print it first to test the fit on the cell |
| `export/hx2-probe-v1-cell-plug.stl` | Print: cell plug. Fills the cell slot under the cell's fixed end; the two cell screws go through it |
| `export/hx2-probe-v1-lid-l.stl`, `-lid-r.stl` | Print: lids over the left (OLED + HX711) and right (ESP32-S3) bays |
| `export/hx2-probe-v1-oled-spacer-l.stl`, `-r.stl` | Print one of each: spacers between the OLED's back and the HX711 (the left one is 8 mm wide, the right one 4 mm) |
| `export/hx2-probe-v1-spacer.stl` | Print ×2: 15 mm axle tube for 3× 625ZZ. Or cut 15 mm lengths of 5 × 3.2 mm brass or steel tube (better) |

The bearings in the model are drawn from datasheet dimensions (the `625ZZ` component, which follows
`brg_r` and `brg_w`), not from a vendor file. The 0.91" OLED (component `oled091`) and the
ESP32-S3 SuperMini (`esp32s3_supermini`) are our own replicas, modelled from measured parts, one coloured
body per part: boards, holes, castellations, pads, chip, buttons, antenna, USB-C, glass, panel and SMD
parts (no silkscreen lettering).
They are placed by the `oled_*` and `mini_*` parameters. Vendor STEP models (usually GrabCAD, personal use only)
go in `cad/parts/`, which git ignores: import them locally for a fit check, but don't save them into
the `.sc` that gets committed.

## Probe v1

```
 side view, belt runs along X (into the page)
 ┌──roof, 2× M3 heat-set inserts──┐
 │  ╲_rib_╱  post rib, R2 root     │  rib underside = seat on the cell top
 │   ▼post ▼post                   │  posts locate in the cell's Ø5.35 counterbores
 │ ┌─cell (flipped)─────────────────┐
 │ └─cell plug─┐      [══nose══════]┘  sleeve on the thin end; crest pushes the belt down by d
 │ bays: lids on top,    ═══belt═══
 │ OLED window below  ◯ 625ZZ ×3      bearings on M3 axles in U-pockets, bumps on both walls
 └─────────────┘───────────────┘
```

- **Fixed geometry, no moving parts.** The bearings sit on our side of the belt, and the nose on the far side
  (between the belts). Every height is measured from the cell's thin-end underside (z 0), so `d` follows from
  `z_post = z_n + probe_d − belt_t − brg_r`, with the nose crest at `z_n = −nose_h`.
- **Cell seat.** The flat underside of the post rib sits on the cell's top face (z = `cell_top`). The printed
  cell plug fills the slot under the cell's fixed end (`cell_fix`, 16 mm), and two M3×20 button heads from below,
  through the plug, pull the cell up against the rib, so the model and the printed part agree on the cell's height.
  The plug stays `gauge_c` clear of the flexing part of the cell.
  The Ø5.32 post tips only locate the cell: they go `post_in` (3 mm) into its counterbores and stop about
  0.6 mm short of the floor.
- **Belt entry.** The belt slides in along −Y over the low front wall. The rounded front of the nose
  (fillet R = `probe_d + 0.3`) pushes the belt down by `d`.
- **Electronics.** Two bays either side of the cell slot, open at the top under printed lids. Everything sits
  inside the probe; the only cable is USB-C.
  - **Left bay:** the 0.91" OLED lies glass down in a pocket in the bay floor and shows through a window in the
    underside (`oled_skin`, 1 mm of floor around the window). Two printed spacers on its back carry the HX711,
    which sits on the pocket walls; the left lid presses it down and an M3×12 through the lid stem clamps it by
    its back hole. The cell wires reach the HX711 through the wire passages in the slot wall.
  - **Right bay:** the ESP32-S3 SuperMini, its USB-C in a hole in the end wall (with a recess for the plug's
    overmould). The board drops in behind the wall and slides into the hole; a pin on the right lid fills the
    space behind it, so it can't slide back.
  - The OLED and HX711 sit against the left outer wall and the ESP32 against the right one, so a wider frame
    (larger `probe_s`) only widens the bays.
- **Far side of the belt (between the belts):** nose crest to flange top is 7.65 mm, plus countersunk heads
  of about 0.4 mm, so about 8.1 mm in total. **Our side:** the frame is 23 mm deep and 104 mm wide.

## Bearings

Each post takes **3× 625ZZ** (5×16×5) on a 15 mm tube: a 15 mm stack, wider than a 9 mm belt, bridging
several GT2 teeth. 625ZZ is a common size (3D-printer and skate shops); the v1 probes were built and
tested with it. The bearings are parametric (`brg_r`, `brg_w`, `brg_n`): pockets, bosses, channel, frame
size and tube length follow them, and the belt-side geometry (`d`, the nose) doesn't change. Other sizes
are untested.

## Print

- **Material:** PETG or ASA, not PLA (PLA creeps under steady load).
- **Frame:** back face (−Y) on the bed. The axle holes, slot, bearing pockets, USB-C hole and screw pilots then
  print vertically, and the posts and rib become short horizontal stubs.
  - The wire passages are `wire_h` (4 mm) bridges. The bay ends bridge further: use slow bridging.
  - The floor window under the channel is split by ribs, so it bridges at most about 14 mm.
- **Nose:** flange on the bed. The cavity inside bridges 9 mm.
- **Cell plug, lids, OLED spacers:** flat face on the bed.
- **Fit test first:** print the nose and try it on your cell. If it is too tight or too loose, change `sleeve_c`
  (0.15 mm per side fits on the v1 probes).

## Assembly

1. Press 2× M3 heat-set inserts (M3×4, Ø4 hole, 4.6 mm deep) into the roof from the top. The extra 0.6 mm
   takes the plastic the insert pushes down. With the old 3 mm holes the insert bottomed out and the melt
   closed the screw hole.
2. **Cell:** insert it from below at 30–45°, thin end first, with the nose off. Swing it level and push it up
   until its top sits on the rib. Put the cell plug under its fixed end and fix both with 2× M3×20 button head
   from below, through the plug (the heads sit in the plug's counterbores).
3. **Nose:** slide the sleeve onto the thin end until its cap touches the cell tip. Fix it with
   2× M3×6 countersunk (DIN 7991).
4. **Bearings:** for each post, slide 3× 625ZZ onto a tube and set the stack in
   its pocket. Drive an M3×25 countersunk screw in from the front.
5. **Wiring:** cut the wires to length in place. Cell to HX711 J1 through the wire passage; HX711 DOUT/SCK to
   GPIO4/5, OLED SDA/SCL to GPIO7/6, 3V3 and GND to both ([hardware/README.md](../hardware/README.md)).
6. **OLED:** glass down into the pocket in the left bay floor, flex cable at the outer end. Lay the two spacers
   on its back: the 8 mm one at the outer end, the 4 mm one at the inner end.
7. **HX711:** on the spacers and the pocket walls, mounting holes towards the cell slot. Close the left lid: M3×12 button head
   through the lid stem and the board's back hole into its post, and M3×8 in the outer front corner.
8. **ESP32-S3:** drop it into the right bay behind the end wall and slide it until the USB-C sits in the hole.
   Close the right lid (its pin locks the board): 2× M3×8 button head.

## Parameters (all in the `.sc` file)

| Parameter | Value | What |
|---|---|---|
| `probe_s` | 80 | bearing spacing `s` |
| `probe_d` | 2.5 | belt deflection `d` |
| `belt_t`, `belt_w` | 1.4, 9 | belt |
| `brg_r`, `brg_w`, `brg_n` | 8, 5, 3 | post bearings: radius, width, count per post (625ZZ) |
| `nose_h` | 3 | nose crest below the cell |
| `brg_bump`, `bump_d` | 1, 6 | inner-race bumps |
| `post_d`, `post_bot` | 5.32, 0.65 | cell posts (test print came out 0.05 small: 5.15 → 5.10, wobbled in the Ø5.35 counterbore) |
| `spacer_od`, `spacer_id` | 5.06, 3.0 | axle tube, length `brg_n × brg_w` (15 mm). The v1 probes were printed with these values |
| `rib_w`, `rib_h`, `rib_r` | 5.6, 1.9, 2 | post rib (cell seat) and its root fillet |
| `post_in` | 3 | cell post depth into the cell's counterbores |
| `cell_fix`, `gauge_c` | 16, 1.5 | cell plug: length under the cell's fixed end, clearance under the flexing part |
| `ins_d`, `ins_l` | 4, 4.6 | heat-set insert hole: M3×4 insert plus 0.6 mm for displaced plastic (3 mm was too short) |
| `m3_clr`, `m3_pilot`, `m3_csk` | 3.2, 2.5, 1.4 | screw holes |
| `sleeve_t`, `sleeve_c`, `flange_t`, `nose_cap`, `nose_r` | 1.2, 0.15, 1, 1.5, 1.4 | nose sleeve |
| `crown_h` | 0.3 | nose crown: the crest drops 0.3 mm towards the ends of the bearing stack, so the belt loads the cell at one point |
| `bay_wall`, `bay_end`, `bay_roof`, `win_rib` | 3, 6, 3, 3 | bays and floor window |
| `pcb_l`, `pcb_w`, `pcb_hs`, `pcb_hdx` | 33.5, 20.5, 15, 4.2 | HX711 board (spacing measured, the rest read off a photo) |
| `oled_l`, `oled_w`, `oled_skin`, `oled_gt`, `oled_gc`, `oled_wall` | 38.2, 12, 1, 1.5, 0.4, 1.2 | OLED board, floor under the glass, glass pocket depth and clearance, pocket wall |
| `osp_w`, `osp_wr` | 8, 4 | OLED spacers, left and right |
| `mini_l`, `mini_w`, `mini_fit` | 23.45, 18.04, 0.55 | ESP32-S3 SuperMini board, and the extra the lock pin needed for a tight fit |
| `usb_rw`, `usb_rh`, `usb_pw`, `usb_ph`, `usb_pd` | 9.3, 3.7, 12.6, 6.8, 1.5 | USB-C hole, and the recess for the plug's overmould |
| `lid_t`, `lid_reb`, `lid_c` | 1.6, 1, 0.15 | lids: thickness, rebate into the bay walls, clearance |

Derived values (`z_n`, `z_post`, `y_brg`, `ch_y0`/`ch_y1`, `brick_top`/`brick_bot`, `floor_z`, `boss_top`,
`pocket_bot`, `half_w`, `win_inset`, `so_y`, `nose_hw`, `oled_x`, `hx_x`, `hx_z`, `mini_x`, `mini_z`,
`side_top`, `crown_R`) follow from these.

**Checked:** rebuilds with no errors for `probe_s` 76–100, `probe_d` 2–3 and `nose_h` 3–4. Below `nose_h` 3,
two bay fillets (Fillet4, Fillet11) lose their edges.

## Open items

- Measure the real belt path on the target printer: free straight span (≥ 100 mm), room on the far side
  of the belt (≈ 8.1 mm), and room on our side (24 mm). See [docs/risks.md §2](../docs/risks.md).
- Overload stop for the cell's thin end
- A grip
- Short-span (`probe_s` 60) variant: below 76 the model is untested
