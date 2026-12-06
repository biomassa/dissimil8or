# Changelog

Versions are MAJOR.MINOR.PATCH. Major: breaks presets. Minor: features.
Patch: fixes. The version is shown in the patcher and under
**Utilities > About this Module**.

## Unreleased

## 0.1.0 — 2026-12-07

### Added

- Direction, a page after EQ CV on `Mutate`: Reverse CV reverses a note
  that starts while the chosen input is above 1.5 V, and Loop Direction
  plays the loop Forward, Backward or Ping-Pong. Reverse Mode Live makes the
  note follow the CV throughout, turning where it is. Turn XFade crossfades each
  turn or loop wrap, Off to 100 ms, on Forward loops too. Reversed notes mirror
  everything, loops included; a released gated loop plays out the way it
  was going. Grain mode follows the note's direction. It does nothing on a
  channel with Time Lock on.
- Time Lock plays reversed, keeping its tempo: with stock Reverse on (it
  finds the reversed sound's hits), and with Direction's Reverse CV, Note or
  Live, where each reversed slice swells into its hit on the beat, and with
  Backward and Ping-Pong loops, turning with Turn XFade.
- Scrub, a page after Direction: a CV input sets the playhead, at Offset
  plus the CV times Scale across the zone, wrapping round at the ends, with
  optional smoothing. The CV is always smoothed over at least 1 ms and its
  smallest steps settle, so slow scrubs through long samples play evenly; jumps (a wrap round the zone, a CV step)
  are smoothed over like a loop's, and fast scrubs keep the anti-aliasing
  for their speed. The page shows the incoming CV in volts and where it
  lands.
  Rossum's Pitch and Loop pages say on the top line when Scrub ignores them.
- `Mutate` steps through the new pages before EQ: Mutate, Direction, Scrub,
  EQ, EQ CV.
- Presets: `ExtrasFormat 4` adds `Direction<c>` and `Scrub<c>` lines. Earlier releases
  load these presets without the Direction and Scrub settings and drop them on save.

### Changed

- Renamed to dissimil8or, a fork of the Tallent Edition 1.2.2 by Brandon
  Tallent. Versions start again at 1.0.0. The About screen reads
  `dissimil8or Rev v1.0.0`, and the patcher saves `dissimil8or-<version>.zip`.
- The delay's Tempo starts at 120 BPM.
- A resampled take that finds the channel's zones full stays on the card.
  It is no longer deleted at the next save.
- Presets: a Time Lock Tempo of MIDI clock loads as Own, and a delay Tempo
  of MIDI clock plays at 120 BPM. Saving writes Own for Time Lock. The
  delay keeps its old setting until you change its Tempo.
- The software is one file, `app`: the extension is inside it, and the
  patcher's zip holds only `app`. Older `ext-….bin` files on the cards are
  ignored and can be deleted.
- The top line reads `dissimil8or ready` briefly after every start, and
  `Extension damaged` if the extension inside `app` fails its check. These
  replace `Extension installed` and `Extension not found`.
- The patcher refuses patch files from earlier releases.
- Earlier releases load presets saved by this one. Their delay follows MIDI
  clock when the preset's mix effects were never changed or its delay Tempo
  is still an old MIDI clock setting; with no MIDI clock coming in, they
  keep the delay's last time (120 BPM after power-up).

### Removed

- MIDI remote control (System Exclusive, with a Locutus): reading and
  editing presets, browsing the card, auditioning samples, pressing
  buttons and reading the display from a computer. `PROTOCOL.md` is gone.
  MIDI notes, controllers and program changes work as in Rossum's
  software.
- Automation of channel, EQ and grain settings over MIDI.
- Installing software and extensions over MIDI, and the trial start that
  checked a new install. Install with **Utilities > Load Software**.
- MIDI clock as a Time Lock Tempo and as the delay's Tempo.

### Fixed

- Time Lock's CV clock didn't run while the delay's Tempo was at its
  default.

## 1.2.2 — 2026-10-31

### Added

- Editors can change every mix effects setting over MIDI (Set IDs
  200–246).
- Editors can read each compressor's gain reduction and the delay's tempo
  live (ID 247).
- Editors can read all mix effects settings at once (stream kind 7).
- A remote edit redraws an open mix effects page.
- The preset summary ends with a checksum of the mix effects settings.

### Fixed

- A compressor driving a channel to full scale with Mix at 100% wrapped
  into harsh distortion.

## 1.2.1 — 2026-10-30

### Changed

- Folder loads are much faster: a folder of 449 WAVs loads in under
  2 seconds instead of nearly 50.

## 1.2.0 — 2026-10-30

### Added

- Mix effects: press Pan/Mix twice.
- A compressor on each channel and on the mix outputs, with Drive, Gain
  and Mix.
- Compressor Sidechain from any channel or the Sample input.
- Reverb, gated reverb and chorus algorithms modeled on the Roland DEP-5.
- A tempo-synced ping-pong delay.
- Each channel's sends are taken before or after its level and mute.
- Sends and effect settings take CV.

### Presets

- New `MixFX` lines, which 1.1.0 and Rossum's software ignore.

## 1.1.0 — 2026-10-28

### Added

- Time Lock (press Pitch twice): pitch changes without changing a loop's
  timing. Tempo source per channel: Own, Speed, MIDI clock or CV clock.
  1.0.1 and Rossum's software ignore these preset settings.

## 1.0.1 — 2026-10-25

### Changed

- EQ starts Off on every channel; turn it On on the EQ page. A preset saved
  with a channel's EQ untouched now opens with it Off, and 1.0.0 opens
  one saved here with it On; both sound the same, as the EQ is flat.
- The Filter page cursor moves across each row, then down, like the other
  pages.

## 1.0.0 — 2026-10-21

### New

- Stereo filter offset: on a stereo pair, press the Stereo/Right channel's
  button on the Filter page to set the right side's cutoff. It follows the
  Master's cutoff.
- Each channel keeps its own grain settings.
- Hold the encoder while turning for coarse steps.
- Version number on About this Module and in Identify.

### Changed

- New pages step one unit per encoder click, like stock pages. Grain Size
  steps 0.1 ms.
- Filter cutoff and EQ frequencies step 1/120 octave.
- Encoder holds (reset, restore, zone follows channel) act on release.

### Fixed

- Grain Scan, Overlap, Slide and Skew skipped values.
- Fast turns on the Grain page dropped clicks.
- Cutoff and EQ frequencies jumped in large steps and drifted.
- Turning while holding the encoder closed the edit popup, and on Type could
  reset the filter.

### Presets

- Grain settings are saved per channel. Older presets load their grain
  settings into every channel.
- New lines: `ExtrasFormat`, `Grain<c>`, `FILTR`.
- Opening a preset saved by this release in an earlier one loses its grain
  settings and right-side offsets, and any EQ or filter line with a decimal
  frequency.

### Editor protocol

- EQ frequencies (97–99) and cutoff (129) are steps 0–1196.
- Filter records are 16 bytes. Set 141 is the right-side cutoff offset.
- Grain Sets apply to the channel named. Sets 170 and 194 reply that
  channel's values.
- Identify includes the version.

## Before 1.0.0

Unnumbered builds. The last one added the multimode filter.
