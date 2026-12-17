// Two frames take turns: while the card draws one, the next is written down. Whoever has something for
// the card between two frames adds it to the one that is being written.
#pragma once
#include "vulkan/commands.hpp"

namespace iso {

class Frames {
 public:
  explicit Frames(Device& device);
  ~Frames();
  Frames(const Frames&) = delete;

  // What the next frame starts with. Waits for the card if it lies two frames behind.
  Commands& commands();
  Uploads& uploads();

  // Sends the frame off and returns the number of its batch.
  uint64_t submit(std::span<const VkSemaphoreSubmitInfo> waits = {}, std::span<const VkSemaphoreSubmitInfo> signals = {});

  // Which of the two is being written. Everything that the processor writes directly exists twice.
  uint32_t turn() const { return turn_; }
  // Milliseconds the card took for the last frame that is known to be done.
  float gpuMilliseconds() const { return milliseconds_; }

  static constexpr uint32_t count = 2;

 private:
  struct Frame {
    explicit Frame(Device& device) : uploads(device, 4 << 20) {}
    VkCommandPool pool = nullptr;
    Commands commands;
    Uploads uploads;
    VkQueryPool times = nullptr;
    uint64_t batch = 0;
  };
  void begin();

  Device& device_;
  std::array<Frame, count> frames_;
  uint32_t turn_ = 0;
  bool is_open_ = false;
  float milliseconds_ = 0;
};

}  // namespace iso
