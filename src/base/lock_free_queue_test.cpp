// SPDX-License-Identifier: Apache-2.0
#include "src/base/lock_free_queue.h"

#include <gtest/gtest.h>

#include <memory>
#include <thread>
#include <type_traits>

namespace {

static_assert(!std::is_copy_constructible_v<LockFreeQueue<int>>);
static_assert(!std::is_copy_assignable_v<LockFreeQueue<int>>);
static_assert(!std::is_move_constructible_v<LockFreeQueue<int>>);
static_assert(!std::is_move_assignable_v<LockFreeQueue<int>>);

struct NonDefaultMoveOnly {
  explicit NonDefaultMoveOnly(int v) : value(v) {}
  NonDefaultMoveOnly(const NonDefaultMoveOnly&) = delete;
  NonDefaultMoveOnly& operator=(const NonDefaultMoveOnly&) = delete;
  NonDefaultMoveOnly(NonDefaultMoveOnly&&) = default;
  NonDefaultMoveOnly& operator=(NonDefaultMoveOnly&&) = default;
  int value;
};

TEST(LockFreeQueueTest, EmptyPopReturnsNullopt) {
  LockFreeQueue<int> queue;
  EXPECT_FALSE(queue.pop().has_value());
}

TEST(LockFreeQueueTest, FifoOrder) {
  LockFreeQueue<int> queue;
  const int a = 1;
  queue.push(a);
  queue.push(2);
  queue.push(3);

  EXPECT_EQ(queue.pop(), 1);
  EXPECT_EQ(queue.pop(), 2);
  EXPECT_EQ(queue.pop(), 3);
  EXPECT_FALSE(queue.pop().has_value());
}

TEST(LockFreeQueueTest, MoveOnlyAndNonDefaultConstructible) {
  LockFreeQueue<NonDefaultMoveOnly> queue;
  queue.push(NonDefaultMoveOnly(42));
  auto item = queue.pop();
  ASSERT_TRUE(item.has_value());
  EXPECT_EQ(item->value, 42);
  EXPECT_FALSE(queue.pop().has_value());
}

TEST(LockFreeQueueTest, PoppedResourceReleasedImmediately) {
  LockFreeQueue<std::shared_ptr<int>> queue;
  std::weak_ptr<int> weak;
  {
    auto sp = std::make_shared<int>(99);
    weak = sp;
    queue.push(std::move(sp));
  }
  EXPECT_FALSE(weak.expired());
  {
    auto popped = queue.pop();
    ASSERT_TRUE(popped.has_value());
    EXPECT_EQ(**popped, 99);
  }
  EXPECT_TRUE(weak.expired());
}

TEST(LockFreeQueueTest, SingleProducerSingleConsumerConcurrent) {
  constexpr int kCount = 50000;
  LockFreeQueue<int> queue;

  std::thread producer([&]() {
    for (int i = 0; i < kCount; ++i) {
      queue.push(i);
    }
  });

  int expected = 0;
  while (expected < kCount) {
    if (auto val = queue.pop()) {
      ASSERT_EQ(*val, expected);
      ++expected;
    }
  }

  producer.join();
  EXPECT_FALSE(queue.pop().has_value());
}

}  // namespace
