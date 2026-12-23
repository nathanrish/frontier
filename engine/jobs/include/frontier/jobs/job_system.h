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

/// Basic shared-queue scheduler (M0 spike).
///
/// Threading contract: Submit, Wait and ParallelFor may be called from any thread, including from
/// inside a job. Jobs must not throw and must not call browser or GPU APIs. With zero workers, jobs
/// run inline inside Submit. Wait helps run queued jobs instead of blocking, because the browser
/// main thread is not allowed to block. The destructor finishes every queued job.
class JobSystem {
public:
    using Job = std::function<void()>;

    explicit JobSystem(std::uint32_t workerCount);
    ~JobSystem();
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    void Submit(JobGroup& group, Job job);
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

    bool TryRunOne();
    void Run(Entry& entry);
    void WorkerLoop();

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Entry> queue_;
    bool stopping_{false};
    std::atomic<std::uint64_t> completed_{0};
    std::vector<std::thread> workers_;
};

} // namespace frontier
