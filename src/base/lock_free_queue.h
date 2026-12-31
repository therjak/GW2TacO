#pragma once

#include <atomic>
#include <cstddef>
#include <optional>
#include <utility>

// Simple SPSC Lock-Free Queue
template <typename T>
class LockFreeQueue {
 private:
  struct Node {
    std::optional<T> data;
    std::atomic<Node*> next{nullptr};

    Node() = default;
    explicit Node(const T& val) : data(val) {}
    explicit Node(T&& val) : data(std::move(val)) {}
  };

  static constexpr size_t kCacheLineSize = 64;

  // head_ is owned by the consumer, tail_ by the producer.
  alignas(kCacheLineSize) Node* head_;
  alignas(kCacheLineSize) Node* tail_;

 public:
  LockFreeQueue() {
    Node* dummy = new Node();
    head_ = dummy;
    tail_ = dummy;
  }

  ~LockFreeQueue() {
    while (Node* current = head_) {
      head_ = current->next.load(std::memory_order_relaxed);
      delete current;
    }
  }

  LockFreeQueue(const LockFreeQueue&) = delete;
  LockFreeQueue& operator=(const LockFreeQueue&) = delete;
  LockFreeQueue(LockFreeQueue&&) = delete;
  LockFreeQueue& operator=(LockFreeQueue&&) = delete;

  void push(const T& value) {
    Node* new_node = new Node(value);
    tail_->next.store(new_node, std::memory_order_release);
    tail_ = new_node;
  }

  void push(T&& value) {
    Node* new_node = new Node(std::move(value));
    tail_->next.store(new_node, std::memory_order_release);
    tail_ = new_node;
  }

  std::optional<T> pop() {
    Node* next_node = head_->next.load(std::memory_order_acquire);
    if (next_node == nullptr) {
      return std::nullopt;  // Queue is empty
    }

    std::optional<T> result = std::move(next_node->data);
    next_node->data.reset();

    Node* old_head = head_;
    head_ = next_node;
    delete old_head;

    return result;
  }
};
