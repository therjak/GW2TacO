module;

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <stop_token>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/base/logger.h"

module taco.api_scheduler;

namespace taco {

struct ApiScheduler::State {
  struct ScheduledTask {
    TaskId id = 0;
    std::chrono::milliseconds interval{0};
    bool periodic = false;
    bool running = false;
    bool cancelled = false;
    bool trigger_requested = false;
    Clock::time_point next_run{};
    std::stop_source stop_source;
    std::function<void(std::stop_token)> fn;
  };

  explicit State(size_t count) : worker_count(std::max<size_t>(1, count)) {}

  void EnsureStartedLocked() {
    if (started || stopped) return;
    started = true;
    workers.reserve(worker_count);
    for (size_t i = 0; i < worker_count; ++i) {
      workers.emplace_back([this](std::stop_token st) { WorkerLoop(st); });
    }
  }

  TaskId SchedulePeriodic(std::chrono::milliseconds interval,
                          std::function<void(std::stop_token)> task,
                          bool run_immediately) {
    std::scoped_lock lock(mutex);
    if (stopped || !task) return 0;

    EnsureStartedLocked();

    auto entry = std::make_shared<ScheduledTask>();
    entry->id = next_id++;
    entry->interval = std::max(std::chrono::milliseconds(1), interval);
    entry->periodic = true;
    entry->next_run =
        run_immediately ? Clock::now() : Clock::now() + entry->interval;
    entry->fn = std::move(task);

    const TaskId id = entry->id;
    tasks.emplace(id, std::move(entry));
    cv.notify_all();
    return id;
  }

  TaskId PostOnce(std::function<void(std::stop_token)> task) {
    std::scoped_lock lock(mutex);
    if (stopped || !task) return 0;

    EnsureStartedLocked();

    auto entry = std::make_shared<ScheduledTask>();
    entry->id = next_id++;
    entry->periodic = false;
    entry->next_run = Clock::now();
    entry->fn = std::move(task);

    const TaskId id = entry->id;
    tasks.emplace(id, std::move(entry));
    cv.notify_one();
    return id;
  }

  void TriggerNow(TaskId id) {
    std::scoped_lock lock(mutex);
    auto it = tasks.find(id);
    if (it == tasks.end() || it->second->cancelled) return;
    if (it->second->running) {
      it->second->trigger_requested = true;
    } else {
      it->second->next_run = Clock::now();
      cv.notify_all();
    }
  }

  void Cancel(TaskId id) {
    std::shared_ptr<ScheduledTask> erased_task;
    {
      std::scoped_lock lock(mutex);
      auto it = tasks.find(id);
      if (it == tasks.end()) return;
      it->second->cancelled = true;
      it->second->stop_source.request_stop();
      if (!it->second->running) {
        erased_task = std::move(it->second);
        tasks.erase(it);
      }
      cv.notify_all();
    }
  }

  void SetPeriodicPaused(bool paused) {
    if (periodic_paused.load(std::memory_order_acquire) == paused) return;
    std::scoped_lock lock(mutex);
    if (periodic_paused.load(std::memory_order_relaxed) == paused) return;
    periodic_paused.store(paused, std::memory_order_release);
    if (!paused) {
      cv.notify_all();
    }
  }

  void Stop() {
    std::unordered_map<TaskId, std::shared_ptr<ScheduledTask>> tasks_to_destroy;
    std::vector<std::jthread> workers_to_join;
    {
      std::scoped_lock lock(mutex);
      if (stopped) return;
      stopped = true;
      for (auto& [_, entry] : tasks) {
        entry->cancelled = true;
        entry->stop_source.request_stop();
      }
      tasks_to_destroy = std::move(tasks);
      workers_to_join = std::move(workers);
    }
    for (auto& w : workers_to_join) {
      w.request_stop();
    }
    cv.notify_all();
    // jthreads join automatically when workers_to_join goes out of scope,
    // and tasks_to_destroy is destroyed afterwards outside the lock.
  }

  void WorkerLoop(std::stop_token worker_stop) {
    std::unique_lock lock(mutex);
    while (!stopped && !worker_stop.stop_requested()) {
      std::shared_ptr<ScheduledTask> ready_task;
      Clock::time_point earliest_next = Clock::time_point::max();
      const auto now = Clock::now();

      for (auto& [_, entry] : tasks) {
        if (entry->cancelled || entry->running) continue;
        if (periodic_paused.load(std::memory_order_relaxed) && entry->periodic)
          continue;
        if (entry->next_run <= now) {
          if (!ready_task || entry->next_run < ready_task->next_run) {
            ready_task = entry;
          }
        } else if (entry->next_run < earliest_next) {
          earliest_next = entry->next_run;
        }
      }

      if (ready_task) {
        ready_task->running = true;
        auto task_stop = ready_task->stop_source.get_token();
        auto fn = ready_task->fn;
        lock.unlock();

        try {
          fn(task_stop);
        } catch (const std::exception& e) {
          Log_Err("[GW2TacO] ApiScheduler task {} threw exception: {}",
                  ready_task->id, e.what());
        } catch (...) {
          Log_Err("[GW2TacO] ApiScheduler task {} threw unknown exception",
                  ready_task->id);
        }
        fn = nullptr;

        lock.lock();
        ready_task->running = false;
        const bool erase_task =
            stopped || ready_task->cancelled || !ready_task->periodic;
        if (erase_task) {
          tasks.erase(ready_task->id);
        } else if (ready_task->trigger_requested) {
          ready_task->trigger_requested = false;
          ready_task->next_run = Clock::now();
        } else {
          ready_task->next_run = Clock::now() + ready_task->interval;
        }
        cv.notify_all();
        if (erase_task) {
          lock.unlock();
          ready_task.reset();
          lock.lock();
        }
        continue;
      }

      if (earliest_next == Clock::time_point::max()) {
        cv.wait(lock, worker_stop, [this]() {
          if (stopped) return true;
          for (const auto& [_, entry] : tasks) {
            if (!entry->cancelled && !entry->running &&
                (!periodic_paused.load(std::memory_order_relaxed) ||
                 !entry->periodic)) {
              return true;
            }
          }
          return false;
        });
      } else {
        cv.wait_until(lock, worker_stop, earliest_next, [this, earliest_next]() {
          if (stopped) return true;
          const auto current = Clock::now();
          for (const auto& [_, entry] : tasks) {
            if (!entry->cancelled && !entry->running &&
                (!periodic_paused.load(std::memory_order_relaxed) ||
                 !entry->periodic) &&
                (entry->next_run <= current ||
                 entry->next_run < earliest_next)) {
              return true;
            }
          }
          return false;
        });
      }
    }
  }

  size_t worker_count;
  std::mutex mutex;
  std::condition_variable_any cv;
  bool started = false;
  bool stopped = false;
  std::atomic<bool> periodic_paused{false};
  TaskId next_id = 1;
  std::unordered_map<TaskId, std::shared_ptr<ScheduledTask>> tasks;
  std::vector<std::jthread> workers;
};

ApiScheduler::ApiScheduler(size_t worker_count)
    : state_(std::make_shared<State>(worker_count)) {}

ApiScheduler::~ApiScheduler() { Stop(); }

ApiScheduler::TaskId ApiScheduler::SchedulePeriodic(
    std::chrono::milliseconds interval,
    std::function<void(std::stop_token)> task, bool run_immediately) {
  return state_->SchedulePeriodic(interval, std::move(task), run_immediately);
}

ApiScheduler::TaskId ApiScheduler::PostOnce(
    std::function<void(std::stop_token)> task) {
  return state_->PostOnce(std::move(task));
}

void ApiScheduler::TriggerNow(TaskId id) { state_->TriggerNow(id); }

void ApiScheduler::Cancel(TaskId id) { state_->Cancel(id); }

void ApiScheduler::SetPeriodicPaused(bool paused) {
  state_->SetPeriodicPaused(paused);
}

void ApiScheduler::Stop() { state_->Stop(); }

ScopedTask::ScopedTask(ApiScheduler* scheduler, ApiScheduler::TaskId id)
    : state_(scheduler ? scheduler->state_
                       : std::weak_ptr<ApiScheduler::State>{}),
      id_(id) {}

void ScopedTask::Reset() {
  if (id_ != 0) {
    if (auto state = state_.lock()) {
      state->Cancel(id_);
    }
  }
  state_.reset();
  id_ = 0;
}

void ScopedTask::TriggerNow() {
  if (id_ != 0) {
    if (auto state = state_.lock()) {
      state->TriggerNow(id_);
    }
  }
}

bool ScopedTask::Active() const { return !state_.expired() && id_ != 0; }

ApiScheduler& GetApiScheduler() {
  static ApiScheduler scheduler;
  return scheduler;
}

}  // namespace taco
