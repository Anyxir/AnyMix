# AnyMix

AnyMix is a Windows mixer. It takes game, chat, and music apps, plus two microphones, and sends each strip to the outputs you choose.

Audio runs at 48 kHz, stereo, 512-sample blocks. The window is a borderless Win32 app drawn with Direct2D, in the Outfit font. Settings are stored in `HKCU\Software\AnyMix` and restored on the next launch.

## Strips

| Strip | Source |
| --- | --- |
| Game, Chat, Music, Aux, Add | Virtual playback devices (`AnyMix Game`, and so on). Point an app at one of these. |
| Mic 1, Mic 2 | A capture device you pick on the strip. |

Each strip has a fader (−60 dB to +24 dB), balance, bass, treble, mute, mono, and solo. Mics also have a noise gate, 0 to 10. 0 is off.

With a strip selected, the keyboard works too: `M` mute, `S` solo, `O` mono, `↑`/`↓` fader by 1 dB, `1`–`5` route to A1–A5, `Shift`+`1`–`5` route to B1–B5.

At launch AnyMix makes **AnyMix Aux** the Windows default output and keeps it there for two minutes. At boot, Windows often hands the default to another virtual device first. Turn this off in Settings with **Aux as default output**.

## Buses

* **A1–A5** play on real output devices (headphones, speakers, and so on).
* **B1–B5** are sent to [ASIO Link Pro](https://give.academy/downloads/asio-link-pro/) as ASIO outputs.

Route any strip to any bus. A strip can go to several buses at once. Every strip starts unrouted, the microphones included.

## Modes

The header has three mixes: **Chill**, **Valorant**, and **Fortnite**. Each one keeps its own faders, routes, gates, and plug-in rack. Chill saves itself as you go. Valorant and Fortnite save with the save button next to them, and when you switch to another mode.

Switching mode glides the levels instead of jumping. Plug-ins a mode left behind stay loaded, so going back to it is instant. Only the first visit to a mode in a session loads its plug-ins from disk.

## Plug-ins

Two insert paths, independent of each other:

* **Local** runs VST2 and VST3 plug-ins inside AnyMix. The VST page scans `C:\Program Files\Common Files\VST2` and `VST3`. Drop plug-ins onto a strip, group them, and bypass or remove a whole group.
* **Cantabile** sends the strip to an external ASIO insert (`AnyMixInsertASIO.dll`) for [Cantabile](https://www.cantabilesoftware.com/).

Both can be on. Local runs first, then Cantabile. Both off leaves the strip dry.

## Recorder

The Recorder page is a cassette deck. It records the bus shown on the **INPUT** badge to the folder you choose, as WAV, MP3, FLAC, AAC (`.m4a`), or WMA.

* **Record** starts a take. Press it again, or **Stop**, to save it.
* A limiter sits in front of the file, so a bus above 0 dBFS is brought down smoothly instead of clipping.
* Click the label strip to open any audio file. **Play**, **Pause**, **Stop**, and **Restart** drive it. The counter shows the real position in the file.
* **Pause** keeps the file and the position. They survive a restart of AnyMix, and Play resumes where you stopped.
* **Play to** picks the buses that hear the file. Several can be on. With none checked, nothing is heard.
* **Volume** sets the level of the played file, from −40 dB (muted) to +6 dB. Double-click it for 0 dB.
* **LEVEL** in the cassette follows the played file. The big meter on the right follows the recorded bus.

## Pages

Mixer, Routing, VST, Devices, Applications, Recorder, Settings.

Click the logo to collapse the left bar to an icon rail. A pill glides to the selected page, and each icon animates while it is selected or hovered.

The header shows whether ASIO Link Pro is running at 48 kHz, the mode buttons, and the **Mini mixer** button. The mini mixer is a small window with a fader, mute, and an A1–B5 route row per track.

Applications lists per-app volume for the virtual devices. Settings has the theme, Comfortable/Compact strips, meter ballistics, close-to-tray, start-with-Windows, Aux as default output, and which tracks appear on the big mixer and the mini mixer.

## Build

You need a 64-bit Windows machine and g++ (WinLibs is fine). From the repo root:

```bat
build.bat
```

That produces:

* `build\AnyMix.exe`
* `build\AnyMixInsertASIO.dll`
* `build\anymix_test.exe`

If AnyMix is already running, the script leaves the new exe beside the locked one and swaps it in when it can. Quit from the tray, then start `build\AnyMix.exe` again. Restart Cantabile after the ASIO DLL changes, so it loads the new file.

Check the DSP without opening the sound devices:

```bat
build\anymix_test.exe dsp
```

## Layout

```
app\        window, pages, persistence
engine\     mixer, WASAPI devices, VST host
asio\       Cantabile insert driver
driver\     virtual audio driver (WDK)
build.bat
```

## Notes

AnyMix does not force the ASIO sample rate. Set ASIO Link Pro to 48 kHz and press Start ASIO there once. If the rate drifts, the header says so instead of restarting the driver.

A plug-in crash can take the mixer down with it. Bypass Local on that strip if a plug-in misbehaves.

Other tools can talk to AnyMix through the local pipe `\\.\pipe\AnyProject.AnyMix.Control`. It takes one ASCII message and answers `OK` or `ERROR`. The messages are `ACTIVATE_VALORANT_MODE`, and `GET_STATUS`, which answers `OK MODE=CHILL`, `OK MODE=VALORANT` or `OK MODE=FORTNITE` and changes nothing.
