#ifndef RING_BUFFER_HPP
#define RING_BUFFER_HPP

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace ffb {

template <typename T, std::size_t N>
class RingBuffer {
  static_assert(N >= 2U, "RingBuffer capacity must be at least 2");
  static_assert((N & (N - 1U)) == 0U,
                "RingBuffer capacity must be a power of 2");

public:
  bool push(const T& item) {
    const uint32_t head = head_.load(std::memory_order_relaxed);
    const uint32_t tail = tail_.load(std::memory_order_acquire);
    if (static_cast<uint32_t>(head - tail) >= static_cast<uint32_t>(N)) {
      return false;
    }
    buffer_[head & kMask] = item;
    head_.store(head + 1U, std::memory_order_release);
    return true;
  }

  bool pop(T& item) {
    const uint32_t tail = tail_.load(std::memory_order_relaxed);
    const uint32_t head = head_.load(std::memory_order_acquire);
    if (head == tail) {
      return false;
    }
    item = buffer_[tail & kMask];
    tail_.store(tail + 1U, std::memory_order_release);
    return true;
  }

  bool peek(T& item) const {
    const uint32_t tail = tail_.load(std::memory_order_relaxed);
    const uint32_t head = head_.load(std::memory_order_acquire);
    if (head == tail) {
      return false;
    }
    item = buffer_[tail & kMask];
    return true;
  }

  std::size_t size() const {
    const uint32_t tail = tail_.load(std::memory_order_acquire);
    const uint32_t head = head_.load(std::memory_order_acquire);
    const uint32_t diff = static_cast<uint32_t>(head - tail);
    return (diff > static_cast<uint32_t>(N)) ? N : static_cast<std::size_t>(diff);
  }

  constexpr std::size_t capacity() const {
    return N;
  }

  bool empty() const {
    return head_.load(std::memory_order_acquire) ==
           tail_.load(std::memory_order_acquire);
  }

  bool full() const {
    return size() >= N;
  }

  void clear() {
    tail_.store(head_.load(std::memory_order_acquire),
                std::memory_order_release);
  }

private:
  static constexpr uint32_t kMask = static_cast<uint32_t>(N - 1U);

  T                     buffer_[N]{};
  std::atomic<uint32_t> head_{0U};
  std::atomic<uint32_t> tail_{0U};
};

} // namespace ffb

#endif /* RING_BUFFER_HPP */
