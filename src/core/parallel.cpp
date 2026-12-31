#include "core/parallel.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace oa {

namespace {

thread_local bool in_parallel = false;

class Pool {
 public:
  Pool() {
    const unsigned cores = std::max(1U, std::thread::hardware_concurrency());
    const unsigned workers = std::min(cores - 1, 5U);
    for (unsigned i = 0; i < workers; ++i) {
      threads_.emplace_back([this] { work(); });
    }
  }
  ~Pool() {
    {
      const std::lock_guard lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    for (std::thread& t : threads_) {
      t.join();
    }
  }
  Pool(const Pool&) = delete;
  Pool& operator=(const Pool&) = delete;

  void run(int n, const std::function<void(int)>& fn) {
    const std::lock_guard serial(run_mutex_);
    {
      const std::lock_guard lock(mutex_);
      fn_ = &fn;
      count_ = n;
      next_ = 0;
      busy_ = static_cast<int>(threads_.size());
      ++generation_;
    }
    wake_.notify_all();
    drain(fn, n);
    std::unique_lock lock(mutex_);
    done_.wait(lock, [this] { return busy_ == 0; });
    fn_ = nullptr;
  }

 private:
  void drain(const std::function<void(int)>& fn, int n) {
    in_parallel = true;
    for (int i = next_++; i < n; i = next_++) {
      fn(i);
    }
    in_parallel = false;
  }
  void work() {
    unsigned seen = 0;
    for (;;) {
      const std::function<void(int)>* fn = nullptr;
      int n = 0;
      {
        std::unique_lock lock(mutex_);
        wake_.wait(lock, [&] { return stop_ || generation_ != seen; });
        if (stop_) {
          return;
        }
        seen = generation_;
        fn = fn_;
        n = count_;
      }
      drain(*fn, n);
      const std::lock_guard lock(mutex_);
      if (--busy_ == 0) {
        done_.notify_one();
      }
    }
  }

  std::vector<std::thread> threads_;
  std::mutex run_mutex_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::condition_variable done_;
  const std::function<void(int)>* fn_ = nullptr;
  int count_ = 0;
  std::atomic<int> next_{0};
  int busy_ = 0;
  unsigned generation_ = 0;
  bool stop_ = false;
};

}  // namespace

void parallel_for(int n, const std::function<void(int)>& fn) {
  if (n <= 0) {
    return;
  }
  if (n == 1 || in_parallel) {
    for (int i = 0; i < n; ++i) {
      fn(i);
    }
    return;
  }
  static Pool pool;
  pool.run(n, fn);
}

}  // namespace oa
