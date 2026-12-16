// Tests for the time-skip overlay (Libs/UI SkipOverlay.cpp, card UI-10).
#include <string>
#include <vector>
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/SkipOverlay.h"
#include "TestFramework.h"

using namespace ih::ui;

namespace {
SkipFrameIn yearsFrame(int year, int pop, int fact = -1, float alpha = 0.0f) {
  SkipFrameIn f;
  f.kind = SkipKind::Gap;
  f.beat = SkipBeat::Years;
  f.gapYears = 34;
  f.yearShown = year;
  f.populationShown = pop;
  f.headlineFact = fact;
  f.headlineAlpha = alpha;
  return f;
}
} // namespace

TEST_CASE(ui_skip_counter_and_titles) {
  CHECK(yearsLaterTitle(34) == "34 years later");
  CHECK(yearsLaterTitle(1) == "1 year later");
  CHECK(yearsLaterTitle(0) == "The same day");
  CHECK(groupedNumber(1204) == "1,204");
  CHECK(groupedNumber(999) == "999");
  CHECK(groupedNumber(1000000) == "1,000,000");
  CHECK(groupedNumber(0) == "0");

  SkipOverlayVM v = buildSkipOverlay(yearsFrame(68, 1204), {}, "");
  CHECK(v.showCounter && v.counter == "Year 68" && v.population == "1,204 people");
  CHECK(v.canSkip && !v.showTitle && !v.showHeadline);
  CHECK(buildSkipOverlay(yearsFrame(68, 1), {}, "").population == "1 person");

  // The lift: no counter yet, Skip offered.
  SkipFrameIn lift = yearsFrame(40, 900);
  lift.beat = SkipBeat::Lift;
  v = buildSkipOverlay(lift, {}, "");
  CHECK(!v.showCounter && v.canSkip);
  // The pre-roll, while the sim still resolves the gap: nothing to skip to yet.
  lift.planned = false;
  CHECK(!buildSkipOverlay(lift, {}, "").canSkip);

  // The title: "N years later" over the counter.
  SkipFrameIn title = yearsFrame(74, 1300);
  title.beat = SkipBeat::Title;
  title.titleVisible = true;
  v = buildSkipOverlay(title, {}, "");
  CHECK(v.showTitle && v.title == "34 years later" && v.showCounter && v.canSkip);

  // The descent: nothing but the picture, no more Skip.
  title.beat = SkipBeat::Descend;
  title.titleVisible = false;
  v = buildSkipOverlay(title, {}, "");
  CHECK(!v.showCounter && !v.showTitle && !v.canSkip);

  // A causal loop: no years, its own name, never skipped.
  SkipFrameIn loop;
  loop.kind = SkipKind::Loop;
  loop.beat = SkipBeat::Loop;
  loop.yearShown = 40;
  loop.titleVisible = true;
  v = buildSkipOverlay(loop, {}, "Own Father");
  CHECK(v.showTitle && v.title == "Own Father" && !v.showCounter && !v.canSkip);
  CHECK(buildSkipOverlay(loop, {}, "").title == "The same day");

  // The end of the run.
  SkipFrameIn end = yearsFrame(90, 0);
  end.kind = SkipKind::RunEnd;
  end.beat = SkipBeat::Title;
  end.titleVisible = true;
  v = buildSkipOverlay(end, {}, "");
  CHECK(v.title == "Nobody left to be born as" && v.population.empty());
  end.beat = SkipBeat::Epilogue;
  CHECK(!buildSkipOverlay(end, {}, "").canSkip);
}

TEST_CASE(ui_skip_headlines_only_the_allowed_one) {
  const std::vector<SkipHeadline> allowed = {{7, 51, "The mill on Water Street burned down."}, {9, 60, "  "}};
  SkipOverlayVM v = buildSkipOverlay(yearsFrame(51, 1000, 7, 0.6f), allowed, "");
  CHECK(v.showHeadline && v.headline == "The mill on Water Street burned down." && v.headlineYear == "Year 51");
  CHECK(v.headlineAlpha > 0.59f && v.headlineAlpha < 0.61f);
  // A fact the UI filtered out (Cinematics indexes the raw list) never shows.
  CHECK(!buildSkipOverlay(yearsFrame(55, 1000, 8, 1.0f), allowed, "").showHeadline);
  // Faded out, or blank after the safety pass.
  CHECK(!buildSkipOverlay(yearsFrame(51, 1000, 7, 0.0f), allowed, "").showHeadline);
  CHECK(!buildSkipOverlay(yearsFrame(60, 1000, 9, 1.0f), allowed, "").showHeadline);
  // Not outside the years, even if a card is still fading.
  SkipFrameIn title = yearsFrame(74, 1000, 7, 0.5f);
  title.beat = SkipBeat::Title;
  CHECK(!buildSkipOverlay(title, allowed, "").showHeadline);
  // Text goes through the safety pass.
  const std::vector<SkipHeadline> risky = {{3, 44, "They made love by the falls."}};
  v = buildSkipOverlay(yearsFrame(44, 1000, 3, 1.0f), risky, "");
  CHECK(v.headline == safeText("They made love by the falls."));
  CHECK(v.headline != "They made love by the falls.");
}
