#pragma once
// ── ThreadPool ──────────────────────────────────────────────────────────────
// Fixed-size thread pool using:
//   STL: std::thread, std::mutex, std::condition_variable, std::queue, std::function
// Handles concurrent client connections on the server.

#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <functional>
#include <vector>
#include <atomic>
#include <stdexcept>

class ThreadPool {
public:
    explicit ThreadPool(size_t nThreads) : stop_(false) {
        for (size_t i = 0; i < nThreads; ++i) {
            workers_.emplace_back([this] {
                while (true) {
                    std::function<void()> task;
                    {
                        std::unique_lock<std::mutex> lk(qMtx_);
                        cv_.wait(lk, [this]{ return stop_ || !tasks_.empty(); });
                        if (stop_ && tasks_.empty()) return;
                        task = std::move(tasks_.front());
                        tasks_.pop();
                    }
                    task();
                }
            });
        }
    }

    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lk(qMtx_);
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& t : workers_) if (t.joinable()) t.join();
    }

    void enqueue(std::function<void()> task) {
        {
            std::lock_guard<std::mutex> lk(qMtx_);
            if (stop_) throw std::runtime_error("ThreadPool is stopped");
            tasks_.push(std::move(task));
        }
        cv_.notify_one();
    }

    size_t pending() const {
        std::lock_guard<std::mutex> lk(qMtx_);
        return tasks_.size();
    }

    size_t workerCount() const { return workers_.size(); }

private:
    std::vector<std::thread>          workers_;
    std::queue<std::function<void()>> tasks_;    // STL queue
    mutable std::mutex                qMtx_;
    std::condition_variable           cv_;
    std::atomic<bool>                 stop_;
};