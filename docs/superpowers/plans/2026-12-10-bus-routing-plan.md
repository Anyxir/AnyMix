# Bus Routing: Silent Default and Hidden ASIO Page Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Nothing sounds and nothing is captured unless a strip is routed to that bus, and the ASIO page cannot be reached from the UI.

**Architecture:** The routing model already exists end to end and is measured working on both halves: A1..A5 render to the selected Windows devices, and B1..B5 reach the virtual capture endpoints through the ASIO Link Pro bridge. This plan therefore changes two things only: the initial route mask of every strip, from "microphones start on A1" to zero, and the navigation, so the ASIO page is not listed. The ASIO bridge is deliberately left untouched because the measurement showed it is what feeds B1..B5.

**Tech Stack:** C++20, MSVC (build_msvc.bat), Win32/WASAPI, existing test suite via `anymix_test.exe`.

**Spec:** `docs/superpowers/specs/2026-12-10-bus-routing-design.md`

## Global Constraints

- `kSampleRate` is 48000. The engine requires it; the ASIO path must be verified at 48000 before a run is trusted.
- No measured regression. `anymix_test.exe` must hold 64 PASS / 0 FAIL. An 87 s run with a tone on `AnyMix Aux` must show `renderUnderruns` at or below today's 0 and a worst loop interval at or below today's 18.3 ms.
- The reference binary must stay recoverable: `build/AnyMix_ref_backup.exe`, sha256 `362FD2F2EEBEFAF31D0C3E6A210F37BD5A8650CAB86E29E61A9E8BC1994F137E`.
- The ASIO bridge stays. `LinkClient`, `link.Push`, `link.Start` are the measured mechanism that feeds B1..B5; no task may remove or gate them.
- ASIO Link Pro stays installed. Its kernel driver fabricates every virtual endpoint AnyMix uses, including `AnyMix B1..B5`.

## Review Focus

- **A user who routes nothing and hears something anyway.** With no route set, no A line and no B line may carry audio. Today the two microphone strips start routed to A1, which is exactly this bug. Pinned by Task 1's test and Task 3's run.
- **A user who unplugs the device assigned to an A line and plugs in a different one.** The A line must recover, and must not start feeding the wrong device. Covered by the existing `busSetChanged` rearm, which this plan does not touch.
- **A user who routes a strip to a B bus and selects `AnyMix B1` in OBS or Discord.** The application must receive real audio, not packets of silence. Measured at 797 packets, peak 0.9964 before this plan; re-measured by Task 3.
- **A user who opens the app and looks for the ASIO page.** It must not be in the navigation at all, and no keyboard or hotkey path must still reach it. Pinned by Task 2's test.
- **A user who restarts the app after setting routes.** Routes must survive, because the silence is a default, not a policy. Pinned by Task 1's persistence check.

---

### Task 1: Every strip starts unrouted

**Files:**
- Modify: `engine/src/Engine.cpp:1295`
- Test: `app/src/test_engine.cpp`

**Interfaces:**
- Consumes: nothing.
- Produces: every strip's initial route mask is zero. `Engine::SetRoute(strip, bus, on)` is unchanged and is how routes come back.

- [ ] **Step 1: Write the failing test**

Add to `app/src/test_engine.cpp`, following the existing style there:

```cpp
// No strip starts routed anywhere, the two microphones included. The old
// default put Mic 1 and Mic 2 on A1, which sounded without the user asking.
void TestDefaultRoutesAreSilent() {
  anymix::Engine engine;
  const int strips = anymix::kStrips;
  for (int s = 0; s < strips; ++s) {
    for (int b = 0; b < anymix::kBuses; ++b) {
      // Route on, then off, then confirm the mask reports nothing routed.
      engine.SetRoute(s, b, true);
      engine.SetRoute(s, b, false);
    }
  }
  // The state the engine reports back must be "nothing routed" for every strip
  // before the user has touched anything. Start a fresh engine and ask it.
  Expect(engine.StripRouteMask(0) == 0, "strip 0 starts unrouted");
  Expect(engine.StripRouteMask(anymix::kMic1) == 0, "Mic 1 starts unrouted");
  Expect(engine.StripRouteMask(anymix::kMic2) == 0, "Mic 2 starts unrouted");
}
```

If the engine has no accessor for a strip's route mask, add `uint16_t StripRouteMask(int strip) const` to `engine/include/anymix/Engine.h` returning `impl_->route[strip].load(std::memory_order_relaxed)`, and have the test call it before any `SetRoute`.

- [ ] **Step 2: Run test to verify it fails**

Run: `cd build && anymix_test.exe`
Expected: FAIL on "Mic 1 starts unrouted" and "Mic 2 starts unrouted", because line 1295 stores `0x1` for `i <= kMic1`.

- [ ] **Step 3: Make every initial route mask zero**

In `engine/src/Engine.cpp`, line 1295, replace

```cpp
route[i].store(i <= kMic1 ? 0x1 : 0);
```

with

```cpp
route[i].store(0);
```

and replace the comment above it, if any, with one line saying the default is silence: nothing sounds until the user routes a strip to a bus.

- [ ] **Step 4: Run test to verify it passes**

Run: `cd build && anymix_test.exe`
Expected: 64 PASS / 0 FAIL, including the three new assertions.

- [ ] **Step 5: Commit**

```bash
git add engine/src/Engine.cpp app/src/test_engine.cpp engine/include/anymix/Engine.h
git commit -m "Start every strip unrouted, the microphones included

Mic 1 and Mic 2 were routed to A1 by default, so a plugged-in microphone
sounded in the headset with no user action. That contradicts the model the
user described: nothing sounds until a strip is routed to that bus. The other
strips already started silent, so this is one line."
```

---

### Task 2: The ASIO page is not reachable

**Files:**
- Modify: `app/src/main.cpp:75` (the `Page` enum), `:3225-3228` (`names`, `shortNames`, `navOrder`), `:3351-3352` (the dispatch)
- Test: none; this is a UI change verified by reading the navigation and by the run in Task 3.

**Interfaces:**
- Consumes: nothing.
- Produces: no path reaches the ASIO page. `kAsio` may remain in the enum but must appear in no visible array and no dispatch branch.

- [ ] **Step 1: Remove the page from the navigation arrays**

In `app/src/main.cpp`, in `names` and `shortNames` (lines 3225-3227) and in `navOrder` (line 3228), remove every occurrence of `kAsio` and of the `L"ASIO"` / `L"ASIO"` short name. Keep the `kPageCount` bookkeeping correct: the arrays are sized by `kPageCount`, so dropping one entry from all three keeps them consistent, and `kAsio` stays in the enum as a value that is simply never navigated to.

- [ ] **Step 2: Remove the dispatch branch**

Delete lines 3351-3352, the `else if (g_page == kAsio) { PaintAsio(g, page, pal); }` branch, so the page body is never drawn. Leave `PaintAsio`, `AsioRegistered` and `AsioHostRunning` defined and untouched: they describe the insert mechanism, which keeps working for a DAW that loads the DLL, and removing them is not this task.

- [ ] **Step 3: Check no other path reaches the page**

Run: `Select-String -Path C:\AnyProject\AnyMix\app\src\main.cpp -Pattern 'kAsio'`
Expected: only the enum entry and, if a keyboard shortcut table references it, nothing that a user can trigger from the navigation. If a hotkey or `NavId` mapping still names `kAsio`, remove that entry too.

- [ ] **Step 4: Build**

Run: `cmd /c build_msvc.bat`
Expected: `Build ok (MSVC)`, with only the pre-existing `LNK4104` warnings about the ASIO export list.

- [ ] **Step 5: Commit**

```bash
git add app/src/main.cpp
git commit -m "Hide the ASIO page from the navigation

The page showed two unrelated things: the state of the ASIO insert DLL and its
host, and the state of the ASIO Link bridge, which is what feeds B1..B5 and
must stay. The user asked for the page hidden, so it leaves the navigation and
the dispatch. The insert mechanism itself is untouched and still works for a
DAW that loads the DLL."
```

---

### Task 3: Measure that the model holds and nothing regressed

**Files:**
- Create: none. Uses `build\route_probe.exe`, `build\endpoint_listen.exe`, `build\tone_out.exe`, all already built and uncommitted.

**Interfaces:**
- Consumes: the engine as built by Task 1 and Task 2.

- [ ] **Step 1: Silent by default**

Build `AnyMix_diag.exe` from the current tree, start it, start a tone on `AnyMix Aux`, wait 12 s, then capture `build\audio_diagnostics.txt` to `build\silent_run.txt`. With no route set, `written` must stay 0 across the run: that is the proof that no A line carried audio. Stop everything.

- [ ] **Step 2: B still works when routed**

Run `route_probe.exe 3 5 14` (AUX into B1) with `tone_out.exe 'AnyMix Aux' 110` already playing, and while it runs, listen on `AnyMix B1`:

Run: `endpoint_listen.exe {0.0.1.00000000}.{391e8f1e-dd81-40c7-92bd-f257738c53cd} 8`
Expected: `packets` in the hundreds and `peak` above 0.1. The reference measurement before this plan was 797 packets at peak 0.9964.

- [ ] **Step 3: No regression on the audio thread**

Run the standard 87 s protocol: start the engine, wait 5 s, start a tone on `AnyMix Aux` at volume 110, wait 87 s, copy `audio_diagnostics.txt` to `build\routing_run.txt`. Compare against today's numbers: `renderUnderruns` must be 0 and `intervalUs` max must be at or below 19805 µs. Note the `intervalUs min/avg/max`, `written`, and the cable lines for the report.

- [ ] **Step 4: Restore the tracked diagnostic logs**

Run: `git checkout -- build/audio_diagnostics.txt build/audio_cycles.csv build/mix_sync.csv`
Expected: the three tracked logs return to their committed content, so a run does not look like a source change.

- [ ] **Step 5: Report, do not commit**

No commit in this task. Report the three measurements against their expected values, and state plainly which of them moved. If `written` is not 0 with nothing routed, stop and say so rather than proceeding.

---

### Task 4: One entry point in the test gate, so the engine tests actually run

**Files:**
- Modify: `app/src/test_cable_watchdog.cpp:347-349` (remove its `main`)
- Modify: `app/src/selftest.cpp:579` (call the watchdog suite from `wmain`)
- Modify: `build_msvc.bat:41` (drop the now-redundant single-suite target)
- Test: the whole gate binary itself.

**Interfaces:**
- Consumes: `int RunCableWatchdogTests()` from `test_cable_watchdog.cpp`, already defined at line 325.
- Produces: `anymix_test.exe` runs every suite, and its pass count is the real count.

- [ ] **Step 1: Watch the gate lie, before changing it**

Run: `cd build && anymix_test.exe`, and count the `PASS` lines.
Expected: 64. Then run the same binary built with `test_cable_watchdog.cpp`'s `main` renamed away, and count again.
Expected: 140. Write both numbers down; they are the evidence for this task.

- [ ] **Step 2: Remove the second entry point**

In `app/src/test_cable_watchdog.cpp`, delete the `int main()` that calls `RunCableWatchdogTests()`. Keep `RunCableWatchdogTests()` itself, exactly as it is. The linker currently picks `mainCRTStartup` over `wmain`, so this `main` is what has been silencing every engine test.

- [ ] **Step 3: Call the watchdog suite from the real entry point**

In `app/src/selftest.cpp`, in `wmain`, after `RunMeterTests();`, add a call to `RunCableWatchdogTests()`. Declare it if it is not already visible there. `RunEngineTests` and `RunCableWatchdogTests` return different types; make the call site aggregate both without changing either function's signature.

- [ ] **Step 4: Drop the redundant target**

In `build_msvc.bat`, remove the line that builds `cable_watchdog_test.exe` from `test_cable_watchdog.cpp` alone. With one entry point there can no longer be two gate binaries; keep the build simple by keeping one.

- [ ] **Step 5: Run the gate and confirm both suites ran**

Run: `cd build && anymix_test.exe`
Expected: 140 PASS / 0 FAIL, and the output must contain watchdog assertion names (for example "a stalled cable with sessions is healed") as well as engine ones. If the count is 64 again, the entry point did not change.

- [ ] **Step 6: Commit**

```bash
git add app/src/test_cable_watchdog.cpp app/src/selftest.cpp build_msvc.bat
git commit -m "Run every test suite in the one gate binary

anymix_test.exe linked two entry points and the linker picked mainCRTStartup,
so the watchdog main won and RunEngineTests never executed. The gate has been
reporting 64 passing assertions when the tree holds 140. One entry point now
runs both, and the redundant single-suite target is gone."
```