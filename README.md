# LadderDrive

A free drive plug-in by **Jowsie's Plug-ins**: an analogue-modelled overdrive with a resonant ladder filter, a tone control and an LFO that sweeps the filter and tone. Modelled from measurements of a hardware pedal on my own pedalboard.

Formats: AU, VST3, AAX (macOS) · VST3, AAX (Windows) · VST3, LV2 (Linux) · Standalone app.

## Building

You need CMake (3.22 or newer). JUCE is downloaded automatically during the first build.

**macOS** (Apple Command Line Tools are enough; full Xcode is not needed)

```bash
bash build_mac.sh
```

This installs the AU and VST3 for your user and builds the AAX and the Standalone app.

**Windows** (Visual Studio 2022 with "Desktop development with C++")

Run `build_windows.bat`. See [docs/BUILD_WINDOWS.txt](docs/BUILD_WINDOWS.txt).

**Linux** (x86_64; the JUCE dependencies are listed in `.github/workflows/build.yml`, job `linux`)

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j 4
```
The VST3 and LV2 end up in `build/LadderDrive_artefacts/Release/`; copy them to `~/.vst3` and `~/.lv2`.

## Tests

```bash
bash run_tests.sh
```

These tests check the sound model without JUCE. They cover:
- the sound itself, against stored fingerprints with a 0.05 dB tolerance
- the default output level, and that the output never goes above 0 dBFS at Output 0 dB
- silence, DC input and every sample rate from 44.1 to 192 kHz
- the LFO

If you change the sound on purpose, regenerate the fingerprints with `build-tests/ladderdrive_tests --write-golden > tests/golden.h`.

## AAX and Pro Tools

Pro Tools only loads AAX plug-ins that are signed with PACE's tools. The official releases are signed; an AAX you build yourself is unsigned and loads in Pro Tools Developer, Avid's free developer version. If you have your own PACE signing setup, the build scripts run an optional private hook (`~/.jowsie/sign_aax.sh`, or `%USERPROFILE%\.jowsie\sign_aax.ps1` on Windows) with the path of the built AAX. No signing tools or credentials are part of this repository.

## Repository layout

| Path | Contents |
|---|---|
| `Source/` | plug-in code: processor, editor, the drive model (`DriveModel.h`, `FittedParams.h`), level constants |
| `ui/` | panel graphics and fonts (Baloo, SIL Open Font License) |
| `tests/` | unit tests and the stored sound fingerprints |
| `docs/` | build notes for Windows |
| `.github/workflows/` | automatic builds and tests on GitHub |

## Licence

LadderDrive is free and open source under the **GNU Affero General Public License v3.0** (see [LICENSE](LICENSE)).
You may use, study, change and share it. If you distribute a changed version, you must share its source under the same licence.

Third-party parts:
- [JUCE](https://juce.com) (AGPLv3), downloaded during the build
- the Baloo 2 / Baloo Bhai 2 fonts in `ui/`, under the SIL Open Font License 1.1 (see [LICENSES/OFL-1.1-Baloo.txt](LICENSES/OFL-1.1-Baloo.txt))
- the AAX SDK, included with JUCE, under Avid's licence terms

The names "LadderDrive" and "Jowsie's Plug-ins" and their logos are not covered by the licence. Changed versions must use a different name.

Signed AAX builds for Pro Tools come only from the official releases: signing needs a PACE account and iLok. Builds you make yourself load in Pro Tools Developer.
