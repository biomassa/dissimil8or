# Preset files

Presets are Rossum's `prstNNN.yml` files with extra lines appended for the
EQ, filter, grain, Time Lock, Direction and mix effect settings. Rossum's software ignores these lines and
drops them on save. Lines at their defaults are not written.

The first extra line is `ExtrasFormat : 4`. Files without it are format 1
(before 1.0.0). See [CHANGELOG.md](CHANGELOG.md) for format changes.

## Lines

`<c>` is a channel and `<z>` a zone, both 1–8. Values are space-separated
integers, except frequencies, which may have two decimals.

| Line | Values |
| --- | --- |
| `EQ<c>` | on hpf, then freq gain q for Low, Mid, High |
| `EQCV<c>` | source amount ×7: Low freq, Low gain, Mid freq, Mid gain, High freq, High gain, HPF |
| `FILT<c>` | type cutoff resonance extra |
| `FILTCV<c>` | source amount ×4: cutoff, resonance, extra, type |
| `FILTR<c>` | right-side cutoff offset (stereo pairs) |
| `Grain<c>` | on size overlap spray detune octave reverse pan shape scan slide skew |
| `GrainCV<c>` | source amount ×8: size, overlap, spray, detune, slide, scan, shape, pan |
| `TimeLock<c>` | on [tempo speed input pulses]: on is 1 for Time Lock on; the rest, written when any is set, as below |
| `TimeLock<c>Z<z>` | beats: the zone's loop length in beats, 1–128 (written only when set; without the line, Auto) |
| `Direction<c>` | reverse loop [fade [mode]]: the Reverse CV source, the loop's direction, the turn crossfade and the Reverse CV mode; written when any is set |
| `Scrub<c>` | source smooth [offset scale]: the CV source that sets the playhead, its smoothing in ms, where 0 V lands in tenths of a percent of the zone (−1000 to 1000), and the share of the zone 5 V sweeps in percent (−200 to 200) (absent: −500 and 50); written when any differs from its default |
| `MixFX<n>` | 16 bytes, 0–255, of the mix effect settings from byte 16(n−1), as below; written when any is not 0 |

Add `Z<z>` (for example `EQ1Z2`, `FILTR1Z2`) for a zone with its own EQ or
filter.

Units:

- Frequencies and cutoff: Hz. HPF: Hz, 0 for off.
- EQ gain: 0.1 dB. EQ q: 0 for the band's default shape, else 1–41.
- Filter type: 0 Off, 1 LP 24, 2 LP 12, 3 BP 24, 4 BP 12, 5 HP 24, 6 HP 12,
  7 Notch 24, 8 Notch 12, 9 Band Stop, 10 Dual L/BP.
- `FILTR`: cents.
- Grain size: 0.1 ms. Spray: ms. Detune: cents. Slide: 0.1%. Others: %.
- CV source: −4 Off, −3 to −1 the channel's CV A–C, 0–23 inputs 1A–8C.
  Amount: −100 to 100.
- Time Lock tempo: 0 channel 1's (on channel 1, Own), 1 Own, 2 Speed,
  4 CV clock. 3 was MIDI clock in earlier releases and is read as 1 Own.
  Speed: 0.1%
  from 100%, −750 to 3000. Input: the CV clock's source, as CV source.
  Pulses: the CV clock's pulses a beat, 0 for 4. Absent numbers are 0, and
  input −4.
- Direction reverse: the Reverse CV source, as CV source (−4 Off). Loop:
  0 Forward, 1 Backward, 2 Ping-pong. Fade: ms, 0–100, 0 for none. Mode:
  0 at note start, 1 live. Absent numbers are 0.

Mix effect bytes (signed values as 0–255, two's complement). All zero, or
no `MixFX` lines, means the defaults.

| Bytes | Settings |
| --- | --- |
| 0 | layout: 1 |
| 1–64 | channel 1–8 compressors, 8 bytes each: ratio threshold attack release drive gain mix sidechain |
| 65–72 | mix compressor, as a channel's |
| 73–80, 81–88 | channel 1–8 reverb sends, then delay sends, % |
| 89–94 | reverb algo, decay, damp, level, chorus rate, chorus depth |
| 95–100 | delay time, feedback, low cut, high cut, level, tempo |
| 101–132 | channel 1–8 send CV: source amount for reverb, then delay |
| 133–152 | CV source amount for decay, damp, reverb level, time, feedback, low cut, high cut, delay level, chorus rate, chorus depth |
| 153–160 | channel 1–8 send point: 0 Post (after level and mute), 1 Pre |

- Ratio: 0 Off, 1 1.5:1, 2 2:1, 3 3:1, 4 4:1, 5 6:1, 6 10:1, 7 20:1,
  8 Limit. Threshold: dB below full scale, 0–40. Attack: 0.05, 0.1, 0.2,
  0.5, 1, 2, 5, 10, 20, 50, 100 ms as 0–10. Release: 20, 50, 100, 200,
  500, 1000, 2000 ms as 0–6. Gain: dB. Drive, mix: %. Sidechain: 0 the
  channel itself, 1–8 a channel, 9 the Sample input.
- Algo: 0–9 for DEP-5 algorithms 1–9 and 11. Decay: 0.1 s, 2–100.
- Time: 1/16, 1/8T, 1/16D, 1/8, 1/4T, 1/8D, 1/4, 1/2T, 1/4D, 1/2, 1/1 as
  0–10. Low cut: Off, 20, 50, 100, 200, 400, 800 Hz as 0–6. High cut: 1, 2,
  3, 5, 8, 12 kHz, Off as 0–6. Tempo: 1–8 a channel's Time Lock
  tempo, 9–209 for 40–240 BPM; the default is 89, 120 BPM. 0 was MIDI clock
  in earlier releases and is read as 120 BPM.
- CV source and amount as above.

Format 1 used `Grain` and `GrainCV` with no channel number: the playing
channel (0 for none) followed by the `Grain<c>` values. They load into all
eight channels.

Format 3 is format 4 without the `Direction` and `Scrub` lines. Format 2 is format 3
without the `TimeLock` lines.

```yaml
  ExtrasFormat : 4
  EQ1 : 1 80 150 30 0 1000 -45 12 10000 0 0
  EQCV1 : -4 100 -4 100 0 50 -4 100 -4 100 -4 100 -4 100
  FILT1 : 1 800 55 50
  FILT1Z1 : 6 3000 55 50
  Grain1 : 1 800 400 20 0 0 25 50 100 0 0 -60
  TimeLock1 : 1 3 0 -4 0
  TimeLock2Z1 : 8
  Direction3 : -3 2 5
```
