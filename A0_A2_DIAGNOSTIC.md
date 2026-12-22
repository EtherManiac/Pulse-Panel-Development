# App 2 dual audio diagnostic

Use the 64-second `9008.mp3` in the SD root. The firmware contains the timetable from `A0_A2_Diagnostic_Timetable.csv`. Only the MP3 goes on the card.

1. Press **Mode** once from Playlist to enter Equalizer (App 2). Open the 115200 baud monitor and log the session.
2. Press **t** once, or send `a0 diag on` with Enter. The test sets both VS1053 channels to attenuation 12 (−6 dB). Start with an appropriate speaker level. The knob is sampled throughout but cannot change test gain.
3. Wait for `AUDIO_BAND_COMPLETE`. Keep the entire log from `AUDIO_BAND_BEGIN` onward. A completion marker means the schedule finished. Individual measurements can still fail validation.
4. Press **c** to cancel, or send `a0 diag off`. Use `a0 diag status` for progress and `a0 diag reset` to restart. Previous, Next and Pause/Play cancel and then act on the restored playlist. Mode exits App 2. The Event overlay still works. The separate **e** command runs the older EQ trace test.

The playlist order, playing or paused state, attenuation and learned normalization are saved. Resume uses the SD read position, so a short section buffered in the decoder may be skipped. If playback, ADC setup, volume verification, serial delivery or restoration fails, check `AUDIO_BAND_ERROR`. An interrupted run emits `AUDIO_BAND_CANCELLED`.

## Reading a log

Match each data record to its own header ending in `_CSV`. Numeric flags use 1 for true and 0 for false. Empty cells indicate unavailable or undefined quantities. Step 0 is opening silence. Steps 1–24 run at −30, −18 and −6 dBFS for each of 50, 150, 330, 600, 1000, 1400, 1800 and 3000 Hz. Step 25 is closing silence.

| Row | Count | Meaning |
|---|---:|---|
| `AUDIO_BAND_META` | 1 | File, ADC range, target rate, attenuation, margins, offset and thresholds |
| `AUDIO_BAND_DIAG` | 52 | One row per channel per window. Native ADC counts, actual first and last sample times, gaps, bias, AC amplitude, noise, clipping and quality flags |
| `AUDIO_BAND_COMPARE` | 24 | A2 divided by A0, raw and noise-corrected. Errors are measured gain in dB minus the CSV ratio |
| `AUDIO_BAND_LINEARITY` | 16 | Two noise-corrected amplitude increases per frequency and channel. Errors are measured dB minus 12 dB |
| `AUDIO_BAND_ACQ` | 1 | Observed paired throughput, scan timing, errors, losses, volume checks and serial delivery |

Time zero follows the initial VS1053 buffer fill. The 250 ms margins keep the middle 1500 ms of each step, including both silences. Each window accepts its start and excludes its end. At target rate expect 6000 pairs per window and 256000 over the entire recording including gaps. Per-window rate uses the first and last accepted timestamps. Overall throughput includes missed time.

The timer requests one 12-bit, right-aligned scan every 250 µs. A0 bass, A2 wideband and A1 knob share that scan. Each pair gets one completion timestamp. The mean and maximum trigger-to-callback times bound acquisition skew and include interrupt latency. Exact channel skew cannot be separated from that latency here. The ISR accumulates raw statistics independently of App 2's 20 ms display summaries. An overwritten display summary does not by itself imply a missing pair. Estimated missing pairs and dropped ticks can describe the same loss.

## Interpreting results

- Compare raw `ac_rms` first. It removes the measured window mean. Initial silence sets each noise reference. Corrected RMS subtracts noise power with a zero floor. SNR uses corrected RMS divided by noise RMS. Compare steps 0 and 25 for drift in raw noise and bias.
- A valid window needs at least 95% of expected samples, first and last samples within 2 ms of the boundaries, no gap over 2 ms, and no samples at 0–16 or 4079–4095. Tones also require valid opening silence, at least one corrected count RMS and at least 6 dB SNR when noise is measurable. Invalid comparisons have empty ratios. An available gain step with an absolute error above 1.5 dB raises `nonlinear`.
- Use only `in_band_eligible=1` for in-band analysis. At 4 kHz sampling, 3000 Hz aliases to 1000 Hz. Its amplitude remains useful for characterizing the analog input but cannot establish a 1000 Hz component.
- `mean_abs_ac` uses an exact count histogram around measured bias with aggregated tails. If the mean moves outside its 256-count span, `mad_valid=0` and the value is blank. RMS remains independent of the histogram.
- The controlled test retains the legacy A0 envelope, reference, normalized level, display height and transient count. The A2 display fields remain blank for CSV compatibility. Normal playback suspends its blend clock, references and preference during the test.
- For a settling check, repeat with A1 at different fixed positions. Compare bias, silence RMS and gain at the same test steps. Systematic changes with A1 warrant checking channel settling or coupling. `a1_span` reports knob movement in native counts within a window. These observations alone cannot isolate the circuit responsible.

Timing and quality thresholds are in `src/apps/audio_band_diagnostic.cpp`. The file and attenuation settings are in `include/config/audio_config.h`.

## Normal playback

Each 20 ms summary contains both inputs from the same scans. The renderer drains up to two summaries in timestamp order. A longer stall can still increment `overwritten_20ms`. The oldest result is discarded first.

Each input removes its own window mean, subtracts estimated noise power and smooths the signal with a 10 ms attack and 80 ms release. Silence measurements seed the noise estimates. Pauses longer than 500 ms allow them to adapt. A soft gate reduces low-confidence activity. Each channel learns its own volume-compensated reference, aiming for 0.72 before display gamma. A soft knee leaves headroom for peaks.

Once a second, each channel scores the last three seconds of its envelope before normalization. Relative variation contributes 45%, peak contrast 30% and transient rate 25%. Confidence above the channel's own noise floor scales the score. A lead of 0.12 favors the stronger input. A gap of 0.06 or less favors balance. Silence holds the previous preference. Changes require two consecutive votes, at least three seconds in the current state and a 1.2 s crossfade.

At 115200 baud, `EQ_BLEND` reports song starts and preference decisions. Weights are targets. Elapsed time excludes pauses and the paired test. An example from simulated playback follows.

```text
EQ_BLEND,elapsed_ms=3000,previous=BALANCED,new=A0,A0_weight=0.75,A2_weight=0.25,A0_score=1.00,A2_score=0.01,reason=A0_STRONGER_DYNAMICS
```

The shorter `EQ_MIX` line reports the applied percentages at track start and once each crossfade finishes. For the decision above, a 1.2 s fade gives `EQ_MIX,elapsed_ms=4200,A0=75%,A2=25%`. Both messages use `logPreferences`.

At 15 seconds of playback, `EQ_MIX_LOCKED` reports the final percentages. The last 1.2 seconds of this window are reserved for completing a crossfade. The mix stays fixed until the next song or restart, even if the intro was quiet and the mix stayed balanced. Pauses and the paired test freeze the playback clock. Tempo detection and channel normalization continue independently of the mix lock. Adjust `mixLockMs` in `include/config/eq_blend_config.h` to change the window.

### Beat timing and display height

The most recent 16 onsets from each input are checked separately for repeating beats between 60 and 180 BPM. A0 wins close timing scores. A2 can supply timing even when the amplitude blend favors A0. The playback clock follows the detected phase and publishes the strongest blended measurement every eighth of a beat. At 120 BPM this is 62.5 ms, or 16 target changes per second. The LEDs continue moving smoothly between targets. Timing resolution depends on the 20 ms summaries and render cadence.

`EQ_TEMPO` reports lock acquisition, loss of lock and periodic status every five seconds. Confidence measures how well the peaks fit a regular beat. With no reliable beat, `bpm=0.00,source=FALLBACK` indicates a fixed 62.5 ms step. A half-time or double-time interpretation is possible with syncopated music.

```text
EQ_TEMPO,elapsed_ms=2520,bpm=120.00,confidence=1.00,source=A0,step_ms=62.50,display=0.58
```

After peak selection, a slow adjustment uses the smoothed display height to aim for 60% during active passages. Quiet sections can fade to black and accents can exceed 70%. Each track starts fresh. The `t` and `e` diagnostics retain their original display mapping.

Adjust `include/config/eq_blend_config.h` and rebuild. Use `targetFill` for typical height, `stepsPerBeat` for timing and `logTempo` for tempo messages. Set `logVerbose` to true for roughly one `EQ_LEVEL` record per playback second with raw RMS in ADC counts, normalized levels, scores, current weights, instantaneous combined level and smoothed display height as a fraction of one bar. `logPreferences` controls decision messages separately.

## Implementation files

| Area | Files |
|---|---|
| Build and hardware settings | `platformio.ini`, `include/config/audio_config.h`, `include/config/pin_config.h` |
| ADC and streaming statistics | `include/audio/dual_audio_capture.h`, `include/audio/a0_audio_acquisition.h`, `src/audio/a0_audio_acquisition.cpp` |
| Adaptive playback and logging | `include/config/eq_blend_config.h`, `include/audio/eq_blend.h`, `src/audio/eq_blend.cpp` |
| Beat timing and height adjustment | `include/audio/eq_beat_grid.h`, `src/audio/eq_beat_grid.cpp`, `tests/eq_beat_grid_host.cpp` |
| Test timing, analysis and CSV | `src/apps/audio_band_diagnostic.h`, `src/apps/audio_band_diagnostic.cpp` |
| App 2 and existing processor readings | `src/apps/runtime_apps.h`, `src/apps/runtime_apps.cpp`, `src/patterns/audio_level_meter_pattern.h`, `src/patterns/audio_level_meter_pattern.cpp` |
| Bookmark and volume readback | `src/audio/audio_player.h`, `src/audio/audio_player.cpp` |
| Commands, slider override and old voltage accessor removal | `src/runtime/serial_stop_monitor.cpp`, `src/system/app_manager.h`, `src/system/app_manager.cpp`, `src/system/full_system.cpp` |
