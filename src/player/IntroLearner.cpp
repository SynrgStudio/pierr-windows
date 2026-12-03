#include "IntroLearner.h"

#include <algorithm>
#include <cstdlib>

void IntroLearner::onSeek(qint64 fromMs, qint64 toMs, qint64 nowMs)
{
    const bool continues = m_origin >= 0 && nowMs - m_lastAt < MergeMs && std::abs(fromMs - m_target) < MergeMs;
    if (!continues) {
        finish();
        m_origin = fromMs;
    }
    m_target = toMs;
    m_lastAt = nowMs;
}

void IntroLearner::finish()
{
    if (m_origin < 0) return;
    const qint64 jump = m_target - m_origin;
    if (m_origin < 10 * 60'000 && jump >= 20'000 && jump <= 180'000) m_onLearned(IntroSkip{m_origin, jump});
    m_origin = -1;
}

bool IntroLearner::inWindow(const IntroSkip &intro, qint64 positionMs)
{
    return positionMs >= std::max<qint64>(0, intro.startMs - 150'000) && positionMs <= intro.startMs + intro.lengthMs + 60'000;
}
