# dissimil8or

An unofficial firmware extension for the Rossum Electro-Music Assimil8or based on the great [Tallent Edition](https://github.com/brandon-tallent/assimil8or-extended-firmware) by Brandon Tallent.

New features added by me:

* Ping-pong and backward loop directions.
* Reverse CV: a CV input reverses a note as it starts. Reversed notes mirror everything, loops included.
* Reverse Mode Live: the note follows the CV throughout, turning where it is.
* Turn XFade: a crossfade on each turn or loop wrap, Off to 100 ms.
* Time Lock plays reversed, keeping its tempo.
* Scrub mode: direct control over the playhead by an incoming CV.
* Presets keep the Direction and Scrub settings.

Features added by the [Tallent Edition](https://github.com/brandon-tallent/assimil8or-extended-firmware) by Brandon Tallent:

* A three-band EQ and high-pass filter on every channel, with an EQ of its own for any zone and CV control of every band.
* A multimode filter on every channel, or on any zone alone: low-pass, band-pass, high-pass and notch at 12 or 24 dB per octave, band stop and a dual low-pass/band-pass, with resonance and CV control of cutoff, resonance, the type's extra setting and the type.
* Grain mode: a channel or stereo pair plays its sample as up to eight overlapping grains, for stretching, freezing and scattering, with CV control of eight parameters.
* Time Lock: change a drum loop's pitch without changing its timing. The tempo source is set per channel: the loop's own tempo, a percentage of it or a CV clock. Channels 2–8 can use channel 1's setting.
* Compressors: one on every channel and one on the mix outputs, with drive, makeup gain, parallel mix and a sidechain from another channel or the Sample input.
* Reverb and delay sends on the mix outputs: reverb, gated reverb and chorus algorithms modeled on the Roland DEP-5, and a ping-pong delay synced to a channel's Time Lock tempo or a set BPM, with low and high cut on every repeat. Sends and effect settings take CV.
* Resample: record a channel's own output straight into one of its zones.
* Presets keep the EQ, filter, grain, Time Lock, compressor and effect settings, in files Rossum's software still loads.

All original features remain, minus MIDI remote control and Locutus support. The new pages sit behind a second press of the Mutate, Pitch, Envelope, Phase Mod and Pan/Mix buttons, and Rossum's software can be loaded again at any time.

## Installing

You need Rossum's **Assimil8or software v3.04** (`app-v304-260610.zip`) from the Downloads section of
[Rossum's Assimil8or page](https://www.rossum-electro.com/products/assimil8or/). Don't unzip it.

1. Download `dissimil8or-patcher.html` from [Releases](https://github.com/biomassa/dissimil8or/releases).
2. Open it in a current browser (Chrome, Edge, Firefox or Safari):
   - **Windows:** double-click the file, or right-click it and choose **Open with**.
   - **macOS:** double-click the file, or right-click it and choose **Open With**.
   - **Linux:** open it from the file manager, or run `xdg-open dissimil8or-patcher.html`.
3. Select Rossum's zip. The patched file, `app`, downloads. If the browser saved it under another
   name, such as `app (1)` or `app.txt`, rename it to `app`.
4. Copy `app` to the top level of your micro SD card.
5. With the card in the front panel slot, use **Utilities > Load Software** and reboot as for any software update.
6. Shortly after the restart the top line of the display reads `dissimil8or ready`.

The patcher works offline. Your file stays on your computer; nothing is uploaded.

To go back, load Rossum's own `app` with **Utilities > Load Software**.

## Versions

The patcher shows the version at the top of the page. On the module, go to
**Utilities > About this Module**: the line under `SW Rev` reads
`dissimil8or Rev v1.0.0`. A version ending in `-dev` is a build between
releases.

[CHANGELOG.md](CHANGELOG.md) lists the changes in each release.

Each release loads presets saved by earlier releases. A preset saved by a
newer release can lose some settings in an older one. The changelog lists
these cases.

## Preset files

[PRESET_FORMAT.md](PRESET_FORMAT.md) lists the lines this firmware adds to preset files.

## Building from source

- Install the [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads)
  (`arm-none-eabi-gcc`). The published patcher is built with GCC 16.1.0; another version
  makes a working patch with a build ID of its own.

```sh
make
make check
```

Apply the patch to Rossum's download with both patchers and compare them:

```sh
A8_STOCK_APP=/path/to/app-v304-260610.zip make check
```

Build the patcher page:

```sh
A8_STOCK_APP=/path/to/app-v304-260610.zip make release
```

This writes `dist/dissimil8or-patcher.html`, the patcher page with your build
inside it. Open it in a browser and use it as above.

## File layout

- `src/` the overlay: C and assembly that replace a reclaimed region of the stock image
- `ext/` the extension image, appended to `app`: grain mode, the Filter page, Time Lock, Direction, the mix effects and Resample
- `src/stock_abi.ld` the stock addresses the code links against; `src/patch_layout.json` the instructions the patch replaces
- `tools/make_patch.py` builds the patch; `patcher.py` and `web/` apply it

## License

Our original work is MIT licensed. No rights to Rossum's software are granted by
this repository.
