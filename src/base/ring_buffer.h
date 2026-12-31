// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/base/assert.h"

template <typename ItemType, int32_t SIZE>
class RingBuffer {
  static_assert(SIZE > 0, "RingBuffer SIZE must be positive");

 public:
  explicit RingBuffer() = default;

  void Add(const ItemType& item) {
    array_[head_] = item;
    head_ = (head_ + 1) % SIZE;
    if (count_ < SIZE) {
      ++count_;
    }
  }

  RingBuffer<ItemType, SIZE>& operator+=(const ItemType& item) {
    Add(item);
    return *this;
  }

  const ItemType& operator[](const int32_t idx) const {
    BASEASSERT(idx >= 0 && idx < count_);
    const size_t start = (count_ == SIZE) ? static_cast<size_t>(head_) : 0;
    return array_[(start + static_cast<size_t>(idx)) %
                  static_cast<size_t>(SIZE)];
  }

  ItemType& operator[](const int32_t idx) {
    BASEASSERT(idx >= 0 && idx < count_);
    const size_t start = (count_ == SIZE) ? static_cast<size_t>(head_) : 0;
    return array_[(start + static_cast<size_t>(idx)) %
                  static_cast<size_t>(SIZE)];
  }

  [[nodiscard]] int32_t NumItems() const { return count_; }

  void Flush() {
    array_.fill({});
    head_ = 0;
    count_ = 0;
  }

 private:
  std::array<ItemType, SIZE> array_{};
  int32_t head_ = 0;
  int32_t count_ = 0;
};
