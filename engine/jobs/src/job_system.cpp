#include "frontier/jobs/job_system.h"

#include <algorithm>
#include <utility>

namespace frontier {

JobSystem::JobSystem(std::uint32_t workerCount) {
    workers_.reserve(workerCount);
    for (std::uint32_t i = 0; i < workerCount; ++i) {
        workers_.emplace_back([this] { WorkerLoop(); });
    }
}

JobSystem::~JobSystem() {
    {
        const std::scoped_lock lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    for (std::thread& worker : workers_) {
        worker.join();
    }
}

void JobSystem::Submit(JobGroup& group, Job job) {
    Entry entry{std::move(job), group.pending_};
    entry.pending->fetch_add(1, std::memory_order_relaxed);
    if (workers_.empty()) {
        Run(entry);
        return;
    }
    {
        const std::scoped_lock lock(mutex_);
        queue_.push_back(std::move(entry));
    }
    wake_.notify_one();
}

void JobSystem::SubmitBackground(JobGroup& group, Job job) {
    Entry entry{std::move(job), group.pending_};
    entry.pending->fetch_add(1, std::memory_order_relaxed);
    if (workers_.empty()) {
        Run(entry);
        return;
    }
    {
        const std::scoped_lock lock(mutex_);
        background_.push_back(std::move(entry));
    }
    wake_.notify_one();
}

bool JobSystem::BackgroundReady() const {
    const std::size_t limit = std::max<std::size_t>(1, workers_.size() - 1);
    return !background_.empty() && backgroundRunning_ < limit;
}

void JobSystem::Wait(const JobGroup& group) {
    while (!group.Done()) {
        if (!TryRunOne()) {
            std::this_thread::yield();
        }
    }
}

void JobSystem::ParallelFor(std::size_t count, std::size_t grain,
                            const std::function<void(std::size_t, std::size_t)>& body) {
    const std::size_t chunk = std::max<std::size_t>(1, grain);
    JobGroup group;
    for (std::size_t begin = 0; begin < count; begin += std::min(chunk, count - begin)) {
        const std::size_t end = begin + std::min(chunk, count - begin);
        // Capturing body by reference is safe: Wait below outlives every chunk.
        Submit(group, [&body, begin, end] { body(begin, end); });
    }
    Wait(group);
}

bool JobSystem::TryRunOne() {
    Entry entry;
    {
        const std::scoped_lock lock(mutex_);
        if (queue_.empty()) {
            return false;
        }
        entry = std::move(queue_.front());
        queue_.pop_front();
    }
    Run(entry);
    return true;
}

void JobSystem::Run(Entry& entry) {
    entry.job();
    entry.job = nullptr;
    completed_.fetch_add(1, std::memory_order_relaxed);
    entry.pending->fetch_sub(1, std::memory_order_release);
}

void JobSystem::WorkerLoop() {
    while (true) {
        Entry entry;
        bool background = false;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !queue_.empty() || BackgroundReady(); });
            if (!queue_.empty()) {
                entry = std::move(queue_.front());
                queue_.pop_front();
            } else if (BackgroundReady()) {
                entry = std::move(background_.front());
                background_.pop_front();
                ++backgroundRunning_;
                background = true;
            } else {
                // Stopping. Whoever holds the last background slots also drains that queue.
                return;
            }
        }
        Run(entry);
        if (background) {
            {
                const std::scoped_lock lock(mutex_);
                --backgroundRunning_;
            }
            wake_.notify_one();
        }
    }
}

} // namespace frontier
