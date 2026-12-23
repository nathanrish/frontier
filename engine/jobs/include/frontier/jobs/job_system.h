#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace frontier {

/// Completion token shared by a group of jobs. Copyable; outlives the JobSystem safely.
class JobGroup {
public:
    JobGroup() : pending_(std::make_shared<std::atomic<std::size_t>>(0)) {}
    [[nodiscard]] bool Done() const noexcept {
        return pending_->load(std::memory_order_acquire) == 0;
    }

private:
    friend class JobSystem;
    std::shared_ptr<std::atomic<std::size_t>> pending_;
};

/// Shared-queue scheduler with two priorities.
///
/// Threading contract: Submit, Wait and ParallelFor may be called from any thread, including from
/// inside a job. Jobs must not throw and must not call browser or GPU APIs. With zero workers, jobs
/// run inline inside Submit. Wait helps run queued jobs instead of blocking, because the browser
/// main thread is not allowed to block. The destructor finishes every queued job.
///
/// Background jobs are for work that spans frames, such as building terrain. Workers take them only
/// when no frame job is queued, one worker is always kept free of them when there are at least two,
/// and Wait never runs them, so a frame cannot stall behind one.
class JobSystem {
public:
    using Job = std::function<void()>;

    explicit JobSystem(std::uint32_t workerCount);
    ~JobSystem();
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    void Submit(JobGroup& group, Job job);
    void SubmitBackground(JobGroup& group, Job job);
    void Wait(const JobGroup& group);

    /// Calls body(begin, end) over [0, count) in chunks of at most grain, then waits.
    void ParallelFor(std::size_t count, std::size_t grain,
                     const std::function<void(std::size_t, std::size_t)>& body);

    [[nodiscard]] std::uint32_t WorkerCount() const noexcept {
        return static_cast<std::uint32_t>(workers_.size());
    }
    [[nodiscard]] std::uint64_t CompletedJobs() const noexcept { return completed_.load(); }

private:
    struct Entry {
        Job job;
        std::shared_ptr<std::atomic<std::size_t>> pending;
    };

    [[nodiscard]] bool BackgroundReady() const;
    bool TryRunOne();
    void Run(Entry& entry);
    void WorkerLoop();

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Entry> queue_;
    std::deque<Entry> background_;
    std::size_t backgroundRunning_{0};
    bool stopping_{false};
    std::atomic<std::uint64_t> completed_{0};
    std::vector<std::thread> workers_;
};

} // namespace frontier
