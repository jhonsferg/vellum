// SPDX-License-Identifier: MIT
/** @file
 *  @brief A thread for slow work: each job returns what must be done afterwards
 *  on the main thread. Whatever touches Skia, Graphviz or formulas does not
 *  belong here. */
#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace vellum::app {

/// @brief Background thread with results delivered on the main thread.
class Worker {
   public:
    using Done = std::function<void()>;  ///< Continuation run on the main thread.
    using Job = std::function<Done()>;   ///< Work run on the worker thread.

    /// @brief `wake` is called from the other thread when there is something to
    /// deliver.
    explicit Worker(std::function<void()> wake);
    ~Worker();  // finishes what was queued first
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    void post(Job job);               ///< Queues a job.
    void deliver();                   ///< main thread
    [[nodiscard]] bool busy() const;  ///< Whether there is queued, running or undelivered work.

   private:
    void run(const std::stop_token& stop);

    std::function<void()> wake_;
    mutable std::mutex mutex_;
    std::condition_variable_any pending_;
    std::deque<Job> jobs_;
    std::vector<Done> done_;
    bool running_ = false;
    std::jthread thread_;  // last member: it uses the ones above
};

}  // namespace vellum::app
