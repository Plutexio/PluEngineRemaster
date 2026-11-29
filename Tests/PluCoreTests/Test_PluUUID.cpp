//
// Created by Plutex on 2026-11-29.
//
// PluUUID() from many threads at once: objects that make one in their constructor are built on
// workers, so drawing an id must neither race nor repeat.

#include "TestFramework.h"

#include "PluBase/PluUUID.h"

#include <atomic>
#include <thread>
#include <unordered_set>
#include <vector>

PLU_TEST(PluUUID_UniqueAcrossThreads)
{
    constexpr int kPerThread = 100000;
    const unsigned int threadCount = PluTest::StressThreadCount();
    std::vector<std::vector<UInt64>> drawn(threadCount);
    std::atomic<bool> start{false};

    std::vector<std::thread> threads;
    for (unsigned int t = 0; t < threadCount; ++t)
    {
        threads.emplace_back([&, t] {
            drawn[t].reserve(kPerThread);
            while (!start.load()) std::this_thread::yield();
            for (int i = 0; i < kPerThread; ++i) drawn[t].push_back(Plu::PluUUID().getUUID());
        });
    }
    start.store(true);
    for (std::thread& thread : threads) thread.join();

    std::unordered_set<UInt64> unique;
    std::size_t invalid = 0;
    for (const std::vector<UInt64>& ids : drawn)
    {
        for (const UInt64 id : ids)
        {
            if (id == 0) ++invalid;
            unique.insert(id);
        }
    }
    PLU_CHECK_EQ(unique.size(), static_cast<std::size_t>(threadCount) * kPerThread);
    PLU_CHECK_EQ(invalid, std::size_t{0});
}
