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

## What is left to establish before writing the code (hypothesis)

Hypothesis, not yet measured: the VADPRO driver pairs each render endpoint
with a capture endpoint. Eleven render endpoints "Speakers 06..16" and eleven
capture endpoints "Mix 06..16" are visible in the endpoint list, alongside the
five "AnyMix Game..Add" render endpoints and the five "AnyMix B1..B5" capture
endpoints: sixteen each way.

If that pairing holds, feeding the capture endpoint "AnyMix B1" means opening
the render endpoint it is paired with and rendering the B1 mix into it. The
pairing is not assumed; it is to be established with a throwaway probe that
renders a recognizable signal into each candidate render endpoint in turn and
reports which capture endpoint receives it. Only after that does the code get
written. This is the one unknown of the design, and it is cheap to settle.

## Approaches considered

**A. Route the B mixes into the capture endpoints, and drop the ASIO bridge.**
Remove the `link.Push` bridge entirely and write each B mix into the render
endpoint paired with that B capture endpoint. Result: B becomes exactly what
the spec describes, and the permanent sound in the speakers stops because the
bridge no longer exists. Trades off: the bridge is gone, so a DAW can no
longer receive the mix over ASIO. Measured: nothing on this machine uses that
bridge today.

**B. Keep the bridge, route B to capture as well.** Both paths alive, the
bridge fed only if something is routed to a B. Trades off: two mechanisms for
one bus, the permanent-speaker noise returns the moment anything is routed to
a B, and the user's model gets a second rule to learn. Rejected: it works
against why the user wants this.

**C. Re-point the bridge at a silent endpoint and do nothing in code.** Zero
code. Rejected: it does not give the model, and if an A line ever fails to
open the user has no sound anywhere.

**Chosen: A.** It is the only one that produces exactly the described model
and removes the noise at its source, and nothing measured uses the bridge.

## Calls made here (my proposals, not the user's decisions)

1. **Mic 1 and Mic 2 keep their default route to A1.** Otherwise a user who
   plugs in a microphone hears nothing, which reads as a fault. If the user
   prefers strict silence until something is routed, that is one line to
   change later.
2. **The ASIO bridge is removed, not disabled behind a setting.** A setting
   that nobody switches would keep a code path that leaks audio.
3. **ASIO4ALL is not uninstalled by this change.** The code change is
   reversible; uninstalling system software is not. It becomes unused, and the
   user can remove it afterwards.
4. **The A lines get no new UI.** Selector and routing already exist; adding
   anything would duplicate them.
5. **The ASIO page leaves the navigation.** Its two halves are the insert DLL
   state and the bridge state; the bridge is gone, and the user has asked for
   the page hidden. Removing it from `navOrder` and from the name arrays hides
   it without deleting the insert mechanism.

## Decisions the user has made

1. **No default routing at all.** Mic 1 and Mic 2 are strips like the others
   and start silent. The user's words: "oui voila silence le micro est normal
   quand je clique sur A1 le son que sort le micro sort vers A1 meme chose
   pour le reste des A et les B".
2. **Remove the bridge.** "oui supprime le pont".
3. **Hide the ASIO page.** "masque cet onglet asio aussi".

## What is left to the builder

- Settle the render/capture pairing with a throwaway probe, then delete it.
- Open the five paired render endpoints once, off the audio thread (the same
  worker that now opens the A lines), and adopt them, so no Initialize ever
  runs on the render thread.
- Feed each B mix to its endpoint from the existing per-block mix, using the
  existing per-bus route mask, with no per-block allocation or locking.
- Remove the bridge and the modules that only served it: `LinkClient`,
  `link.Push`, `link.Start`, and the status text that only described it.
- Drop the ASIO page from `navOrder`, `names` and `shortNames` so it cannot be
  reached. The insert DLL and its shared mapping are left alone; only the page
  that displayed them goes.
- Set every strip's initial route mask to zero, Mic 1 and Mic 2 included.
- Prove: tests still pass; an 87 s run with a tone shows no underruns and a
  worst interval at or below 18.3 ms; B1 selected as a microphone in another
  application receives audio; nothing sounds when nothing is routed.