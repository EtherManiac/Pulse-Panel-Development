# App 1 Playlist • Untested visuals

December 22, 2026 · `feature/next-update` · Arduino Uno R4 WiFi · `full_system`

## Archived test batch

Eleven visuals from this batch now run in the [normal Playlist](PLAYLIST_VISUAL_INVENTORY.md).
The fifth prototype was retired. The former command numbers below are historical.
Pressing **u** reports an empty test set and keeps the current background running.
The standalone preview retains its original catalogue.

## Former selections and tuning

The [renderer functions](src/apps/pattern_preview/playlist_visuals.cpp)
use logical positions 0 at the bottom and 59 at the top. Heights below
are fractions of a bar unless given as percentages. The shared `cycleMs`
constant controls both growth animations and the prism pass.

| Former number | Visual | Main settings |
|---|---|---|
| 1 | Aurora Borealis | Dark green and deep blue hems with tinted highlights, plus pink. Phase rates 0.85, 0.93, 1.01 rad/s. |
| 2 | Liquid Chamber | Six coordinated palettes. Each appearance selects a different palette. Waterline and bubbles retain their motion. |
| 3 | Beat Reactor | One ring per estimated beat. Each ring retains its launch intensity. Speed 1.48 units/s, six fixed colors. |
| 4 | Dual Currents | One opposed sweep per estimated beat. A0 and A2 strengths are captured at launch. Motion eases to rest over 85% of the period. |
| 6 | Iridescent Liquid | Seven-color repeating ramp. Warp amplitudes 0.28 and 0.17. Grooves dim by up to 66%. |
| 7 | Chemical Reaction | Two live fronts, four seed positions. New seed every 2.8 s. Propagation 0.26 units/s. |
| 8 | Shifting Dunes | 2.95 ridges per height. Drift 0.105 cycles/s. Crest centered at phase 0.67. |
| 9 | Bioluminescent Growth | 6 s cycle. Rise 55%, retreat 30%. Three flowers per stem with shading under the petals. |
| 10 | Crystal Growth | 6 s cycle. Origin alternates between 20% and 79%. Facet spacing 4.7%. |
| 11 | Atmospheric Storm | Cloud base 69%. Three shafts. Rain descends at 0.70 and 0.91 heights/s. No lightning. |
| 12 | Spectral Refraction | 6 s passes. Two beams, seven spectral colors, easing at direction changes. |

The [catalogue](src/apps/pattern_preview/new_music_patterns.h) appends the
test IDs in command order. [Playlist](src/apps/runtime_apps.cpp) keeps
the manual selection separate from its weighted draw. Rendering uses the
existing panel, FastLED sine lookup, short color ramps and approximate
falloff curves. The renderers allocate no heap, frame buffers or ADC buffers.

Liquid Chamber, Beat Reactor and Dual Currents read the
existing valid playback analysis. A0 represents bass. A2 is wideband.
The meter clears stale data after 200 ms. Beat Reactor and Dual Currents
anchor to a bass onset, or a wideband onset when bass is below 10%.
With a tempo lock they schedule full 60–180 BPM intervals and ignore
subdivision triggers. Without a lock, they require distinct accents at
least 400 ms apart and at least 90% of the estimated interval apart.
Silence and pause stop new launches.

## Historical full_system builds

Values in bytes. The baseline was built from the working tree before this
task. Cumulative measurements include the integration step, each renderer
in order, and final input handling, timing and color refinements.

| Build | Static RAM | Flash used | RAM linker gap | App flash left |
|---|---:|---:|---:|---:|
| Baseline | 14700 | 196332 | 8592 | 49428 |
| Integration | 14700 | 197212 | 8592 | 48548 |
| Aurora Borealis | 14700 | 198444 | 8592 | 47316 |
| Liquid Chamber | 14700 | 199388 | 8592 | 46372 |
| Beat Reactor | 14716 | 200708 | 8576 | 45052 |
| Dual Currents | 14716 | 201268 | 8576 | 44492 |
| Retired prototype | 14716 | 201508 | 8576 | 44252 |
| Iridescent Liquid | 14716 | 202124 | 8576 | 43636 |
| Chemical Reaction | 14716 | 203476 | 8576 | 42284 |
| Shifting Dunes | 14716 | 204068 | 8576 | 41692 |
| Bioluminescent Growth | 14716 | 205004 | 8576 | 40756 |
| Crystal Growth | 14716 | 205684 | 8576 | 40076 |
| Atmospheric Storm | 14716 | 207108 | 8576 | 38652 |
| Spectral Refraction | 14716 | 207924 | 8576 | 37836 |
| Original integration | 14716 | 208028 | 8576 | 37732 |
| Whole-beat timing and palette tuning | 14732 | 208772 | 8560 | 36988 |

Net change from baseline was **+32 bytes of static RAM** and **+12,440 bytes of flash**.
The linker places application flash at 0x4000 with 245,760 bytes available.
Final application headroom is **36,988 bytes**. The RAM linker gap is
0x20007B00 minus 0x20003990 minus the 8,192-byte heap reservation.
The 1,024-byte stack and 256-byte vector table have separate reservations.
This gap is a link-time measurement. Runtime stack usage has not been measured.

## Verification

- PlatformIO built `full_system` at every step and `pattern_preview` after integration.
- A temporary C++ host harness exercised the firmware parser, Playlist selection
  and new renderers with simulated panel, audio, transport and overlay services.
  It checked all 12 selections, split digits, queued lines, empty lines, invalid
  and overlong input, repeat selection, entry and exit, and transition guards.
- Each renderer ran for 641 frames at 40 ms intervals, past the normal rotation
  deadline. Checks covered all five bars, coordinate bounds, changing output
  and stable selection. Four frame samples per visual were inspected.
- Simulated checks included track advance, pause/resume, overlay trigger,
  absent analysis, grid timing, held onsets, and 200 normal rotations covering
  all 22 backgrounds without immediate repeats.
- Additional host checks used eight simulated subdivisions per beat at 60,
  90, 120, 150 and 180 BPM, plus extra onsets, dropout, and unlocked bass
  tests. Eighty Liquid Chamber selections covered all six palettes, with
  no consecutive repeats or changes during a selection.
- No upload or physical testing for this revision. Verify panel colors, animation
  pacing, perceived beat alignment, uninterrupted MP3 playback and ADC
  servicing on the board. No changes were committed.
