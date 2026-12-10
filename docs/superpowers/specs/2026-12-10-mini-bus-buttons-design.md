# Mini player: A1..B5 route buttons under every track

Date: 2026-12-10
Branch: fix/audio-loopback-feed
Status: approved in conversation (height 408 -> 508 px accepted)

## Intent and the why

The mini player shows five faders and a mic mute. Routing a strip to an
output currently requires leaving the mini player for the big mixer. The
user wants the route buttons visible and clickable in the mini player, so
routing happens where the levels are watched. Target look: the mockup
attached to the request (buttons under every track, labelled A1..B5, ten
per row).

## Goals

- One row of ten route buttons under each of the five mini tracks
  (GAME, CHAT, MUSIC, AUX, MIC).
- Clicking a button has exactly the same effect as clicking it in the big
  mixer or pressing 1..5 in the mixer: toggle, engine call, registry save.
- Hover highlight like the other mini buttons.
- No audio or routing behaviour change. No new state. No engine change.

## Non-goals

- No new bus, no new routing rule, no change to the default-silent model.
- No rework of the big mixer page, the routing page or the matrix page.
- No keyboard shortcuts in the mini player (the existing ones stay).
- No tooltip window in the mini player: it has none today and the mockup
  shows none. Tips are still recorded in g_hot for consistency.

## Constraints

- Shared state only: `g_strip[strip].route[bus]` is already mirrored to the
  engine by `PushStrip` and saved by `SaveRoutes`. The mini player must
  reuse `ToggleRoute` so a click in one window shows up in the other after
  a repaint, and survives a restart.
- The mini player is a separate popup window with its own hit-test ids.
  Taken ranges: 4181-4184 (modes, save), 5500-5504 (faders), 5510 (mute
  mic), 5511 (back to the big mixer). The new block must not collide.
- Mini geometry is constants only (kMiniW, kMiniH, kMiniStripTop, pitch).
  Only the position of the popup is persisted, never its size, so growing
  the height is safe.
- `MiniSliderRect` is used by both paint and drag; the fader hit area must
  follow the new pitch or the volume drag drifts.

## Approaches

1. Reuse `ToggleRoute` from the mini click handler (chosen).
   Adds a paint loop and one click branch. Zero audio risk. The saved
   registry blob stays the single format both windows write.
2. Route the mini click through `OnClick` (the main window dispatcher).
   `OnClick` assumes main-window ids and state (g_page, g_drag, focus);
   reusing it from the popup would couple the two windows. Rejected.
3. A separate mini-only route model with its own save file.
   Two sources of truth for the same bits. Rejected.

## How it gets made

- New hot ids: 5600 + track*10 + bus, so 5600..5649. Verified unused.
- Geometry: strip pitch 48 -> 68 px; kMiniH 408 -> 508 px. Track block
  keeps label row, level meter and fader, then adds a 22 px button row.
- Buttons: `anymix::kBusNames[bus]` full label (A1..B5), 27 px wide with
  2 px gaps, `DrawButton` at 9 pt, `pal.accent` for A row and `pal.solo`
  for B row, matching the big mixer convention. Hover via `g_miniHover`.
- Click: `ToggleRoute(kMiniOrder[track], bus)` in `MiniProc`
  `WM_LBUTTONDOWN`, then invalidate.
- `MiniSliderRect` takes the new pitch.

## What is left to the builder

- Exact per-block offsets inside the 68 px pitch (label, meter, fader,
  button row) so nothing overlaps and the mute button stays clear.
- Build both binaries, run the 229-assertion gate, then verify by hand:
  launch AnyMix, open the mini player, route and unroute a strip, leave
  mini and confirm the big mixer shows the same state, restart AnyMix and
  confirm the routes persisted.