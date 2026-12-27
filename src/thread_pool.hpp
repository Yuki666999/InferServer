#pragma once

#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <utility>
#include <fcntl.h>
#include <cerrno>


class ThreadPool {
private:
    std::vector<std::thread> workers;
    std::queue<std::function<void()>> tasks;

    std::mutex mtx;
    std::condition_variable cv;
    bool stopping = false;

public:
    // 构造函数：创建指定数量的工作线程
    explicit ThreadPool(int count) {
        for (int i = 0; i < count; ++i) {
            workers.emplace_back([this]() {
                while (true) {
                    std::function<void()> task;

                    {
                        std::unique_lock<std::mutex> lock(mtx);

                        cv.wait(lock, [this]() {
                            return stopping || !tasks.empty();
                        });

                        if (stopping && tasks.empty()) {
                            return;
                        }

                        task = std::move(tasks.front());
                        tasks.pop();
                    }

                    task();
                }
            });
        }
    }

    // 向任务队列添加任务
    bool submit(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lock(mtx);

        if (stopping || tasks.size() >= 128) {
            return false;
        }

        tasks.push(std::move(task));
    }

    cv.notify_one();
    return true;
}

    // 析构函数：回收工作线程
    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lock(mtx);
            stopping = true;
        }

        cv.notify_all();

        for (auto& worker : workers) {
            worker.join();
        }
    }
};