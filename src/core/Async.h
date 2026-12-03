#pragma once

#include <QList>

#include <QCoro/QCoroTask>
#include <QCoro/QCoroTimer>

#include <QTimer>

#include <chrono>
#include <coroutine>
#include <deque>
#include <utility>
#include <exception>
#include <functional>
#include <memory>
#include <vector>

/**
 * Small helpers over QCoro. QCoro tasks start right away (when the coroutine is called), so
 * calling several before awaiting any runs them side by side.
 */
namespace Async {

/** Runs [fn] over [items], at most [limit] at a time; results in the items' order. */
template<class Out, class In, class Fn>
QCoro::Task<QList<Out>> mapLimited(QList<In> items, int limit, Fn fn)
{
    auto results = std::make_shared<QList<Out>>(items.size());
    auto next = std::make_shared<int>(0);
    auto worker = [](QList<In> items, std::shared_ptr<QList<Out>> results, std::shared_ptr<int> next, Fn fn) -> QCoro::Task<void> {
        while (*next < items.size()) {
            const int i = (*next)++;
            (*results)[i] = co_await fn(items[i]);
        }
    };
    std::vector<QCoro::Task<void>> workers;
    for (int k = 0; k < limit && k < items.size(); ++k) workers.push_back(worker(items, results, next, fn));
    for (auto &w : workers) co_await w;
    co_return *results;
}

/** [task]'s result, or [fallback] if it threw (Kotlin's runCatching { }.getOrDefault()). */
template<class T>
QCoro::Task<T> orDefault(QCoro::Task<T> task, T fallback = T{})
{
    try {
        co_return co_await task;
    } catch (...) {
        co_return fallback;
    }
}

inline QCoro::Task<void> sleep(int ms) { co_await QCoro::sleepFor(std::chrono::milliseconds(ms)); }

/** Starts a coroutine nobody waits for; anything it throws is dropped (it should handle its own errors). */
template<class Fn>
void launch(Fn fn)
{
    [](Fn fn) -> QCoro::Task<void> {
        try {
            co_await fn();
        } catch (...) {
        }
    }(std::move(fn));
}

/**
 * One at a time, for coroutines (Kotlin's Mutex): `auto guard = co_await mutex.lock();` holds it
 * until `guard` goes away. Waiters run in the order they came.
 */
class Mutex
{
public:
    class Guard
    {
    public:
        explicit Guard(Mutex *m) : m_mutex(m) {}
        Guard(Guard &&o) noexcept : m_mutex(std::exchange(o.m_mutex, nullptr)) {}
        Guard(const Guard &) = delete;
        ~Guard()
        {
            if (m_mutex) m_mutex->unlock();
        }

    private:
        Mutex *m_mutex;
    };

    struct Awaiter
    {
        Mutex *mutex;
        bool await_ready() const noexcept { return !mutex->m_locked; }
        void await_suspend(std::coroutine_handle<> h) { mutex->m_waiters.push_back(h); }
        Guard await_resume()
        {
            mutex->m_locked = true;
            return Guard(mutex);
        }
    };

    Awaiter lock() { return Awaiter{this}; }
    bool locked() const { return m_locked; }

private:
    void unlock()
    {
        if (m_waiters.empty()) {
            m_locked = false;
            return;
        }
        // Still locked: it passes straight to the next one.
        auto next = m_waiters.front();
        m_waiters.pop_front();
        // Resumed from the event loop, not inside the caller's unlock.
        QTimer::singleShot(0, [next] { next.resume(); });
    }

    bool m_locked = false;
    std::deque<std::coroutine_handle<>> m_waiters;
};

/** Alternates two lists: a0, b0, a1, b1… */
template<class T>
QList<T> interleave(const QList<T> &a, const QList<T> &b)
{
    QList<T> out;
    out.reserve(a.size() + b.size());
    for (qsizetype i = 0; i < std::max(a.size(), b.size()); ++i) {
        if (i < a.size()) out.append(a[i]);
        if (i < b.size()) out.append(b[i]);
    }
    return out;
}

}
