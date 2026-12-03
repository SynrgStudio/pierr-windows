#pragma once

#include "Progress.h"

#include <functional>

/**
 * Learns a series' intro from the user skipping it by hand: a jump forward of 20 s to 3 min in
 * the first 10 minutes of an episode. Several jumps in a row count as one when each starts where
 * the previous one landed, within mergeMs. Later episodes then offer "Skip intro".
 */
class IntroLearner
{
public:
    static constexpr qint64 MergeMs = 4'000;
    explicit IntroLearner(std::function<void(IntroSkip)> onLearned) : m_onLearned(std::move(onLearned)) {}
    void onSeek(qint64 fromMs, qint64 toMs, qint64 nowMs);
    void finish();
    /** Where the button shows: from a while before the intro usually starts to a minute after it ends. */
    static bool inWindow(const IntroSkip &intro, qint64 positionMs);

private:
    std::function<void(IntroSkip)> m_onLearned;
    qint64 m_origin = -1, m_target = 0, m_lastAt = 0;
};
