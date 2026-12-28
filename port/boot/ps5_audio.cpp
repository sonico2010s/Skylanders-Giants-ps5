#include "ps5_audio.h"

#include <rex/audio/audio_driver.h>
#include <rex/audio/conversion.h>
#include <rex/audio/downmix.h>
#include <rex/logging.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#if defined(__PROSPERO__)
extern "C" {
int sceAudioOutInit(void);
int sceAudioOutOpen(int user, int type, int index, unsigned length, unsigned frequency,
                    unsigned format);
int sceAudioOutOutput(int handle, const void* samples);
int sceAudioOutClose(int handle);
}
#endif

namespace ps5 {
namespace {

// One guest frame is 256 samples of six channels at 48 kHz, planar and
// big-endian: the same length as one buffer of the console's output.
constexpr unsigned kSamples = 256, kGuestFloats = kSamples * 6, kRate = 48000;

class Driver final : public rex::audio::AudioDriver {
 public:
  Driver(rex::memory::Memory* memory, rex::thread::Semaphore* semaphore)
      : AudioDriver(memory), semaphore_(semaphore) {}
  ~Driver() override {
    running_ = false;
    if (thread_.joinable())
      thread_.join();
#if defined(__PROSPERO__)
    if (handle_ >= 0)
      sceAudioOutClose(handle_);
#endif
  }

  // Without an output the frames are still taken at their pace, so that the
  // game goes on without sound.
  void Start() {
#if defined(__PROSPERO__)
    sceAudioOutInit();  // fails harmlessly when already done
    constexpr int kSystemUser = 0xFF, kMainPort = 0, kStereoFloat = 4;
    handle_ = sceAudioOutOpen(kSystemUser, kMainPort, 0, kSamples, kRate, kStereoFloat);
    if (handle_ < 0)
      REXAPU_ERROR("sceAudioOutOpen failed: {:08X}", uint32_t(handle_));
    else
      REXAPU_INFO("audio: main output open, handle {}", handle_);
#endif
    running_ = true;
    thread_ = std::thread([this] { Play(); });
  }

  void SubmitFrame(uint32_t frame_ptr) override {
    const float* input = memory_->TranslateVirtual<const float*>(frame_ptr);
    std::lock_guard<std::mutex> lock(mutex_);
    queued_.emplace_back(input, input + kGuestFloats);
  }

 private:
  void Play() {
    alignas(16) float output[kSamples * 2];
    std::vector<float> frame;
    auto next = std::chrono::steady_clock::now();
    while (running_) {
      {
        std::lock_guard<std::mutex> lock(mutex_);
        frame.clear();
        if (!queued_.empty()) {
          frame = std::move(queued_.front());
          queued_.pop_front();
        }
      }
      const bool played = !frame.empty();
      if (played) {
        rex::audio::conversion::sequential_6_BE_to_interleaved_2_LE(
            output, frame.data(), kSamples, rex::audio::GetStereoFold(),
            rex::audio::GetOutputGain());
      } else {
        std::memset(output, 0, sizeof(output));
      }
      bool paced = false;
#if defined(__PROSPERO__)
      // Returns when the output has room, which paces this thread.
      paced = handle_ >= 0 && sceAudioOutOutput(handle_, output) >= 0;
#endif
      if (!paced) {
        next += std::chrono::nanoseconds(1000000000ull * kSamples / kRate);
        const auto now = std::chrono::steady_clock::now();
        if (now - next > std::chrono::milliseconds(100))
          next = now;
        std::this_thread::sleep_until(next);
      }
      if (played)
        semaphore_->Release(1, nullptr);  // the guest may make another frame
    }
  }

  rex::thread::Semaphore* semaphore_;
  int handle_ = -1;
  std::atomic<bool> running_{false};
  std::thread thread_;
  std::mutex mutex_;
  std::deque<std::vector<float>> queued_;
};

}  // namespace

X_STATUS AudioSystem::CreateDriver(size_t, rex::thread::Semaphore* semaphore,
                                   rex::audio::AudioDriver** out_driver) {
  auto* driver = new Driver(memory_, semaphore);
  driver->Start();
  *out_driver = driver;
  return X_STATUS_SUCCESS;
}

void AudioSystem::DestroyDriver(rex::audio::AudioDriver* driver) {
  delete driver;
}

}  // namespace ps5
