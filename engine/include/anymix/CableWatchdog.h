#pragma once

// Loopback cable watchdog: the decision, separated from its I/O.
//
// A WASAPI loopback capture client can stop receiving packets while every call
// keeps returning S_OK: the endpoint gets invalidated, or the shared buffer is
// handed to another client. The engine cannot see that from the client itself,
// because WasapiEnd::open never goes back to false, so nothing revisits the
// cable and the strip is fed silence forever.
//
// This header holds only the decision. It performs no COM and reads no clock of
// its own, so the whole policy can be exercised without touching an audio
// device. Engine.cpp supplies the probe and the action; the test supplies its
// own, which is what makes the behaviour provable.
//
// A cable that has delivered no packet for this long while its endpoint still
// has a foreign render session actively started is declared dead: that pairing
// is the only signal that separates a broken client from a silent source. The
// peak meter cannot be used: ASIOVADPRO drives it from what a loopback client
// consumes, so it reads zero exactly when it is needed.
//
// "Foreign" and "actively started" both matter, and the session list alone
// supplies neither. Every endpoint carries a resident system session
// (pid 0) and AnyMix's own loopback capture client shows up as an active
// session on every cable it holds open, so a raw session count is at least one
// on every endpoint at all times and would declare every silent cable dead.
// Measured on this machine: four idle cables reported sessions=2..4 with zero
// of them an external renderer, and the watchdog healed them 15 times each in
// 87 s, each heal reopening up to four endpoints on the audio thread.
//
// Recovery is a race against the driver, not a guarantee. ASIOVADPRO only feeds
// an already-open loopback with render clients that start after it, so a cable
// opened while a client was already playing stays dead until the driver re-wires
// the stream. Reopening the capture client is the one lever the engine has, and
// it is a quiet one: it touches nothing the application renders into.
//
// A reopen clears the strip's ring, so it is audible. That is why recovery is
// budgeted: a short burst of attempts is enough to win the race, and if it does
// not land, retrying forever only grates on a strip that may not even be
// audible yet, so the cable goes quiet for a while and comes back later.

#include "anymix/Types.h"

#include <cstdint>

namespace anymix {

// Diagnostics thread cadence. Every watchdog step advances the stall by one
// tick, so a stall threshold is expressed in ticks.
constexpr uint32_t kCableTickMs = 500;
constexpr uint32_t kCableStallMs = 2000;
constexpr uint32_t kCableHealCooldownMs = 2000;
constexpr uint32_t kCableHealMaxTries = 5;
constexpr uint32_t kCableRestMs = 30000;

// Number of foreign render sessions actively started on an endpoint, or -1 when
// the probe fails. The watchdog only asks for this once it has decided the
// cable is worth looking at, so a failed probe must be distinguishable from
// "no sessions".
using CableSessionProbe = int (*)(const wchar_t* id);

// WASAPI AudioSessionState, spelled as a plain number so this header stays
// free of Windows headers. 1 is AudioSessionStateActive.
constexpr uint32_t kSessionStateActive = 1;

// Whether one enumerated audio session proves that somebody other than AnyMix
// is rendering into the endpoint.
//
// `state` is the session's AudioSessionState, `pid` its process id (0 for the
// resident system session) and `selfPid` this process. A session that is not
// active proves nothing: a paused or closed client still lists, and it is
// exactly the case where no packets arrive because nobody is playing. Our own
// session proves nothing either: it is the loopback capture client this very
// cable holds open, so counting it would make every open cable look fed.
inline bool SessionMeansRenderer(uint32_t state, uint32_t pid, uint32_t selfPid) {
  return state == kSessionStateActive && pid != selfPid;
}

// What the engine already knows about one cable.
struct CableWatchState {
  uint64_t lastPacket = 0;    // loopPacket value seen at the previous step
  uint32_t stallMs = 0;       // time since the last delivered packet
  uint32_t healTries = 0;     // attempts spent in the current burst
  uint64_t lastHealMs = 0;    // tick of the last heal, 0 when never healed
  int sessionsSeen = 0;       // last probe result, carried through untouched
};

// What the engine must do as a result of one step.
struct CableWatchStep {
  bool heal = false;       // consume the cable: close it and let it reopen
  bool probed = false;     // the probe ran, so sessionsSeen is meaningful
  int sessionsSeen = 0;    // probe result, or -1 when the probe failed
  uint32_t stallMs = 0;
  uint32_t healTries = 0;
  uint64_t lastHealMs = 0;
};

// Advances one cable's watchdog by a single tick.
//
// `packetsNow` is the current cumulative packet count, `state` what was retained
// at the previous tick, `now` the current tick in milliseconds, and `probe` the
// session probe. The probe is called at most once and only when the gates let
// the step through, exactly as the engine's own loop does.
inline CableWatchStep StepCableWatchdog(uint64_t packetsNow, const CableWatchState& state,
                                        uint64_t now, const wchar_t* id,
                                        CableSessionProbe probe) {
  CableWatchStep step;
  step.stallMs = state.stallMs + kCableTickMs;
  step.healTries = state.healTries;
  step.lastHealMs = state.lastHealMs;
  step.sessionsSeen = state.sessionsSeen;

  // A cable that just delivered is healthy. Reset and stop: no probe, no heal,
  // and the attempt budget is spent because the cable is fine from here on.
  if (packetsNow != state.lastPacket) {
    step.stallMs = 0;
    step.healTries = 0;
    return step;
  }

  // Out of budget: the race did not land within a few attempts, so stop. The
  // rest period is the only thing that arms the cable again, and when it elapses
  // the stall counter is reset to the threshold so the very next step probes.
  if (state.healTries >= kCableHealMaxTries) {
    if (state.lastHealMs != 0 && now - state.lastHealMs >= kCableRestMs) {
      step.healTries = 0;
      step.stallMs = kCableStallMs;
    } else {
      return step;
    }
  } else if (step.stallMs < kCableStallMs ||
             (state.lastHealMs != 0 && now - state.lastHealMs < kCableHealCooldownMs)) {
    return step;
  }

  // One probe per step, and only once the gates above have let the step through.
  step.probed = true;
  const int sessions = probe(id);
  step.sessionsSeen = sessions;
  if (sessions > 0) {
    // The endpoint is being rendered into, so a silent cable is a dead client
    // and not a silent source. Reopening it is the only lever the engine has;
    // it deliberately takes no other action on the endpoint.
    step.heal = true;
    step.healTries += 1;
    step.stallMs = 0;
    step.lastHealMs = now;
  }
  return step;
}

}  // namespace anymix