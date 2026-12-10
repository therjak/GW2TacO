module;

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <utility>

export module taco.api_scheduler;

export namespace taco {

class ApiScheduler {
 public:
  using TaskId = uint64_t;
  using Clock = std::chrono::steady_clock;

  explicit ApiScheduler(size_t worker_count = 2);
  ~ApiScheduler();

  ApiScheduler(const ApiScheduler&) = delete;
  ApiScheduler& operator=(const ApiScheduler&) = delete;

  TaskId SchedulePeriodic(std::chrono::milliseconds interval,
                          std::function<void(std::stop_token)> task,
                          bool run_immediately = true);
  TaskId PostOnce(std::function<void(std::stop_token)> task);

  void TriggerNow(TaskId id);
  void Cancel(TaskId id);
  void SetPeriodicPaused(bool paused);
  void Stop();

 private:
  friend class ScopedTask;
  struct State;

  std::shared_ptr<State> state_;
};

class ScopedTask {
 public:
  ScopedTask() = default;
  ScopedTask(ApiScheduler* scheduler, ApiScheduler::TaskId id);

  ~ScopedTask() { Reset(); }

  ScopedTask(const ScopedTask&) = delete;
  ScopedTask& operator=(const ScopedTask&) = delete;

  ScopedTask(ScopedTask&& other) noexcept
      : state_(std::move(other.state_)),
        id_(std::exchange(other.id_, 0)) {
    other.state_.reset();
  }

  ScopedTask& operator=(ScopedTask&& other) noexcept {
    if (this != &other) {
      Reset();
      state_ = std::move(other.state_);
      other.state_.reset();
      id_ = std::exchange(other.id_, 0);
    }
    return *this;
  }

  void Reset();
  void TriggerNow();

  [[nodiscard]] bool Active() const;
  [[nodiscard]] ApiScheduler::TaskId Id() const { return id_; }

 private:
  std::weak_ptr<ApiScheduler::State> state_;
  ApiScheduler::TaskId id_ = 0;
};

template <typename T>
class PeriodicData {
 public:
  PeriodicData() = default;
  ~PeriodicData() = default;

  PeriodicData(const PeriodicData&) = delete;
  PeriodicData& operator=(const PeriodicData&) = delete;

  void Start(ApiScheduler& scheduler, std::chrono::milliseconds interval,
             std::function<std::optional<T>(std::stop_token)> fetcher,
             bool run_immediately = true) {
    Stop();
    auto state = std::make_shared<State>();
    state_ = state;
    consumed_version_ = 0;

    auto task_id = scheduler.SchedulePeriodic(
        interval,
        [state = std::move(state),
         fetcher = std::move(fetcher)](std::stop_token st) {
          if (st.stop_requested()) return;
          auto result = fetcher(st);
          if (!result.has_value() || st.stop_requested()) return;
          auto snapshot = std::make_shared<const T>(std::move(*result));
          std::scoped_lock lock(state->mutex);
          state->latest = std::move(snapshot);
          ++state->version;
        },
        run_immediately);
    task_ = ScopedTask(&scheduler, task_id);
  }

  void Stop() {
    task_.Reset();
    state_.reset();
    consumed_version_ = 0;
  }

  void TriggerNow() { task_.TriggerNow(); }

  [[nodiscard]] bool IsRunning() const { return task_.Active(); }

  [[nodiscard]] std::shared_ptr<const T> TakeNew() {
    if (!state_) return nullptr;
    std::scoped_lock lock(state_->mutex);
    if (state_->version == consumed_version_) return nullptr;
    consumed_version_ = state_->version;
    return state_->latest;
  }

  [[nodiscard]] std::shared_ptr<const T> Latest() const {
    if (!state_) return nullptr;
    std::scoped_lock lock(state_->mutex);
    return state_->latest;
  }

 private:
  struct State {
    std::mutex mutex;
    std::shared_ptr<const T> latest;
    uint64_t version = 0;
  };

  ScopedTask task_;
  std::shared_ptr<State> state_;
  uint64_t consumed_version_ = 0;
};

ApiScheduler& GetApiScheduler();

}  // namespace taco
