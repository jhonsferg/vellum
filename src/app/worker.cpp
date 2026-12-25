// SPDX-License-Identifier: MIT
#include "app/worker.h"

#include <cstdio>
#include <exception>
#include <utility>

namespace vellum::app {

Worker::Worker(std::function<void()> wake)
    : wake_(std::move(wake)), thread_([this](const std::stop_token& stop) { run(stop); }) {}

Worker::~Worker() {
    thread_.request_stop();
    thread_.join();
}

void Worker::post(Job job) {
    {
        const std::lock_guard lock(mutex_);
        jobs_.push_back(std::move(job));
    }
    pending_.notify_one();
}

void Worker::deliver() {
    std::vector<Done> ready;
    {
        const std::lock_guard lock(mutex_);
        ready.swap(done_);
    }
    for (const Done& done : ready) {
        done();
    }
}

bool Worker::busy() const {
    const std::lock_guard lock(mutex_);
    return running_ || !jobs_.empty() || !done_.empty();
}

void Worker::run(const std::stop_token& stop) {
    std::unique_lock lock(mutex_);
    while (true) {
        pending_.wait(lock, stop, [this] { return !jobs_.empty(); });
        if (jobs_.empty()) {
            return;  // leaves only with nothing pending
        }
        Job job = std::move(jobs_.front());
        jobs_.pop_front();
        running_ = true;
        lock.unlock();
        Done done;
        try {
            done = job();
        } catch (const std::exception& e) {
            std::fprintf(stderr, "vellum: %s\n", e.what());
        }
        lock.lock();
        running_ = false;
        if (done) {
            done_.push_back(std::move(done));
            wake_();
        }
    }
}

}  // namespace vellum::app
