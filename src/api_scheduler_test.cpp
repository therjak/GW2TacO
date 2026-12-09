#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <thread>

import taco.api_scheduler;

namespace {

using namespace std::chrono_literals;

TEST(ApiSchedulerTest, PostOnceExecutesTask) {
  taco::ApiScheduler scheduler(1);
  std::mutex mtx;
  std::condition_variable cv;
  int runs = 0;

  scheduler.PostOnce([&](std::stop_token) {
    {
      std::scoped_lock lock(mtx);
      ++runs;
    }
    cv.notify_all();
  });

  std::unique_lock lock(mtx);
  ASSERT_TRUE(cv.wait_for(lock, 2s, [&]() { return runs == 1; }));
  scheduler.Stop();
  EXPECT_EQ(runs, 1);
}

TEST(ApiSchedulerTest, SchedulePeriodicRunsAndCancels) {
  taco::ApiScheduler scheduler(1);
  std::mutex mtx;
  std::condition_variable cv;
  int runs = 0;

  auto id = scheduler.SchedulePeriodic(10ms, [&](std::stop_token) {
    {
      std::scoped_lock lock(mtx);
      ++runs;
    }
    cv.notify_all();
  });

  {
    std::unique_lock lock(mtx);
    ASSERT_TRUE(cv.wait_for(lock, 2s, [&]() { return runs >= 3; }));
  }

  scheduler.Cancel(id);
  std::this_thread::sleep_for(30ms);
  int count_after_cancel = 0;
  {
    std::scoped_lock lock(mtx);
    count_after_cancel = runs;
  }
  std::this_thread::sleep_for(40ms);
  {
    std::scoped_lock lock(mtx);
    EXPECT_EQ(runs, count_after_cancel);
  }
}

TEST(ApiSchedulerTest, ScopedTaskCancelsOnDestruction) {
  taco::ApiScheduler scheduler(1);
  std::atomic<int> runs{0};
  {
    auto id = scheduler.SchedulePeriodic(10ms, [&](std::stop_token) {
      runs.fetch_add(1);
    });
    taco::ScopedTask scoped(&scheduler, id);
    EXPECT_TRUE(scoped.Active());
    auto deadline = std::chrono::steady_clock::now() + 2s;
    while (runs.load() < 2 && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(5ms);
    }
    ASSERT_GE(runs.load(), 2);
  }

  std::this_thread::sleep_for(30ms);
  const int after_scope = runs.load();
  std::this_thread::sleep_for(40ms);
  EXPECT_EQ(runs.load(), after_scope);
}

TEST(ApiSchedulerTest, PeriodicDataPublishesSnapshots) {
  taco::ApiScheduler scheduler(1);
  taco::PeriodicData<int> data;
  std::atomic<int> counter{0};

  data.Start(scheduler, 10ms, [&](std::stop_token) -> std::optional<int> {
    return counter.fetch_add(1) + 1;
  });

  std::shared_ptr<const int> first;
  auto deadline = std::chrono::steady_clock::now() + 2s;
  while (!first && std::chrono::steady_clock::now() < deadline) {
    first = data.TakeNew();
    if (!first) std::this_thread::sleep_for(5ms);
  }
  ASSERT_NE(first, nullptr);
  EXPECT_GE(*first, 1);

  // Latest() returns the current snapshot without consuming it.
  auto latest = data.Latest();
  ASSERT_NE(latest, nullptr);
  EXPECT_GE(*latest, *first);

  data.Stop();
  EXPECT_FALSE(data.IsRunning());
  EXPECT_EQ(data.TakeNew(), nullptr);
}

TEST(ApiSchedulerTest, TriggerNowWakesLongIntervalTask) {
  taco::ApiScheduler scheduler(1);
  std::mutex mtx;
  std::condition_variable cv;
  int runs = 0;

  auto id = scheduler.SchedulePeriodic(
      60000ms,
      [&](std::stop_token) {
        {
          std::scoped_lock lock(mtx);
          ++runs;
        }
        cv.notify_all();
      },
      /*run_immediately=*/false);

  scheduler.TriggerNow(id);

  std::unique_lock lock(mtx);
  ASSERT_TRUE(cv.wait_for(lock, 2s, [&]() { return runs >= 1; }));
}

TEST(ApiSchedulerTest, StopSignalsStopTokenAndJoins) {
  taco::ApiScheduler scheduler(1);
  std::atomic<bool> started{false};
  std::atomic<bool> saw_stop{false};

  scheduler.PostOnce([&](std::stop_token st) {
    started.store(true);
    while (!st.stop_requested()) {
      std::this_thread::sleep_for(5ms);
    }
    saw_stop.store(true);
  });

  auto deadline = std::chrono::steady_clock::now() + 2s;
  while (!started.load() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(5ms);
  }
  ASSERT_TRUE(started.load());

  scheduler.Stop();
  EXPECT_TRUE(saw_stop.load());
}

TEST(ApiSchedulerTest, ScopedTaskSafeAfterSchedulerDestroyed) {
  taco::ScopedTask scoped;
  {
    taco::ApiScheduler scheduler(1);
    auto id = scheduler.SchedulePeriodic(
        60000ms, [](std::stop_token) {}, /*run_immediately=*/false);
    scoped = taco::ScopedTask(&scheduler, id);
    EXPECT_TRUE(scoped.Active());
  }

  EXPECT_FALSE(scoped.Active());
  scoped.TriggerNow();
  scoped.Reset();
  EXPECT_EQ(scoped.Id(), 0u);
}

TEST(ApiSchedulerTest, TriggerNowWhileRunningRerunsAfterCompletion) {
  taco::ApiScheduler scheduler(1);
  std::mutex mtx;
  std::condition_variable cv;
  int runs = 0;
  bool allow_finish = false;

  auto id = scheduler.SchedulePeriodic(60000ms, [&](std::stop_token) {
    std::unique_lock lock(mtx);
    ++runs;
    cv.notify_all();
    if (runs == 1) {
      cv.wait(lock, [&]() { return allow_finish; });
    }
  });

  {
    std::unique_lock lock(mtx);
    ASSERT_TRUE(cv.wait_for(lock, 2s, [&]() { return runs == 1; }));
  }

  scheduler.TriggerNow(id);

  {
    std::scoped_lock lock(mtx);
    allow_finish = true;
  }
  cv.notify_all();

  {
    std::unique_lock lock(mtx);
    ASSERT_TRUE(cv.wait_for(lock, 2s, [&]() { return runs >= 2; }));
  }
}

TEST(ApiSchedulerTest, SetPeriodicPausedPausesPeriodicButAllowsPostOnce) {
  taco::ApiScheduler scheduler(1);
  std::atomic<int> periodic_runs{0};
  std::mutex mtx;
  std::condition_variable cv;
  bool once_ran = false;

  scheduler.SetPeriodicPaused(true);
  scheduler.SchedulePeriodic(10ms, [&](std::stop_token) {
    periodic_runs.fetch_add(1);
  });

  scheduler.PostOnce([&](std::stop_token) {
    {
      std::scoped_lock lock(mtx);
      once_ran = true;
    }
    cv.notify_all();
  });

  {
    std::unique_lock lock(mtx);
    ASSERT_TRUE(cv.wait_for(lock, 2s, [&]() { return once_ran; }));
  }

  std::this_thread::sleep_for(40ms);
  EXPECT_EQ(periodic_runs.load(), 0);

  scheduler.SetPeriodicPaused(false);
  auto deadline = std::chrono::steady_clock::now() + 2s;
  while (periodic_runs.load() < 2 &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(5ms);
  }
  EXPECT_GE(periodic_runs.load(), 2);
}

TEST(ApiSchedulerTest, TaskDestructorCanCallSchedulerWithoutDeadlock) {
  taco::ApiScheduler scheduler(1);

  struct ReentrantGuard {
    taco::ApiScheduler* scheduler;
    std::atomic<int>* destroyed_count;
    ~ReentrantGuard() {
      scheduler->Cancel(999999);
      destroyed_count->fetch_add(1);
    }
  };

  std::atomic<int> destroyed{0};
  std::mutex mtx;
  std::condition_variable cv;
  bool once_ran = false;

  // 1. Destroyed in WorkerLoop after PostOnce finishes.
  auto guard1 = std::make_shared<ReentrantGuard>(&scheduler, &destroyed);
  scheduler.PostOnce([guard1 = std::move(guard1), &mtx, &cv,
                      &once_ran](std::stop_token) {
    {
      std::scoped_lock lock(mtx);
      once_ran = true;
    }
    cv.notify_all();
  });

  {
    std::unique_lock lock(mtx);
    ASSERT_TRUE(cv.wait_for(lock, 2s, [&]() { return once_ran; }));
  }

  // 2. Destroyed in Cancel() for a non-running task.
  auto guard2 = std::make_shared<ReentrantGuard>(&scheduler, &destroyed);
  auto id2 = scheduler.SchedulePeriodic(
      60000ms, [guard2 = std::move(guard2)](std::stop_token) {},
      /*run_immediately=*/false);
  scheduler.Cancel(id2);

  // 3. Destroyed in Stop() for a pending task.
  auto guard3 = std::make_shared<ReentrantGuard>(&scheduler, &destroyed);
  scheduler.SchedulePeriodic(
      60000ms, [guard3 = std::move(guard3)](std::stop_token) {},
      /*run_immediately=*/false);
  scheduler.Stop();

  EXPECT_EQ(destroyed.load(), 3);
}

TEST(ApiSchedulerTest, ExceptionInTaskDoesNotTerminateWorker) {
  taco::ApiScheduler scheduler(1);
  std::mutex mtx;
  std::condition_variable cv;
  int periodic_runs = 0;
  bool post_once_ran = false;

  scheduler.PostOnce([](std::stop_token) {
    throw std::runtime_error("boom");
  });

  scheduler.PostOnce([](std::stop_token) { throw 42; });

  scheduler.SchedulePeriodic(10ms, [&](std::stop_token) {
    int count = 0;
    {
      std::scoped_lock lock(mtx);
      count = ++periodic_runs;
    }
    cv.notify_all();
    if (count == 1) {
      throw std::runtime_error("first periodic run failed");
    }
  });

  scheduler.PostOnce([&](std::stop_token) {
    {
      std::scoped_lock lock(mtx);
      post_once_ran = true;
    }
    cv.notify_all();
  });

  std::unique_lock lock(mtx);
  ASSERT_TRUE(cv.wait_for(
      lock, 2s, [&]() { return post_once_ran && periodic_runs >= 2; }));
}

}  // namespace
