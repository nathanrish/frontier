#include "frontier/jobs/job_system.h"

#include <gtest/gtest.h>

#include <atomic>
#include <thread>
#include <vector>

namespace frontier {
namespace {

class JobSystemTest : public testing::TestWithParam<std::uint32_t> {};

TEST_P(JobSystemTest, ParallelForVisitsEachIndexOnce) {
    JobSystem jobs(GetParam());
    std::vector<std::atomic<int>> visits(1000);
    jobs.ParallelFor(visits.size(), 7, [&](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            ++visits[i];
        }
    });
    for (const auto& count : visits) {
        EXPECT_EQ(count.load(), 1);
    }
    jobs.ParallelFor(0, 1, [](std::size_t, std::size_t) { FAIL(); });
}

TEST_P(JobSystemTest, NestedWaitDoesNotDeadlock) {
    JobSystem jobs(GetParam());
    std::atomic<int> total{0};
    jobs.ParallelFor(16, 1, [&](std::size_t, std::size_t) {
        jobs.ParallelFor(16, 1, [&](std::size_t, std::size_t) { ++total; });
    });
    EXPECT_EQ(total.load(), 256);
}

TEST_P(JobSystemTest, DestructorFinishesQueuedJobs) {
    std::atomic<int> done{0};
    JobGroup group;
    {
        JobSystem jobs(GetParam());
        for (int i = 0; i < 200; ++i) {
            jobs.Submit(group, [&] { ++done; });
        }
    }
    EXPECT_EQ(done.load(), 200);
    EXPECT_TRUE(group.Done());
}

TEST_P(JobSystemTest, BackgroundJobsFinishAndNeverHoldUpAFrame) {
    JobSystem jobs(GetParam());
    std::atomic<bool> release{GetParam() == 0};
    std::atomic<int> done{0};
    JobGroup background;
    for (int i = 0; i < 8; ++i) {
        jobs.SubmitBackground(background, [&] {
            while (!release) {
                std::this_thread::yield();
            }
            ++done;
        });
    }
    std::atomic<int> visited{0};
    jobs.ParallelFor(64, 1, [&](std::size_t, std::size_t) { ++visited; });
    EXPECT_EQ(visited.load(), 64);
    release = true;
    while (!background.Done()) {
        std::this_thread::yield();
    }
    EXPECT_EQ(done.load(), 8);
}

INSTANTIATE_TEST_SUITE_P(Workers, JobSystemTest, testing::Values(0U, 1U, 4U));

} // namespace
} // namespace frontier
