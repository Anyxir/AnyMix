// Deterministic tests for the loopback cable watchdog decision.
//
// These exercise StepCableWatchdog, the exact function Engine.cpp runs on its
// diagnostics thread. No audio device, no COM, no clock: the session probe and
// the time are injected, so a failure here means the policy changed, not that
// the machine was busy.
//
// What is deliberately NOT claimed here: that a reopen actually recovers audio.
// That needs a running engine on real endpoints and is verified separately.
#include "anymix/CableWatchdog.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Expect(bool cond, const char* name) {
  if (!cond) {
    std::printf("FAIL %s\n", name);
    ++g_failures;
  } else {
    std::printf("PASS %s\n", name);
  }
}

// Probe stub. The value is whatever the current case wants to model.
int g_probeSessions = 2;
int ProbeStub(const wchar_t* /*id*/) {
  return g_probeSessions;
}

int ProbeFailStub(const wchar_t* /*id*/) {
  return -1;
}

using anymix::CableWatchState;
using anymix::CableWatchStep;
using anymix::kCableHealCooldownMs;
using anymix::kCableHealMaxTries;
using anymix::kCableRestMs;
using anymix::kCableStallMs;
using anymix::kCableTickMs;
using anymix::StepCableWatchdog;

// A tick counter that advances by exactly the diagnostics thread cadence, so a
// case can run a realistic sequence of steps without depending on wall time.
constexpr uint64_t kBase = 1000000;

// ---------------------------------------------------------------------------
// Stall threshold
// ---------------------------------------------------------------------------

// The stall counter advances one tick per step and the cable is only eligible
// once it reaches the threshold. Anything below stays untouched.
void TestStallThreshold() {
  CableWatchState s{};
  s.lastPacket = 0;
  for (uint32_t i = 1; i * kCableTickMs < kCableStallMs; ++i) {
    CableWatchStep step = StepCableWatchdog(0, s, kBase + i * kCableTickMs, L"id", &ProbeStub);
    Expect(!step.probed, "below the stall threshold the endpoint is not probed");
    Expect(!step.heal, "below the stall threshold nothing is healed");
    s.stallMs = step.stallMs;
  }
  Expect(s.stallMs + kCableTickMs >= kCableStallMs, "the stall counter reaches the threshold");
  CableWatchStep step = StepCableWatchdog(0, s, kBase + kCableStallMs, L"id", &ProbeStub);
  Expect(step.probed, "at the threshold the endpoint is probed");
  Expect(step.heal, "at the threshold the cable is healed");
}

// ---------------------------------------------------------------------------
// Healthy cable
// ---------------------------------------------------------------------------

// A cable that just delivered is left completely alone, and any attempt budget
// it had spent is written off.
void TestHealthyCableIsLeftAlone() {
  CableWatchState s{};
  s.lastPacket = 10;
  s.stallMs = 1500;
  s.healTries = 3;
  CableWatchStep step = StepCableWatchdog(11, s, kBase, L"id", &ProbeStub);
  Expect(!step.probed, "a feeding cable is not probed");
  Expect(!step.heal, "a feeding cable is not healed");
  Expect(step.stallMs == 0, "a feeding cable resets its stall counter");
  Expect(step.healTries == 0, "a feeding cable writes off its attempt budget");
}

// ---------------------------------------------------------------------------
// Heal, and the state it leaves behind
// ---------------------------------------------------------------------------

// One heal on a stalled cable with audio present: the flag, the counters, and
// the reset that keeps the next attempt one threshold away.
void TestHealOnStalledCable() {
  g_probeSessions = 2;
  CableWatchState s{};
  s.lastPacket = 5;
  s.stallMs = kCableStallMs - kCableTickMs;  // one tick short
  CableWatchStep step = StepCableWatchdog(5, s, kBase, L"id", &ProbeStub);
  Expect(step.heal, "a stalled cable with sessions is healed");
  Expect(step.probed, "the probe ran");
  Expect(step.sessionsSeen == 2, "the probe result is reported");
  Expect(step.healTries == 1, "the heal consumes one attempt");
  Expect(step.stallMs == 0, "a heal resets the stall counter");
  Expect(step.lastHealMs == kBase, "the heal records its tick");
}

// ---------------------------------------------------------------------------
// Idle and failed probes
// ---------------------------------------------------------------------------

// An endpoint with no render session must never be healed: the watchdog cannot
// tell a dead client from a silent source, and churning a silent endpoint is
// pure noise.
void TestIdleEndpointIsLeftAlone() {
  g_probeSessions = 0;
  CableWatchState s{};
  s.lastPacket = 3;
  s.stallMs = kCableStallMs;
  CableWatchStep step = StepCableWatchdog(3, s, kBase, L"id", &ProbeStub);
  Expect(step.probed, "an idle endpoint is still probed");
  Expect(step.sessionsSeen == 0, "the idle probe result is reported as zero");
  Expect(!step.heal, "an endpoint with no session is not healed");
  Expect(step.healTries == 0, "an idle endpoint spends no attempt");
  Expect(step.lastHealMs == 0, "an idle endpoint records no heal");
}

// A probe that fails is reported as -1, and never heals.
void TestFailedProbeNeverHeals() {
  CableWatchState s{};
  s.lastPacket = 7;
  s.stallMs = kCableStallMs;
  CableWatchStep step = StepCableWatchdog(7, s, kBase, L"id", &ProbeFailStub);
  Expect(step.probed, "a failing probe still counts as probed");
  Expect(step.sessionsSeen == -1, "a failing probe is reported as -1");
  Expect(!step.heal, "a failing probe never heals");
}

// ---------------------------------------------------------------------------
// Budget
// ---------------------------------------------------------------------------

// After the attempt budget is spent the cable stops, and only the rest period
// brings it back. The restart clears the budget and primes the stall counter so
// the next step probes immediately.
void TestBudgetAndRest() {
  g_probeSessions = 2;
  CableWatchState s{};
  s.lastPacket = 1;
  s.stallMs = kCableStallMs;
  s.healTries = kCableHealMaxTries;
  s.lastHealMs = kBase;

  // Still resting: nothing happens, no probe.
  CableWatchStep held =
      StepCableWatchdog(1, s, kBase + kCableRestMs - 1, L"id", &ProbeStub);
  Expect(!held.probed, "inside the rest period the endpoint is not probed");
  Expect(!held.heal, "inside the rest period the cable is not healed");
  Expect(held.healTries == kCableHealMaxTries, "the budget is untouched while resting");

  // Rest elapsed: the budget is cleared and the probe runs at once.
  CableWatchStep restarted =
      StepCableWatchdog(1, s, kBase + kCableRestMs, L"id", &ProbeStub);
  Expect(restarted.probed, "after the rest the endpoint is probed immediately");
  Expect(restarted.heal, "after the rest the cable is healed");
  Expect(restarted.healTries == 1, "the restarted burst starts from one attempt");

  // A fresh cable that has never healed has no cooldown to honour.
  CableWatchState fresh{};
  fresh.lastPacket = 4;
  fresh.stallMs = kCableStallMs;
  CableWatchStep first =
      StepCableWatchdog(4, fresh, kBase, L"id", &ProbeStub);
  Expect(first.heal, "a cable that never healed has no cooldown to honour");
}

// ---------------------------------------------------------------------------
// Cooldown between heals
// ---------------------------------------------------------------------------

// A cable that keeps failing is retried on the cooldown, never every tick. The
// stall counter has to already be at the threshold, otherwise it returns early
// and the cooldown is never reached: a heal resets the counter, and it takes
// four silent ticks to climb back to the threshold.
void TestCooldownBetweenHeals() {
  g_probeSessions = 2;
  CableWatchState s{};
  s.lastPacket = 2;
  s.stallMs = kCableStallMs;
  s.healTries = 1;
  s.lastHealMs = kBase;

  // One tick before the cooldown, with the counter already primed.
  CableWatchStep held = StepCableWatchdog(2, s, kBase + kCableHealCooldownMs - 1,
                                          L"id", &ProbeStub);
  Expect(!held.probed, "inside the cooldown the endpoint is not probed");
  Expect(!held.heal, "inside the cooldown the cable is not healed");

  // Exactly at the cooldown: the threshold is already met, so it heals.
  CableWatchStep due = StepCableWatchdog(2, s, kBase + kCableHealCooldownMs, L"id",
                                         &ProbeStub);
  Expect(due.probed, "at the cooldown the endpoint is probed again");
  Expect(due.heal, "at the cooldown the cable is healed again");
  Expect(due.healTries == 2, "each heal consumes one more attempt");
}

// ---------------------------------------------------------------------------
// Transitions
// ---------------------------------------------------------------------------

// A cable that recovers on its own mid-burst has its budget written off, so it
// is not punished by the rest period for having been broken.
void TestRecoveryClearsTheBudget() {
  g_probeSessions = 2;
  CableWatchState s{};
  s.lastPacket = 9;
  s.stallMs = 100;
  s.healTries = 3;
  s.lastHealMs = kBase;
  CableWatchStep step = StepCableWatchdog(10, s, kBase + 10, L"id", &ProbeStub);
  Expect(!step.heal, "a cable that started delivering is not healed");
  Expect(step.healTries == 0, "a cable that started delivering writes off its budget");

  // And it can be healed again immediately afterwards if it breaks once more.
  // Carry the state forward through the step's own fields, which is what the
  // engine does when it writes the step back into its per-cable state.
  CableWatchState broken{};
  broken.lastPacket = 10;
  broken.stallMs = kCableStallMs;
  broken.healTries = step.healTries;
  CableWatchStep again =
      StepCableWatchdog(10, broken, kBase + kCableHealCooldownMs, L"id", &ProbeStub);
  Expect(again.heal, "a cable that breaks again after recovering is healed again");
  Expect(again.healTries == 1, "the post-recovery burst starts from one attempt");
}

// The stall counter accumulates across steps while the cable stays silent, so a
// case that runs many ticks sees the threshold crossed exactly once.
void TestStallAccumulatesAcrossSteps() {
  g_probeSessions = 0;  // keep it from healing, so the counter keeps climbing
  CableWatchState s{};
  s.lastPacket = 0;
  uint32_t previous = 0;
  for (uint32_t i = 1; i <= 8; ++i) {
    CableWatchStep step = StepCableWatchdog(0, s, kBase + i * kCableTickMs, L"id", &ProbeStub);
    Expect(step.stallMs == previous + kCableTickMs, "the stall counter grows by one tick");
    previous = step.stallMs;
    s.stallMs = step.stallMs;
    s.lastHealMs = step.lastHealMs;
  }
}

// ---------------------------------------------------------------------------
// The heal is the whole recovery
// ---------------------------------------------------------------------------

// A heal is the only thing a step ever asks for. There used to be a second
// action, a nudge that opened a transient render client on the endpoint; it was
// measured to be unnecessary (the cable recovers without it) and audible (the
// app hears the extra render client as a dip), so it is gone. The decision now
// has exactly one output, and this case pins that down.
//
// The checks are structural by necessity: the field no longer exists, so the
// only way to assert "no nudge" is to assert that the step carries heal and
// nothing else. That is the same contract the adapter implements.
void TestHealIsTheOnlyAction() {
  g_probeSessions = 2;
  CableWatchState s{};
  s.lastPacket = 5;
  s.stallMs = kCableStallMs;

  const CableWatchStep first = StepCableWatchdog(5, s, kBase, L"id", &ProbeStub);
  Expect(first.heal, "a stalled cable with sessions is healed");
  Expect(first.probed, "the probe ran");
  Expect(first.sessionsSeen == 2, "the probe result is reported");
  Expect(first.healTries == 1, "the heal consumes one attempt");
  Expect(first.lastHealMs == kBase, "the heal records its tick");

  // A step that reaches the probe and finds no session must ask for nothing:
  // no heal, and no other action either.
  g_probeSessions = 0;
  CableWatchState idle{};
  idle.lastPacket = 5;
  idle.stallMs = kCableStallMs;
  const CableWatchStep idleStep = StepCableWatchdog(5, idle, kBase, L"id", &ProbeStub);
  Expect(idleStep.probed, "an idle endpoint is still probed");
  Expect(!idleStep.heal, "an idle endpoint is healed in no way");
}

// ---------------------------------------------------------------------------
// What the session probe counts
// ---------------------------------------------------------------------------

// The watchdog's gate is `sessions > 0`, so what the probe decides to count
// decides which cables get healed. The raw session list was never the right
// answer: every endpoint carries a resident system session, and AnyMix's own
// loopback capture client is an active session on every cable it holds open,
// so a raw count is at least one everywhere and every silent cable would be
// healed. These cases pin the filter that replaced it.
void TestSessionMeansRenderer() {
  using anymix::kSessionStateActive;
  using anymix::SessionMeansRenderer;
  constexpr uint32_t kInactive = 0;
  constexpr uint32_t kExpired = 2;
  constexpr uint32_t kSelf = 4242;
  constexpr uint32_t kForeign = 99;

  Expect(SessionMeansRenderer(kSessionStateActive, kForeign, kSelf),
         "an active foreign session counts as a renderer");
  Expect(!SessionMeansRenderer(kInactive, kForeign, kSelf),
         "an inactive foreign session counts as nothing");
  Expect(!SessionMeansRenderer(kExpired, kForeign, kSelf),
         "an expired session counts as nothing");
  Expect(!SessionMeansRenderer(kSessionStateActive, kSelf, kSelf),
         "our own active loopback session counts as nothing");
  Expect(!SessionMeansRenderer(kInactive, 0, kSelf),
         "the resident inactive system session counts as nothing");
  Expect(SessionMeansRenderer(kSessionStateActive, 0, kSelf),
         "an active system session counts as a renderer");
}

}  // namespace

int RunCableWatchdogTests() {
  TestStallThreshold();
  TestHealthyCableIsLeftAlone();
  TestHealOnStalledCable();
  TestIdleEndpointIsLeftAlone();
  TestFailedProbeNeverHeals();
  TestBudgetAndRest();
  TestCooldownBetweenHeals();
  TestRecoveryClearsTheBudget();
  TestStallAccumulatesAcrossSteps();
  TestHealIsTheOnlyAction();
  TestSessionMeansRenderer();
  if (g_failures == 0) {
    std::printf("cable watchdog: all passed\n");
  } else {
    std::printf("cable watchdog: %d failure(s)\n", g_failures);
  }
  return g_failures == 0 ? 0 : 1;
}

// Standalone entry point. This test needs no audio device and no COM, so it can
// run on its own and be wired into anymix_test later.
int main() {
  return RunCableWatchdogTests();
}