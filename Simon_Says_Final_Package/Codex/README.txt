PULSE PANEL REVIVAL — FINAL SIMON SAYS PACKAGE

Two sibling folders:
  SD_Card/ — 274 four-digit MP3s. Copy these files to the project's existing SD audio location (do not copy this folder itself if the firmware expects root filenames).
  Codex/ — supply this entire folder to Codex with your existing firmware repository. Start with Pulse_Panel_Revival_App5_Codex_Prompt.txt. This prompt replaces all previous Simon drafts.

Allocation: 8000 Level Beat, 8001 Game Over, 8002 Grand Finale (approved epic V2); 8020–8024 Easy, 8025–8029 Medium, 8030–8034 Hard, 8035–8039 Extra Hard; 8100–8350 individual note samples. All other IDs 8000–8999 reserved. All 273 original audio files are byte-for-byte identical to the previous audio bank; the only added MP3 is the approved 8002. Audio_Manifest.csv lists byte counts and SHA-256 hashes. Do not rename or regenerate.

Reference files:
  SimonAudioData.h — compile-time C++ metadata, 20 full demo schedules, fixed intro note IDs, feedback IDs and source-derived cue times. 1-based buttons left to right; convert at input/render boundary. No playback implementation.
  Melodies.csv — file IDs, names, pools, counts, decoded durations, original source IDs, hashes.
  Melody_Steps.csv — 392 ordered rows of demo onset, gate, next interval, rest, pitch, button, exact player sample ID. Last step next interval blank. Gate is not file length. Tetris includes 40ms initial lead-in.
  Pitch_Button_Map.csv — existing melody-specific monotonic pitch mappings. Do not replace with global pitch formula. Same pitch maps consistently within a melody; some melodies use fewer than five buttons.
  Intro_Notes.csv — fixed notes C4 G4 C5 E5 A5 with 220ms gate.
  Note_Samples.csv — 251 unique pitch/gate combinations (including intro); decoded duration includes 350ms release. Samples generated from TimGM6mb GM Celesta program 8 zero-based, mono 44.1kHz/192kbps. Individual samples may differ slightly from demonstration recordings in velocity/reverb/normalization. Interrupt decay on next input; do not wait for complete sample playback before validation.
  Feedback.csv — three feedback file IDs and decoded durations in ms.
  Feedback_Timing.csv — actual source rendering phase onsets and end marker, all relative to decoded audio start. 8002 duration 9098.186ms, integer header 9098ms. 8000 and 8001 note-on timings from original render script; 8002 boundaries from original 132 BPM composition.
  Finale_Accents.csv — optional lead-note onset timestamps in 8002; not player steps.
  Audio_Manifest.csv — filename, purpose, bytes and SHA-256 for all 274 MP3s.
  Pulse_Panel_Revival_App5_Codex_Prompt.txt — complete game structure, visuals, state/input policy, audio synchronization, test plan and integration scope.

Audio schedules are relative to decoded PCM start, not command invocation. Actual VS1053 startup latency, SD service cadence and button LED hardware interface have not been measured/inspected. Existing firmware not included in this package, no firmware changes made. Codex must inspect real project and hardware abstractions, implement, compile and test. Timing offsets, visual defaults, chord arbitration, final-note grace, and other provisional gameplay details remain tunable. The game requires no A0 audio feedback, no real-time MIDI and no simultaneous streams. Use full demos exactly once then player samples; no runtime tempo alteration. See the prompt for the 20-level rules.
