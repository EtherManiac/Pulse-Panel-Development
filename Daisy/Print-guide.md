# Daisy candle holders

[Open the three concepts in Onshape](https://cad.onshape.com/documents/4481434f18e65ff9e5f35c8d/w/26c6e570d1fee55e0857462c/e/116c6a926c7d6d4b3ae61ed1) · [Edit the shared FeatureScript](https://cad.onshape.com/documents/4481434f18e65ff9e5f35c8d/w/26c6e570d1fee55e0857462c/e/0b10992c6af0b87f51647520)

![Three holders, A through C](Oblique.png)

**Start with B, Modern Fluted.** It used the least material and sliced fastest in the comparison. Print one disk and test it in the first body before printing the other two. Each assembled stand has two physical pieces.

| Design | Maximum width × depth × height, mm | Sampled minimum radial wall | Body estimate |
|---|---|---|---|
| A · Daisy Meadow | 111.97 × 109.54 × 20 | 5.02 mm | 41.7 g · 62 min |
| B · Modern Fluted | 107.50 × 107.50 × 20 | 7.57 mm | 40.3 g · 59 min |
| C · Geometric Honeycomb | 106.20 × 106.20 × 20 | 7.81 mm | 41.3 g · 77 min |

A has 14 soft scallops, a flared base and 14 pairs of recessed leaves. B has 32 rounded flutes, 2.1 mm deep, with a continuous rim and a recessed foot. C has two staggered rows of 40 softened hexagonal pockets with sloping ceilings. The bodies sit 140 mm apart in CAD. See [top](Top.png), [bottom](Bottom.png), [side](Side.png) and [isometric](Isometric.png) views.

## Print the disk

The disk is already decorative-face-down in the files. The Onshape view shows it assembled face-up. Keep the disk at 100% scale.

1. Open **Daisy_Disk.3mf** as a project, or select **Disk_Tan.stl**, **Disk_White.stl** and **Disk_Yellow.stl** together for one import. Choose one object with multiple parts. Use only one of these workflows.
2. Confirm one disk with exactly three child parts in Objects. Assign the filaments below. Keep the white shells together. Move and rotate the entire disk as one object.
3. Select your actual printer, plate and filament profiles. The unsliced project uses a Bambu Lab A1 with a 0.4 mm nozzle and Bambu PLA Basic for comparison. Re-slice for your hardware. Use a 0.20 mm first layer and 0.20 mm subsequent layers. Check the preview after any profile changes.
4. Confirm three colors on layers 1–3 and tan alone on layers 4–16. This check applies to the object itself. Allow space for the prime tower.

| Child | Test slot | Geometry | Filament |
|---|---|---|---|
| Disk_Tan | 1 | Background, border and 2.6 mm backing | Sandy tan #D2B48C |
| Disk_White | 2 | All 12 petals in one part | Porcelain white #FAF9F6 |
| Disk_Yellow | 3 | 18 mm center | Golden yellow #F4C430 |

![First four layers from Bambu Studio toolpaths](Toolpaths.svg)

The toolpath plot shows object extrusions from the verification slice at a uniform line width. It excludes travel, flushing and the prime tower. Bambu Studio estimated about 16.3 g total for the disk job including purges, five changes and 33 minutes. Estimates vary with profiles.

## Print and fit the body

Print only the selected body STL on a separate plate in sandy tan, upright on the flat bottom. The comparison slices used 0.20 mm layers with supports disabled. Inspect the first print around the leaves, the flute ends and the lower edge. Let both pieces cool. Press the disk in evenly, flower up. Push it out through the centered 11 mm hole.

Measure the widest part of the glass near the base before printing. The default jar diameter is 76.2 mm and the radial jar clearance is 5 mm. In Onshape, change **#jarDiameter** first. All three seats and disks follow it. Re-export both the body and the disk colors after changing the diameter. The included files reflect the initial dimensions.

- The 86.2 mm bore surrounds an 85.8 mm disk. Each side has 0.20 mm nominal clearance. The disk has a 0.45 mm insertion chamfer, an 82.6 mm flower and a 1.6 mm tan border.
- The flat floor is at 3.2 mm. The 3.2 mm disk seats flush across its top at 6.4 mm. The remaining rim stands 13.6 mm above the disk. Four rounded contacts project 0.30 mm and taper out by the disk top. Local radial interference is 0.10 mm.
- Test insertion by hand and invert the empty holder over a soft surface. If the disk binds only at the contacts, decrease **#fitInterference** by 0.05 mm. If it falls out, increase it by 0.05 mm. Reprint the body for that change. If it binds all around, check first-layer spread and calibration, then increase **#diskRadialClearance** by 0.05 mm and re-export both pieces. The rib projection follows that clearance.

## Verification

**Onshape** regenerated all 17 variables and four modeling features. All 12 named parts have the intended appearances. Each white closed composite contains 12 solids belonging to its own disk. CAD collision checks between inlays and the tan disk returned contact only. The recessed inlays are cut with the retained solids. Ray measurements confirmed identical openings, holes and rib profiles on A, B and C. Wall figures are radial samples through the rim and sidewall, not a global thickness analysis.

**Meshes** came from Onshape at 0.008 mm chord tolerance and 0.075 radian angular tolerance. All disk files use B, with the same flip and translation. Shared pocket boundaries were matched during tessellation. All six STLs passed closed-edge checks, with one shell per body, one tan backing, 12 white shells and one yellow center.

**Bambu Studio** sliced each body separately into 100 layers without support material. The disk project reopened with one object and three child parts. The sliced G-code confirmed white extrusion in all 12 petal positions and yellow at the center on each of the first three layers, followed by 13 tan-only layers. The command-line slice and toolpath data were checked. The desktop preview was not inspected interactively.

**Physical testing remains open.** Confirm insertion force, retention, flatness, overhang finish and fit with your jar. Use this as a decorative stand for an **unlit** glass candle jar only. Live-flame use has no thermal validation. Any heated use would require independent thermal evaluation and suitable heat-resistant support.

