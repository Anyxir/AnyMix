# Bus routing: A as real playback, B as real capture

Date: 2026-12-10
Status: proposed, awaiting approval

## Intent and the why

AnyMix must expose ten independent mixes on ten real Windows endpoints, in two
categories that never mix:

- **A1..A5** are real playback devices. The user plugs in a headset, speakers,
  an HDMI output or an external interface, assigns it to an A line, then ticks
  that A on a strip and hears it there. Nothing sounds anywhere else.
- **B1..B5** are real capture devices. Another application (OBS, Discord,
  Audacity, Cantabile) selects "AnyMix B1" as its microphone and receives the
  B1 mix. Nothing arrives in any application unless a strip is routed to that
  B.

The user's own words for the model: "je branche mon 2eme casque et je le mets
en A4, et quand je veux avoir un son dans mon 2eme casque j'appuie sur A4 du
bus AUX".

Why now: today sound leaves through a path no routing button controls, which
makes the A lines look inert and puts audio in the speakers permanently.

## Goals

1. Each of A1..A5 renders its own independent mix to the Windows device the
   user selected for that line, several at once.
2. Each of B1..B5 feeds the Windows capture endpoint of the same name with its
   own independent mix, selectable by any application.
3. Routing is per strip, ten buttons, and commands real audio: tick A4 on AUX
   and AUX sounds in the device assigned to A4, and nowhere else.
4. Nothing sounds, and nothing is captured, unless something is routed.
5. No strip starts routed anywhere. Silence is the correct default, including
   for the two microphone strips.

## Non-goals

- Changing the strip processing (EQ, gate, VST, gain).
- Changing the five loopback cables Game/Chat/Music/Aux/Add, which is how
  applications feed AnyMix.
- Removing ASIO Link Pro: its kernel driver fabricates the endpoints this
  design depends on.

## Anti-goals (a failure even if it technically works)

- Audio leaking to a device no strip is routed to, at any point, including
  startup.
- A B endpoint that appears in Windows but delivers silence or stale audio.
- An A line that is "open" but receives no mix, or a mix but no device.
- Losing the current working path (Casque plays, cables feed) on the way.

## Constraints

- `kSampleRate` is 48000. Measured today: the ASIO path runs at 48000 only
  after the user's recent change; the engine requires 48000.
- No measured regression: "anymix_test.exe 64 PASS / 0 FAIL" must still hold,
  and an 87 s run with a tone must show `renderUnderruns` at or below today's
  0 and a worst loop interval at or below today's 18.3 ms.
- The reference binary must stay recoverable; it is preserved at
  `build/AnyMix_ref_backup.exe` (sha256 362FD2F2...137E).
- Anything measured here is a fact; anything not measured is marked as a
  hypothesis in this document.

## What exists today, measured

Facts, from the code and from measurement on this machine:

- `Types.h`: `kBuses = kPhysicalBuses + kVirtualBuses = 10`, and
  `kBusNames = {A1..A5, B1..B5}`. The vocabulary the user uses is already the
  model's vocabulary.
- `Engine::SetRoute(strip, bus, on)` keeps a 16-bit mask per strip, so ten
  routing bits already fit.
- The Devices page already has one selector per A line, labelled `A1..A5`,
  with the tooltip "Choose the Windows playback device for this output",
  feeding `Engine::SetRenderDevice(i, id)`. So assigning a device to an A line
  already exists and works.
- Measured with a tone playing: the WASAPI session on A1 (Casque) is `active`
  on the engine's pid, and A2 (Enceinte) is `inactive`. So the A render path
  works, and it is not what feeds the speakers.
- The five B capture endpoints really exist as Windows capture devices:
  `AnyMix B1..B5 (ASIOVADPRO Driver)`, ids `{391e8f1e...}`, `{1af5f4eb...}`,
  `{107b4831...}`, `{e36d7c82...}`, `{80328e81...}`. They are selectable by
  other applications.
- The engine writes nothing into those five endpoints. Lines 3136-3141 push
  the five B mixes into `link.Push`, which is an ASIO render bridge. That
  bridge is `ASIO Link Multiclient`, 64 in / 64 out, backed by ASIO4ALL
  (`asio4all64.dll`), and it is configured to the Realtek output: the
  speakers. This is the only defect against the spec, and it is also the
  source of the permanent sound in the speakers.
- With AnyMix stopped, no process on the machine loads `asio4all64.dll` or
  `asiolink.dll`, and `asiolink.dll` contains no reference to ASIO4ALL. So
  ASIO4ALL is only a link of that bridge, and nothing else here needs it.
- `Engine.cpp:1295`: `route[i].store(i <= kMic1 ? 0x1 : 0)`, so Mic 1 and Mic 2
  are routed to A1 by default. This is why A1 is live with no user action.
  **The user has decided this goes away:** no strip starts routed anywhere,
  Mic 1 and Mic 2 included. They are strips like Game, Chat, Music, Aux and
  Add; the only difference is that the user picks a physical device for them
  and they carry extra options.
- The ASIO page in the navigation controls two unrelated things at once. It
  shows the state of the **ASIO insert**: `AnyMixInsertASIO.dll`, its
  registration, and whether a host application loaded it (`AsioHostRunning`,
  which reads the shared mapping `kAsioMappingName` that this DLL also opens).
  And on the same page, line 2451, it shows the state of the **ASIO Link
  bridge**, `g_engine->AsioLinkStatus`, whose "ASIO Link Pro OK" text comes
  from the bridge this design removes. Those two share a page and nothing
  else; the insert DLL and the bridge are separate mechanisms.

## What was established after the first draft, and it overturned two assumptions

**The render/capture pairing is not the mechanism.** A first probe assumed any
render endpoint feeds a paired capture endpoint. Its first version read every
buffer as float 32 regardless of the endpoint's own mix format and so reported
a peak of zero everywhere; the corrected version asks each endpoint for its
format, and its control case (`Casque` loopback into `Casque`) reads back a
peak of 0.99, which validates the read path. With that control, rendering a
square wave into `Speakers 06`, `AnyMix Aux` and `Speakers 11` carries to
**no** VADPRO capture endpoint: 385-387 packets each, peak 0.0000 on all of
them. Packets arrive and are empty.

**The kernel driver that would have done it is not installed.**
`\\.\AnyMix` fails with `ERROR_FILE_NOT_FOUND`. So `WriteVirtualOutputs` and
`ReadVirtualInputs` in Engine.cpp, which send each mix over
`DeviceIoControl(kIoctlWriteCapture)`, are dead code: `WriteVirtualOutputs` is
never called anywhere, and the device it targets does not exist.

**What does work, and it is the bridge this design first set out to remove.**
The ASIO Link Pro driver is the router. A probe that drives its 16 output
channels with a square wave gets `AnyMix B1` back at peak 0.5078, while
`AnyMix B3` receives empty packets and the Realtek speakers receive nothing.
Then, end to end through the real engine: AUX routed to B1, and `AnyMix B1`
delivers 797 packets at peak 0.9964 while the engine renders 645 600 frames.
So `link.Push` at Engine.cpp:3140 already feeds B1..B5, and B1 is the driver's
first output pair.

## Approaches considered

**A. Route the B mixes into the capture endpoints by WASAPI rendering, and drop
the ASIO bridge.** The first hypothesis, written before the pairing was
measured. It is now disproved, see "The render/capture pairing is not the
mechanism" below: rendering into a VADPRO render endpoint feeds no capture
endpoint at all. Rejected, and the bridge must stay.

**B. Keep the ASIO bridge, which is already the mechanism that feeds B.**
Measured from end to end: with AUX routed to B1, `AnyMix B1` delivered 797
packets at peak 0.9964, and the engine rendered 645 600 frames. No code is
needed for B; the wiring exists. Trades off: the bridge must be understood and
left alone, and its ASIO4ALL backend is what leaks toward the speakers, which
is a configuration matter, not code.

**C. Suppress the B buses entirely and ship only A.** Would satisfy the A half
of the spec but abandon B, which the user wants. Rejected.

**Chosen: B.** It is what the measurement supports: B already works, so the work
is to stop what makes it noise, not to rebuild it.

## Calls made here (my proposals, not the user's decisions)

1. **The ASIO bridge stays.** The first draft removed it; the measurement above
   is why that was wrong. It is the only thing that feeds B1..B5.
2. **ASIO4ALL is not uninstalled by this change.** What leaks toward the
   speakers is its configuration, one checkbox in its panel, not code.
3. **The A lines get no new UI.** Selector and routing already exist; adding
   anything would duplicate them.
4. **The ASIO page leaves the navigation.** Its two halves are the insert DLL
   state and the bridge state; the bridge stays but the user has asked for the
   page hidden. Removing it from `navOrder` and from the name arrays hides it
   without deleting the insert mechanism.

## Decisions the user has made

1. **No default routing at all.** Mic 1 and Mic 2 are strips like the others
   and start silent. The user's words: "oui voila silence le micro est normal
   quand je clique sur A1 le son que sort le micro sort vers A1 meme chose
   pour le reste des A et les B".
2. **Hide the ASIO page.** "masque cet onglet asio aussi".

## What is left to the builder

- Set every strip's initial route mask to zero, Mic 1 and Mic 2 included.
- Drop the ASIO page from `navOrder`, `names` and `shortNames` so it cannot be
  reached. The insert DLL and its shared mapping are left alone; only the page
  that displayed them goes.
- Leave `LinkClient`, `link.Push` and `link.Start` untouched: they are what
  feeds B1..B5, now measured.
- Prove: tests still pass; an 87 s run with a tone shows no underruns and a
  worst interval at or below 18.3 ms; with AUX routed to B1, `AnyMix B1`
  delivers audio; with nothing routed, nothing sounds on any A line or B line.