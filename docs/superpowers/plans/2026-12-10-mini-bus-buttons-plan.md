# Mini Player Route Buttons Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Put a row of ten A1..B5 route buttons under each of the five mini player tracks, wired to the existing `ToggleRoute`, with the geometry shared and unit-tested.

**Architecture:** The mini player (`PaintMini`, `MiniProc` in `app/src/main.cpp`) is a separate popup window with its own hit-test ids. Track geometry moves into `app/include/UiMath.h` as pure functions with unit tests, so the paint, the fader drag and the new button hit areas cannot drift apart. Buttons read the same `g_strip[strip].route[bus]` the big mixer reads and call the same `ToggleRoute`, so no new state and no engine change.

**Tech Stack:** C++20, MSVC (BuildTools 18), Win32 + GDI+/Direct2D, package:test-free custom gate binary `build/anymix_test.exe`.

**Spec:** `docs/superpowers/specs/2026-12-10-mini-bus-buttons-design.md`

## Global Constraints

- All sources are cp1252. Any PowerShell edit must read and write with `[Text.Encoding]::GetEncoding(1252)`. UTF-8 writes corrupt every non-ASCII byte in tips and labels.
- Never `git add -A`. Four binaries under `build/` are deliberately dirty; add files by name.
- No audio or routing behaviour change. No new persisted format. `ToggleRoute` (app/src/main.cpp:4797) stays the single write path.
- Existing mini hit ids: 4181-4184 (modes, save), 5500-5504 (faders), 5510 (mute mic), 5511 (back). The new block must not collide.
- The gate must end at PASS=239 FAIL=0 (229 today plus the 10 new assertions).

## Review Focus

- Fader hit area drifting from the painted fader after the pitch change, so dragging changes the wrong strip's volume. Pinned by Task 1 (`MiniFaderTop`) plus the manual drag check in Task 4.
- Last route row overlapping the mute button at the new 508 px height. Pinned by Task 1's `MiniBusRowTop(4) + kMiniBusRowH <= 508 - 52`.
- New hit ids colliding with an existing mini id, so a route click fires a mode change. Pinned by Task 1's constant plus the grep step in Task 2.
- Route state set in the mini player invisible in the big mixer or lost on restart. Pinned by Task 3's leave-and-return and restart checks.
- Buttons drawn but inert (paint without click branch), or clickable but invisible (click without paint). Pinned by Task 2 alone leaving the app running and by Task 3's click test.

---

### Task 1: Mini track geometry becomes one tested source

**Files:**
- Modify: `app/include/UiMath.h` (append a mini-player block at the end, before the closing namespace comment)
- Modify: `app/src/test_uimath.cpp` (append assertions at the end of `RunUiMathTests`, line 55)
- Modify: `app/src/main.cpp:6381-6389` (delete `kMiniStripTop`, keep `kMiniW`, raise `kMiniH` to 508; `MiniSliderRect` takes the shared fader top)

**Interfaces:**
- Consumes: nothing new.
- Produces: `anymix::ui::kMiniStripTop` (102), `kMiniTrackPitch` (68), `kMiniTrackMargin` (16), `kMiniBusRowH` (20), `kMiniBusGap` (2), `kMiniBuses` (10), `MiniTrackTop(int)`, `MiniMeterTop(int)`, `MiniFaderTop(int)`, `MiniBusRowTop(int)`, `MiniBusButtonW(int width)`, `MiniBusButtonLeft(int bus, int width)`. Track block layout inside the 68 px pitch: label 0-20, meter 22-28, fader 32-44, route row 48-68.

- [ ] **Step 1: Write the failing test**

Append to `RunUiMathTests` in `app/src/test_uimath.cpp`:

```cpp
  Expect(anymix::ui::MiniTrackTop(0) == anymix::ui::kMiniStripTop,
         "MiniTrackTop starts at the first track");
  Expect(anymix::ui::MiniTrackTop(4) == 102 + 4 * 68,
         "MiniTrackTop places the fifth track at 374");
  Expect(anymix::ui::MiniTrackTop(4) + anymix::ui::kMiniTrackPitch == 442,
         "the fifth track block ends at 442");
  Expect(anymix::ui::MiniBusButtonW(320) == 27,
         "MiniBusButtonW fits ten buttons across a 320 px player");
  Expect(anymix::ui::MiniBusButtonLeft(0, 320) == 16,
         "MiniBusButtonLeft starts at the left margin");
  Expect(anymix::ui::MiniBusButtonLeft(9, 320) + anymix::ui::MiniBusButtonW(320) == 304,
         "the last button ends at the right margin");
  bool gapsEven = true;
  for (int bus = 1; bus < anymix::ui::kMiniBuses; ++bus) {
    const int gap = anymix::ui::MiniBusButtonLeft(bus, 320) -
                    (anymix::ui::MiniBusButtonLeft(bus - 1, 320) + anymix::ui::MiniBusButtonW(320));
    if (gap != anymix::ui::kMiniBusGap) {
      gapsEven = false;
    }
  }
  Expect(gapsEven, "the ten route buttons keep an even gap");
  Expect(anymix::ui::MiniBusRowTop(0) >= anymix::ui::MiniFaderTop(0) + 12,
         "the route row clears the fader knob");
  Expect(anymix::ui::MiniBusRowTop(0) + anymix::ui::kMiniBusRowH <=
             anymix::ui::MiniTrackTop(0) + anymix::ui::kMiniTrackPitch,
         "the route row stays inside its track block");
  Expect(anymix::ui::MiniBusRowTop(4) + anymix::ui::kMiniBusRowH <= 508 - 52,
         "the last route row clears the mute button");
```

- [ ] **Step 2: Run it to make sure it fails**

Run: `cmd /c build\tmp_tests.bat` then `.\build\anymix_test.exe`
Expected: build fails on `MiniTrackTop` undeclared, or the gate reports the 10 new names as FAIL. Either way the new names must appear before Step 3.

- [ ] **Step 3: Implement the geometry block in `app/include/UiMath.h`**

Append before the closing `}  // namespace anymix::ui`:

```cpp
// Mini player track block, shared by paint, fader drag and hit test so the
// three cannot drift. Inside the pitch: label row 0-20, level meter 22-28,
// fader 32-44 (the knob is 12 tall), route row 48-68.
inline constexpr int kMiniStripTop = 102;
inline constexpr int kMiniTrackPitch = 68;
inline constexpr int kMiniTrackMargin = 16;
inline constexpr int kMiniBusRowH = 20;
inline constexpr int kMiniBusGap = 2;
inline constexpr int kMiniBuses = 10;

inline int MiniTrackTop(int track) { return kMiniStripTop + track * kMiniTrackPitch; }
inline int MiniMeterTop(int track) { return MiniTrackTop(track) + 22; }
inline int MiniFaderTop(int track) { return MiniTrackTop(track) + 32; }
inline int MiniBusRowTop(int track) { return MiniTrackTop(track) + 48; }
inline int MiniBusButtonW(int width) {
  const int usable = width - kMiniTrackMargin * 2;
  return std::max(8, (usable - kMiniBusGap * (kMiniBuses - 1)) / kMiniBuses);
}
inline int MiniBusButtonLeft(int bus, int width) {
  return kMiniTrackMargin + bus * (MiniBusButtonW(width) + kMiniBusGap);
}
```

Then in `app/src/main.cpp:6381-6390`: delete the local `constexpr int kMiniStripTop = 102;`, set `constexpr int kMiniH = 508;` with a comment that it is `MiniTrackTop(5) + 14 + 36 + 16`, and rewrite `MiniSliderRect` so the slider rect is `R(16, anymix::ui::MiniFaderTop(index), std::max(40, width - 32), 12)`. `MiniSliderRect` is used by both paint and drag, so it must be the only place the fader y comes from.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `cmd /c build\tmp_tests.bat` then `.\build\anymix_test.exe`
Expected: `PASS=239 FAIL=0`.

- [ ] **Step 5: Commit**

```bash
git add app/include/UiMath.h app/src/test_uimath.cpp app/src/main.cpp
git commit -m "Give the mini player track geometry one tested source"
```

---

### Task 2: Paint the route row in the mini player

**Files:**
- Modify: `app/src/main.cpp:6481-6517` (the strip loop in `PaintMini`)
- Modify: `app/src/main.cpp:6379` (add `constexpr int kMiniRouteBase = 5600;` next to `kMiniOrder`)

**Interfaces:**
- Consumes: Task 1's geometry functions.
- Produces: hot ids `kMiniRouteBase + track * 10 + bus` for 5600..5649, registered through `AddHot` during `PaintMini`.

- [ ] **Step 1: Confirm the id block is free**

Run: `git grep -n "5600\|56[0-9][0-9]" -- app/src`
Expected: no hit id in that range. If one exists, move `kMiniRouteBase` and say so in the commit.

- [ ] **Step 2: Rewrite the strip loop in `PaintMini`**

Replace `const int y = kMiniStripTop + i * 48;` with `const int y = anymix::ui::MiniTrackTop(i);`. Point the icon, label, dB text and the VU rect (`y + 22`) at `anymix::ui::MiniMeterTop(i)`. Leave the fader block as it is: it reads `MiniSliderRect`, which Task 1 moved. After the fader and before `AddHot` for the slider, draw the route row:

```cpp
    for (int bus = 0; bus < anymix::kBuses; ++bus) {
      const int bw = anymix::ui::MiniBusButtonW(w);
      RECT btn = R(anymix::ui::MiniBusButtonLeft(bus, w), anymix::ui::MiniBusRowTop(i), bw,
                   anymix::ui::kMiniBusRowH);
      DrawButton(g, btn, anymix::kBusNames[bus], g_strip[strip].route[bus],
                 bus < anymix::kPhysicalBuses ? pal.accent : pal.solo, pal,
                 g_miniHover == kMiniRouteBase + i * anymix::kBuses + bus, 9.f);
      wchar_t tip[64];
      wsprintfW(tip, L"Route %s to %s.", StripLabel(strip), anymix::kBusNames[bus]);
      AddHot(btn, kMiniRouteBase + i * anymix::kBuses + bus, tip);
    }
```

- [ ] **Step 3: Build and look at it**

Run: `cmd /c build_msvc.bat`
Expected: `Build ok (MSVC)`. Launch `build\AnyMix.exe`, click the mini button, and confirm: a row of ten buttons under each of the five tracks, A row blue, B row purple, and no row touching the fader knob above or the mute button below.

- [ ] **Step 4: Commit**

```bash
git add app/src/main.cpp
git commit -m "Draw the A1..B5 route row under every mini player track"
```

---

### Task 3: Make the route row answer clicks

**Files:**
- Modify: `app/src/main.cpp:6639-6663` (`WM_LBUTTONDOWN` in `MiniProc`)

**Interfaces:**
- Consumes: Task 2's hot ids, the existing `ToggleRoute(int strip, int bus)` and `kMiniOrder`.
- Produces: nothing new; clicking a mini route button now toggles the same state the big mixer toggles.

- [ ] **Step 1: Add the click branch**

In `MiniProc`'s `WM_LBUTTONDOWN`, after the `id == 5511` branch and before `id == 4181`:

```cpp
      } else if (id >= kMiniRouteBase && id < kMiniRouteBase + 5 * anymix::kBuses) {
        const int track = (id - kMiniRouteBase) / anymix::kBuses;
        const int bus = (id - kMiniRouteBase) % anymix::kBuses;
        if (track >= 0 && track < 5) {
          ToggleRoute(kMiniOrder[track], bus);
          InvalidateRect(window, nullptr, FALSE);
        }
      } else if (id == 4181) {
```

- [ ] **Step 2: Build**

Run: `cmd /c build_msvc.bat`
Expected: `Build ok (MSVC)`.

- [ ] **Step 3: Verify in the running app**

Run `build\AnyMix.exe`, open the mini player, then:
1. Click `A1` under GAME: it lights. Click again: it goes dark.
2. Click `B2` under MIC: it lights. Leave the mini player (top-left icon). The big mixer's GAME strip shows the same A1 lit and the MIC strip the same B2 lit.
3. In the big mixer, toggle that MIC B2 off, go back to the mini player: the button is dark.
4. Close AnyMix, relaunch, open the mini player: the routes you left on are still on (registry save through `ToggleRoute`).
5. Drag each fader in the mini player and confirm the volume follows the pointer (proves `MiniSliderRect` still lines up).

- [ ] **Step 4: Commit**

```bash
git add app/src/main.cpp
git commit -m "Route a mini player track from its own A1..B5 row"
```

---

### Task 4: Whole-branch verification

**Files:** none. Read-only checks plus the release rebuild.

**Interfaces:**
- Consumes: Tasks 1-3.

- [ ] **Step 1: Run the full gate from the repo root**

Run: `.\build\anymix_test.exe` from `C:\AnyProject\AnyMix`
Expected: `PASS=239 FAIL=0`, including `TestHardware` reaching `ALL PASSED` with a non-empty WAV.

- [ ] **Step 2: Rebuild the binary the user runs and check it is fresh**

Run: `cmd /c build_msvc.bat`, then compare `build\AnyMix.exe` timestamp and sha256 before and after. A stale binary has already produced two false conclusions in this project.

- [ ] **Step 3: Regression run on the release binary**

Launch `build\AnyMix.exe` five times in a row. Each must stay alive past 30 s (no crash), with nothing routed by default (the silent-default model from `1f8e02a` still holds).

- [ ] **Step 4: Leave the tree as it was**

Run: `git checkout -- build/audio_diagnostics.txt build/audio_cycles.csv build/mix_sync.csv 2>$null`
Expected: `git status --porcelain` shows only the three source files from Tasks 1-3 and the plan/spec docs.