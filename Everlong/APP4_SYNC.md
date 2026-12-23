# Everlong and App 4 sync diagnostics

## Panel setup

Use the PlatformIO `full_system` environment. The standalone `guitar_hero` test environment is a different program. Copy the two files in [SD_Card](SD_Card/) unchanged to the SD root after checking for existing files. Neither ID was allocated in the firmware. The physical SD card was unavailable for inspection.

| Menu number | Song | Full track | Preview | Additional song scale |
|---|---|---|---|---|
| 1 | Take Me Out / Franz Ferdinand | 8700.mp3 | 8600.mp3 | 10000/10000 |
| 2 | Free Bird / Lynyrd Skynyrd | 8701.mp3 | 8601.mp3 | 10000/10000 |
| 3 | Everlong / Foo Fighters | 8702.mp3 | 8602.mp3 | 10000/10000 |

Everlong uses the third bar in green. The menu preview is the supplied faded 15-second excerpt. All songs retain the confirmation cue 8500, intro 9000 and 1500 ms pre-roll. The first Everlong note spawns about 707 ms into pre-roll. The brief's 250541.5 ms decoded duration is stored as 250542 ms. Local FFmpeg and libsndfile report about 250520 ms for the exact same file. The chart was left intact. Playback ends on the player's EOF indication.

## Shared timing

[The App 4 timing configuration](../include/config/guitar_hero_timing.h) sets `globalScaleNumerator` to 9982, `scaleDenominator` to 10000 and `globalSyncOffsetMs` to +145. Leave the trailing timing field out of a new song descriptor for a neutral song scale. All songs inherit the global correction, including Take Me Out. The original chart timestamps stay unchanged.

The four original panel logs put chart zero 76-77 ms after the play command. The old +100 ms setting started before two renders. Chart zero now uses the timestamp immediately before the full-song play command, plus 145 ms. The decoder's initial buffer fill does not add a second delay. Use manual gameplay to check the new timing. The capture steps below are optional troubleshooting.

## Record all songs

1. Use the updated firmware with the original SD audio. Close other serial monitors. Leave the slider at normal listening volume. The test does not override it.
2. From the project root run the following in PowerShell, replacing COM7 with the Arduino port.

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/capture_gh_sync.py COM7
```

3. After opening the port, select the App 4 song menu. From Playlist press Mode three times, allowing each transition to finish. Press Enter on the computer once. The script runs all three songs, then repeats Everlong. Allow about 22 minutes plus startup cues. No playing or tapping is needed.
4. Retrieve `01_8700.log`, `02_8701.log`, `03_8702.log` and `04_8702.log` from the new timestamped folder under `gh_sync_logs/`. Keep the corresponding unmodified SD files for analysis. Verify session numbers from GH_SYNC_BEGIN. Numbers restart on reset. Ctrl+C during an acknowledged session requests STOP.

### Manual alternative

Open a 115200 baud serial monitor with newline enabled. Send one command per line. Save from GH_SYNC_BEGIN through GH_SYNC_END inclusive in a separate file per run. Wait for the menu and END before the next START.

| Command | Action |
|---|---|
| `GH_SYNC LIST` | Show current menu numbers, full track IDs, titles and artists |
| `GH_SYNC START 1` | Run Take Me Out |
| `GH_SYNC START 2` | Run Free Bird |
| `GH_SYNC START 3` | Run Everlong. Repeat for consistency |
| `GH_SYNC STOP` | Abort and return to the menu without starting a preview |

START requires the App 4 selection screen, including preview playback. A second START is rejected. The game continues to render and process real outcomes. No successes are synthesized. Normal failure and results are bypassed only during the session. STOP, app exit, playback failure and EOF release acquisition. App 4 has no in-song pause command. The normal developer no-fail toggle remains independent.

## Log format

Each session prints these headers once. Data uses the corresponding tag without the _CSV suffix.

```csv
GH_SYNC_FRAME_CSV,session,seq,acq_center_ms,chart_ms,a0_rms,a2_rms,valid,playing
GH_SYNC_BEAT_CSV,session,acq_center_ms,chart_ms,source,beat_count,bpm,confidence,phase,subdivision
GH_SYNC_STATUS_CSV,session,elapsed_ms,chart_ms,expected_chart_bpm,estimated_bpm,bpm_confidence,a0_valid,a2_valid,decoder_ms,frames,missed_windows,serial_drops,max_frame_us,max_audio_service_gap_us
GH_SYNC_EVENT_CSV,session,elapsed_ms,event
GH_SYNC_NOTE_CSV,session,elapsed_ms,next_spawn_index
```

- The signed millisecond origin is the full-track play call. SELECT and CHART_START are earlier events reported retrospectively. PLAY_ACCEPTED and FIRST_PLAYING describe software state. Neither establishes audible output. FIRST_WINDOW marks the first real paired summary, including possible silence. An abort before the play call has no origin and uses NA.
- The board's millis and micros share AGT0. Unsigned microsecond subtraction followed by a signed difference covers a wrap for these songs. GH_SYNC_ORIGIN gives the effective chart zero relative to the request, including work already performed in the frame. GH_SYNC_BEGIN reports global_scale and song_scale separately. Both gameplay and diagnostics divide signed elapsed time from chart zero by the product of these two scales, rounding once. GH_SYNC_ORIGIN can read 144 or 145 ms due to the game's whole-millisecond clock. BPM never advances the chart.
- A0 bass and A2 wideband use the shared 4 kHz paired scans. FRAME reports raw 12-bit AC RMS counts before gain compensation or normalization. The timestamp is halfway between actual first and last samples. Each valid 20 ms summary has at least 60 paired scans. Partial channel reads are discarded by the existing driver. Sequence numbers may start above 1 because acquisition also runs during startup. There is no decimation or gap filling. Playing is gated by observed full-track playback.
- A0_ONSET, A2_ONSET and A0+A2_ONSET mark measured rises. beat_count counts distinct onset windows, including coincident rises just once. GRID marks prediction alone. subdivision=1 indicates a predicted eighth-beat step, including when coincident with an onset. GH_SYNC_DETECTED gives session, ADC sequence and the actual last-sample detector timestamp in ms. BEAT uses the same center and chart time as FRAME. Confidence is 0 to 1, phase unavailable, BPM 0 unlocked.
- STATUS is at most 1 Hz. Channel flags require a recent paired sample within 60 ms. Expected BPM and decoder position are NA. No tempo map is loaded and no extra decoder SPI polling is performed. NOTE reports the zero-based index of the next note to spawn at frame entry.
- GH_SYNC_GAP reports session, center ms and skipped summaries. GH_SYNC_SERVICE_GAP reports session, elapsed ms and an interval over 40000 us between service calls, including startup. This is a scheduling warning, not proof of decoder starvation. GH_SYNC_CHART_DIVERGENCE reports session, elapsed ms and frame clock lag in ms when it first exceeds 20 ms or runs ahead by more than 2 ms.
- TOTAL reports the last paired sample rate, invalid windows, ADC read errors and worst sample, frame and service gaps. END reports the reason, processed frames, missed summaries including short windows and dropped serial rows. EOF_BEFORE_CHART_END, PLAY_FAILED, STOP and APP_EXIT warrant reviewing the log before comparison. Missing frames or ambiguous correlation windows are inconclusive.
- The logger uses the Uno R4 WiFi bridge UART's existing Renesas FSP transmitter. The core's normal writes wait for TX empty. The logger submits up to 80 bytes asynchronously from a fixed 352-byte queue and checks transmitter activity before reusing the bytes. If the configured UART cannot be identified, START rejects with NO_ASYNC_UART. A stalled consumer can lose rows. No interrupt prints or full-song storage are used.

## Offline comparison

Use Python with NumPy and SciPy, with FFmpeg on PATH. Substitute the recorded log path and session ID.

```powershell
python tools/analyze_gh_sync.py --audio Everlong/SD_Card/8702.mp3 --log path/to/03_8702.log --session 3
```

Use each song's exact file. No confirmed analog cutoffs were found. The supplied analyzer's 180 Hz and 1500 Hz low-pass defaults are approximations. Override with --bass-hz and --wide-hz if measured. Compare multiple high-confidence windows, the repeat run, and service gaps before interpreting a fixed offset or linear drift. The analyzer itself never adjusts firmware timing.

| Reference | SHA-256 |
|---|---|
| 8700.mp3 in Downloads, SD match unverified | `0f18f252595e10efeb1007b8d902ac03ed9f2179dfcbaecae3819351a82a0a08` |
| 8701.mp3 in Downloads, SD match unverified | `fb743fbe7741d08630adfea356246dc62c53468cf4b4a19f9f22eaad01e2f34c` |
| 8702.mp3 from Desktop/Guitar hero to add/Everlong.mp3, exact brief match | `aef8ca81be4407374fdd5b0c65f0a7a74a824ab86234fb99cbc4f506b0072f4f` |
| 8602.mp3 from supplied archive | `13be023930078b585b85dc4c3f213bcfff310dee6a014f424b04c9a49a6397ec` |

## Original integration and timing update

| full_system build | Static RAM bytes | Flash bytes |
|---|---:|---:|
| Baseline | 14,740 | 207,716 |
| Everlong only | 14,740 | 210,684 |
| Everlong plus diagnostics | 15,228 | 216,276 |
| Diagnostics increment | +488 | +5,592 |
| Original integration increment | +488 | +8,560 |
| With global timing correction | 15,220 | 216,268 |
| Timing patch alone | -8 | -8 |

The final ELF places 2752 bytes of notes and 96 bytes of phrases in flash. All 344 notes, lane assignments, six holds and eight inclusive four-note phrases match the CSVs. The first and last hit times are 560 and 246719 ms. The alignment and tempo references stay offline. The standalone guitar_hero environment also compiled.

Host simulations exercised App 4 startup, pre-roll, natural misses on all three charts, playback through each tail, menu return, rejection, STOP and exit. Separate simulated paired ADC inputs from the three reference files and an Everlong repeat exercised the real logging and detector code with a mocked UART. The supplied analyzer recovered the deliberately injected 120 ms delay in all four tests. The subsequent four panel measurements informed the global correction. Host tests for this patch checked 1932 notes and their release endpoints, pre-roll, clock wraparound, Star Power boundaries and agreement between gameplay and diagnostic time. Manual validation of the corrected build on the panel is pending.

## Files

- Registry, menu, game and chart access in `include/config/audio_config.h`, `src/apps/runtime_apps.h`, `src/apps/runtime_apps.cpp`, `src/patterns/everlong_easy_5lane_chart.h`, `src/patterns/guitar_hero_stage1.h`.
- Commands and logging in `src/apps/full_system/main.cpp`, `src/apps/full_system/gh_sync.h`, `src/apps/full_system/gh_sync.cpp`, `src/runtime/serial_stop_monitor.h`, `src/runtime/serial_stop_monitor.cpp`, `src/system/full_system.h`, `src/system/app_manager.h`, `src/system/app_manager.cpp`.
- Shared summary access and quiet console options in `include/audio/a0_audio_acquisition.h`, `src/audio/a0_audio_acquisition.cpp`, `include/audio/eq_blend.h`, `src/patterns/audio_level_meter_pattern.h`, `src/patterns/audio_level_meter_pattern.cpp`.
- Host tools in `tools/capture_gh_sync.py` and the supplied `tools/analyze_gh_sync.py`.
- This guide, `SD_Card/8602.mp3`, `SD_Card/8702.mp3`, `Everlong_Easy_Original_5Lane.csv`, `Everlong_StarPower.csv`, `Everlong_Recording_Alignment.csv` and `Everlong_Tempo_Reference.csv` under `Everlong/`.
