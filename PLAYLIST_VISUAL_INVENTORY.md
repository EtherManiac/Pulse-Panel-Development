# Pulse Panel Revival | Playlist visual inventory

Updated December 22, 2026 · `feature/next-update` · `full_system`

**Playlist is now App 1.** App 2 is the dedicated Equalizer. Playlist has **33 backgrounds and 15 button overlays**. The standalone App 3 events and the power-on sequence are separate.

The 31 catalogue visuals share one renderer. Legacy Bar Mix and Equalizer
use separate renderers. Liquid Chamber, Beat Reactor, Dual Currents and
Equalizer respond to the shared live analysis. The test set is empty.
Pressing **u** leaves the current visual and its timer intact.

## Recent branch history

- **Current branch** — `feature/next-update` and `feature/boot-polish` both point to `af60d3d`. There are no commits unique to the new branch. The only pre-existing untracked file was `AUDIO_TRACKING_TOOLS.txt`.
- **Latest inherited change** — Compared with `guitar-dev` at `9e5c614`, Playlist moved first and Equalizer second. Both autoplay. Playlist gained the Equalizer, randomized palettes and continuous shared audio analysis. The dedicated Equalizer gained a 350 ms pause retraction.
- **Boot** — Pulse Ignition uses `9009.mp3`, followed by 300 ms of darkness and silence, then a 700 ms visual fade over normal Playlist playback. It runs once per power-up or reset.
- **Earlier changes since local main** — The branch also carries dual-input audio tracking and the expanded Event Mode collection, including Pinball and Ripple. Those events do not appear in Playlist's overlay pool.

## Backgrounds

Numbers identify the original preview entries. The last two entries use separate renderers. Most catalogue patterns start with a randomized FastLED hue from 90 to 209, favoring green through cyan, blue and violet. Offsets and dedicated palettes extend that range.

| Background | Appearance, movement and color |
|---|---|
| 21 Double Helix | Two intertwined sine strands twist past dim rungs. Contrasting hues alternate in brightness. |
| 22 Gyroscope | A rotating clock hand, short counterweight, bright hub and 12 dim ticks in related hues. |
| 23 Warp Tunnel | Four nested rectangles expand and brighten toward the edges, each a slightly different hue. |
| 24 Bouncing Orb | One soft, single-hue ball bounces vertically, drifts sideways and changes size. |
| 25 Rotating Pinwheel | Three broad blades rotate around a dark hub. Hue shifts and brightness falls toward the tips. |
| 26 Ocean Wave | Five overlapping swells travel sideways. Deep blue faces curl into turquoise with pale foam. |
| 28 Elastic Space Grid | Nine differently colored horizontal strands flex in traveling waves, strongest near the middle. |
| 05 Breathing | Full-height bars pulse in one hue on a roughly 3 s cycle. Mirrored pairs follow offset phases. |
| 06 Color Flow | A saturated rainbow drifts vertically with a slight hue offset between bars. |
| 07 Comet Trails | Two staggered heads climb each bar in related hues. Fourteen-pixel streaks taper in brightness. |
| 08 Radiating Sunrise | A bright central band expands and contracts vertically. Outer bars lag and the edges soften. |
| 09 Scanner | A tilted, single-hue strip with a bright center sweeps up and down every 2.2 s. |
| 10 Twinkle | Scattered points in nearby hues brighten quickly and fade in place over 900 ms. |
| 11 Fire / Energy | Flickering heat rises from a blue-white base through yellow, orange and dark red, with drifting sparks. |
| 13 Bar Wave | Brightness rolls across full-height bars, each a slightly different hue. |
| 15 Falling Blocks | Short colored blocks drop independently with varying speeds, lengths and dimmer tails. |
| 16 Negative Space | Moving black gaps climb through a single-color field at different speeds and offsets. |
| 17 Orbit | Two contrasting light packets with fading tails chase along the five bars in sequence. |
| 19 Interference Lattice | Opposing sine waves generate shifting bands of brightness and hue across the surface. |
| 20 Mosaic Morph | Fifty stationary six-LED tiles blend together in time between individually chosen color pairs. |
| Aurora Borealis | Three curling curtains of dark green, deep blue and pink with luminous hems. |
| Liquid Chamber | Bass lifts a sloshing surface over submerged bubbles. Each appearance picks a different one of six palettes. |
| Beat Reactor | Color-cycling rings expand from the center on estimated whole beats. |
| Dual Currents | Warm A0 and cool A2 streams sweep in opposite directions once per estimated beat. |
| Iridescent Liquid | Warped, multicolor interference bands with pale highlights and dark grooves. |
| Chemical Reaction | Scalloped gold fronts spread from alternating sites, turning green into violet before it recovers. |
| Shifting Dunes | Gold and peach ridges drift over deep violet troughs. |
| Bioluminescent Growth | Green stems grow from a root bed, opening pink and lime blossoms over six seconds. |
| Crystal Growth | Stepped colored facets grow and retreat from alternating heights over six seconds. |
| Atmospheric Storm | Pink and purple clouds part around light shafts above diagonal rain. |
| Spectral Refraction | Two white beams split into a spectrum and recombine, reversing every six seconds. |
| Legacy Bar Mix | Random solids and five-LED stripes, or climbing dots with short tails. Bars periodically change or swap styles. |
| Equalizer | Five bottom-up amplitude bars vary in height over a fixed vertical gradient. Eight palettes rotate randomly on entry and on song changes while visible. |

## Selection and transitions

- The opening draw at boot excludes Equalizer. Later draws include it.
- On entry, all weights start at 1. Every **18 seconds** the current visual is excluded, the chosen weight resets to 1 and skipped weights rise by 1 to a maximum of 20. There is no guaranteed order or complete pass.
- Changes are direct cuts. Visual timing continues through pause, track changes and overlays. Changing the song resets audio learning. Changing the visual preserves it. Pattern-specific parameters such as direction, speed, phase and tile colors reroll on activation.
- Ocean Wave and Fire read the older `context.audio.level` field, populated by the standalone preview. In full-system Playlist it stays at zero. Both still animate independently.

## Event-button overlays

Every effect below uses the same trigger. A new debounced **Event** press selects one overlay, including while music is paused. Holding the button does not repeat. Presses during an effect or the following **150 ms** are ignored. Weighted selection excludes the last four effects and caps weights at 20. Music and the underlying visual keep running.

Each trigger shuffles three colors from Glacial, Celestial, Ember, Pearlescent, Aurora or Solar. Effects support different combinations of solid, highlighted, symmetric and gradient treatments. The two names containing “White” can render in color.

| Effect | Time | Visible action |
|---|---:|---|
| White Curtain Wipe | 1.10 s | A broad 30-row curtain travels upward and clears the panel. |
| Blackout Shock | 0.90 s | Blackout, brief color pulse, then a stepped reveal from below. |
| Color Takeover | 1.35 s | Solid color fills upward, holds, then uncovers the base from below. |
| Closing Shutter | 1.20 s | Top and bottom close toward the center, hold and reopen. |
| Contrast Inversion | 0.95 s | A wipe maps dark live pixels to color and bright pixels to black. |
| White Scan Beam | 1.10 s | A narrow rising beam carries a trailing accent. |
| Center-Out Flood | 1.40 s | A central disk expands to fill the panel, holds and contracts. |
| Color Slam | 1.45 s | A fast highlight fill blends to a solid field, then retreats downward. |
| Bar Lockdown | 1.45 s | Locks the center bar, then three, then all five. Releases inward. |
| Monochrome Freeze | 1.90 s | Captures the base in stepped grayscale or one tint, holds and wipes away. |
| Impact Cross | 1.00 s | A central cross extends vertically and sideways, then retracts. |
| Spotlight Sweep | 1.35 s | A circular spot crosses diagonally from lower left to upper right. |
| Guillotine | 1.15 s | A tilted blade rises, leaving black behind before a bottom-up reveal. |
| Energy Clamp | 1.50 s | Two bright bands squeeze a dark gap into a shrinking central stripe. |
| Power Surge | 1.50 s | Rising pulses branch from the center into adjacent and outer bars. |

## Rendering and tuning

| Source | Available controls and utilities |
|---|---|
| [Playlist](src/apps/runtime_apps.h) and [selection](src/apps/runtime_apps.cpp) | Rotation duration, maximum weight, visual dispatch and overlay trigger. |
| [Panel](src/led/led_panel.cpp) and [LED config](include/config/led_config.h) | Five bars of 60 LEDs, bottom row 0, alternating wiring, brightness 40/255. Pixel writes, fills, maximum-channel blending and overlay composition. Claimed pixels replace the base, including black. |
| [Catalogue](src/apps/pattern_preview/new_music_patterns.cpp) | HSV conversion, weighted spatial points, bar ranges, path indexing, random values and particle state. Most speeds and sizes are local constants. Fire tuning includes cooling, flicker and sparks. |
| [Additional Playlist visuals](src/apps/pattern_preview/playlist_visuals.cpp) | Per-visual color and motion settings, whole-beat timing, liquid palettes and six-second growth cycles. |
| [Overlays](src/patterns/overlay_event_pattern.cpp) and [settings](src/patterns/overlay_event_pattern.h) | Row, bar and disk masks, color blending, palette weights, durations, history and cooldown. |
| [Audio fields](include/types/audio_state.h) and [tuning](include/config/eq_blend_config.h) | Check `context.audio.music` and its `valid` flag. A0 bass and A2 wideband supply 20 ms levels, mix, onsets, BPM, confidence and eight subdivisions per beat. BPM 0 means unlocked. Subdivisions do not identify downbeats. |

## Memory implications

The full_system build uses **14,740 bytes of static RAM**. The [linker map](.pio/build/full_system/firmware.map) shows an **8,552-byte gap** between the reserved heap and stack. Runtime heap and stack peaks were not measured.

The 31 catalogue entries share the same 300-byte state array and 24 particle slots. Each background has one selection weight. Flash use is **207,700 of 245,760 application bytes**, leaving **38,060 bytes**.

Both full_system and pattern_preview compiled. A host simulation exercised 1,000 rotations with all 33 backgrounds and no immediate repeats. Physical panel verification remains outstanding.
