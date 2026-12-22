#include "WarmUpProgress.h"

#include <NanoTest/NanoTest.h>

#include <utility>

using namespace nano;
using namespace CurryVSWemby;

namespace
{
using State = WarmUpProgress::State;

constexpr auto round = 4;
constexpr auto frame = 1.0 / 60.0;

void repeat(WarmUpProgress& progress,
            int steps,
            int requested,
            int settled,
            double seconds = frame)
{
    for (int i = 0; i < steps; ++i)
        progress.addStep(requested, settled, seconds);
}
} // namespace

auto tReady = test("WarmUpProgress/readyAfterAWholeQuietRound") = []
{
    auto progress = WarmUpProgress {round};
    repeat(progress, 1, 10, 0);
    repeat(progress, round - 1, 10, 10);
    check(progress.state() == State::Warming);
    check(progress.share() < 1.f, "not full before it is ready");
    repeat(progress, 1, 10, 10);
    check(progress.state() == State::Ready);
    check(progress.share() == 1.f);
};

auto tMore = test("WarmUpProgress/aNewRequestStartsTheRoundAgain") = []
{
    auto progress = WarmUpProgress {round};
    repeat(progress, round, 10, 10);
    repeat(progress, 1, 11, 11);
    repeat(progress, round - 1, 11, 11);
    check(progress.state() == State::Warming);
    repeat(progress, 1, 11, 11);
    check(progress.state() == State::Ready);
};

auto tNeverBack = test("WarmUpProgress/theBarNeverGoesBack") = []
{
    auto progress = WarmUpProgress {round};
    auto shown = 0.f;

    for (auto [requested, settled]:
         {std::pair {4, 0}, {4, 4}, {20, 5}, {20, 12}, {40, 12}, {40, 30}, {41, 40}})
    {
        progress.addStep(requested, settled, frame);
        check(progress.share() >= shown);
        check(progress.share() < 1.f);
        shown = progress.share();
    }

    check(shown > 0.9f);
};

auto tFirstRound = test("WarmUpProgress/aFewEarlyPipelinesAreNotTheWhole") = []
{
    auto progress = WarmUpProgress {round};
    repeat(progress, 1, 2, 2);
    check(progress.share() <= 1.f / round);
};

auto tStalled = test("WarmUpProgress/givesUpWhenNothingComesForLong") = []
{
    auto progress = WarmUpProgress {round};
    repeat(progress, 1, 10, 5);
    repeat(progress, 19 * 60, 10, 5);
    check(progress.state() == State::Warming);
    repeat(progress, 2 * 60, 10, 5);
    check(progress.state() == State::Stalled);
    repeat(progress, round + 1, 10, 10);
    check(progress.state() == State::Stalled, "and that is final");
};

auto tSlow = test("WarmUpProgress/slowButMovingIsNotAStall") = []
{
    auto progress = WarmUpProgress {round};

    for (int settled = 0; settled < 10; ++settled)
        repeat(progress, 15, 10, settled, 1.0);

    check(progress.state() == State::Warming);
};

auto tHiddenTab = test("WarmUpProgress/aHiddenTabIsNotAStall") = []
{
    auto progress = WarmUpProgress {round};
    repeat(progress, 1, 10, 5);
    repeat(progress, 3, 10, 5, 600.0);
    check(progress.state() == State::Warming);
};

auto tNothing = test("WarmUpProgress/nothingToBuildIsReady") = []
{
    auto progress = WarmUpProgress {0};
    repeat(progress, 1, 0, 0);
    check(progress.state() == State::Ready);
};
