#pragma once

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

// A few threads that share out work whose parts do not depend on each other, such as the rows of a picture.
// Only for the thread that draws: one piece of work at a time.
class Workers {
public:
    static Workers &all() { static Workers w; return w; }

    // part(first, end) for all of 0 to count, in pieces of at least `least`; returns when everything is done
    void run(int count, int least, const std::function<void(int, int)> &part) {
        const int size = std::max(std::max(least, 1), (count + 2 * int(_threads.size()) + 1) / (2 * int(_threads.size()) + 2));
        if (count <= size || _threads.empty()) { if (count > 0) part(0, count); return; }
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _part = &part;
            _count = count;
            _size = size;
            _next = 0;
            _busy = int(_threads.size());
            ++_turn;
        }
        _start.notify_all();
        work(part, count, size);
        std::unique_lock<std::mutex> lock(_mutex);
        _done.wait(lock, [&] { return _busy == 0; });
    }

private:
    Workers() {
        const int n = std::clamp(int(std::thread::hardware_concurrency()) / 2, 1, 6) - 1;
        for (int i = 0; i < n; ++i) _threads.emplace_back([this] { live(); });
    }
    ~Workers() {
        { std::lock_guard<std::mutex> lock(_mutex); _stop = true; ++_turn; }
        _start.notify_all();
        for (std::thread &t : _threads) t.join();
    }
    void work(const std::function<void(int, int)> &part, int count, int size) {
        for (int at; (at = _next.fetch_add(size)) < count;) part(at, std::min(at + size, count));
    }
    void live() {
        for (unsigned seen = 0;;) {
            const std::function<void(int, int)> *part;
            int count, size;
            {
                std::unique_lock<std::mutex> lock(_mutex);
                _start.wait(lock, [&] { return _turn != seen; });
                seen = _turn;
                if (_stop) return;
                part = _part;
                count = _count;
                size = _size;
            }
            work(*part, count, size);
            std::lock_guard<std::mutex> lock(_mutex);
            if (--_busy == 0) _done.notify_one();
        }
    }
    std::vector<std::thread> _threads;
    std::mutex _mutex;
    std::condition_variable _start, _done;
    const std::function<void(int, int)> *_part = nullptr;
    int _count = 0, _size = 1, _busy = 0;
    unsigned _turn = 0;
    bool _stop = false;
    std::atomic<int> _next{0};
};
