#include "testsupport.h"

#include <cmath>
#include <cwchar>

#include "../include/UiMath.h"

namespace {

void ExpectNear(float got, float want, const char* name) {
  Expect(std::fabs(got - want) <= 1e-4f, name);
}

void ExpectText(const wchar_t* got, const wchar_t* want, const char* name) {
  Expect(got != nullptr && wcscmp(got, want) == 0, name);
}

}  // namespace

void RunUiMathTests() {
  wchar_t out[16];

  ExpectNear(anymix::ui::FaderTFromDb(0.f, -60.f, 24.f), 0.714286f,
             "FaderTFromDb puts 0 dB at the unity position");
  Expect(anymix::ui::FaderTFromDb(-60.f, -60.f, 24.f) == 0.f, "FaderTFromDb maps the minimum dB to 0");
  Expect(anymix::ui::FaderTFromDb(24.f, -60.f, 24.f) == 1.f, "FaderTFromDb maps the maximum dB to 1");
  Expect(anymix::ui::FaderTFromDb(30.f, -60.f, 24.f) == 1.f, "FaderTFromDb clamps above the maximum to 1");
  Expect(anymix::ui::FaderTFromDb(-70.f, -60.f, 24.f) == 0.f, "FaderTFromDb clamps below the minimum to 0");

  const float samples[] = {-70.f, -60.f, -45.f, -12.5f, 0.f, 3.f, 12.f, 24.f, 30.f};
  const int count = static_cast<int>(sizeof(samples) / sizeof(samples[0]));
  bool monotonic = true;
  float previous = anymix::ui::FaderTFromDb(samples[0], -60.f, 24.f);
  for (int i = 1; i < count; ++i) {
    const float t = anymix::ui::FaderTFromDb(samples[i], -60.f, 24.f);
    if (t < previous) {
      monotonic = false;
    }
    previous = t;
  }
  Expect(monotonic, "FaderTFromDb is monotonic across sample points");

  anymix::ui::FormatGainDb(0.f, out, 16);
  ExpectText(out, L"+0.0", "FormatGainDb prints +0.0 at unity");
  anymix::ui::FormatGainDb(-12.5f, out, 16);
  ExpectText(out, L"-12.5", "FormatGainDb prints a negative gain");
  anymix::ui::FormatGainDb(3.f, out, 16);
  ExpectText(out, L"+3.0", "FormatGainDb prints a positive gain");
  anymix::ui::FormatGainDb(-60.f, out, 16);
  ExpectText(out, L"-inf", "FormatGainDb prints -inf at the fader floor");
  anymix::ui::FormatGainDb(-60.5f, out, 16);
  ExpectText(out, L"-inf", "FormatGainDb prints -inf below the fader floor");
  anymix::ui::FormatGainDb(24.f, out, 16);
  ExpectText(out, L"+24.0", "FormatGainDb prints +24.0 at the fader ceiling");

  Expect(anymix::ui::MiniTrackTop(0) == anymix::ui::kMiniStripTop,
         "MiniTrackTop starts at the first track");
  Expect(anymix::ui::MiniTrackTop(4) == 102 + 4 * 76,
         "MiniTrackTop places the fifth track at 406");
  Expect(anymix::ui::MiniTrackTop(4) + anymix::ui::kMiniTrackPitch == 482,
         "the fifth track block ends at 482");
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
  Expect(anymix::ui::MiniTrackTop(1) - (anymix::ui::MiniBusRowTop(0) + anymix::ui::kMiniBusRowH) == 8,
         "the route row leaves 8 px before the next track icon");
  Expect(anymix::ui::MiniBusRowTop(4) + anymix::ui::kMiniBusRowH <= 544 - 52,
         "the last route row clears the mute button");

  Expect(anymix::ui::MiniTrackCount(false, false) == 5, "MiniTrackCount is five with both tracks hidden");
  Expect(anymix::ui::MiniTrackCount(true, false) == 6, "MiniTrackCount adds Mic 2 as a sixth track");
  Expect(anymix::ui::MiniTrackCount(false, true) == 6, "MiniTrackCount adds Add as a sixth track");
  Expect(anymix::ui::MiniTrackCount(true, true) == 7, "MiniTrackCount reaches seven with both tracks");

  Expect(anymix::ui::MiniHeightFor(5) == 544, "MiniHeightFor keeps the five-track window at 544");
  Expect(anymix::ui::MiniHeightFor(6) == 620, "MiniHeightFor grows by one 76 px track to 620");
  Expect(anymix::ui::MiniHeightFor(7) == 696, "MiniHeightFor grows by two 76 px tracks to 696");
  int heightBefore = anymix::ui::MiniHeightFor(5);
  bool grew = true;
  for (int tracks = 6; tracks <= 7; ++tracks) {
    if (anymix::ui::MiniHeightFor(tracks) - heightBefore != anymix::ui::kMiniTrackPitch) {
      grew = false;
    }
    heightBefore = anymix::ui::MiniHeightFor(tracks);
  }
  Expect(grew, "the window grows exactly one track pitch per added track");

  // The mute button is drawn from the client bottom, so it has to stay clear of
  // the last route row at every track count, not only the default five.
  bool muteClear = true;
  for (int tracks = 5; tracks <= 7; ++tracks) {
    const int lastRoute = anymix::ui::MiniTrackTop(tracks - 1) + 48 + anymix::ui::kMiniBusRowH;
    const int muteTop = anymix::ui::MiniHeightFor(tracks) - 52;
    if (lastRoute > muteTop) {
      muteClear = false;
    }
  }
  Expect(muteClear, "the last route row clears the mute button at every track count");
}
