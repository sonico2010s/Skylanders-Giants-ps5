#pragma once
// The game's sound on the console's main output (libSceAudioOut). On a PC the
// same code runs and only keeps the pace, for testing.

#include <rex/audio/audio_system.h>

#include <memory>

namespace ps5 {

using rex::X_RESULT;
using rex::X_STATUS;

class AudioSystem final : public rex::audio::AudioSystem {
 public:
  explicit AudioSystem(rex::runtime::FunctionDispatcher* dispatcher)
      : rex::audio::AudioSystem(dispatcher) {}
  static std::unique_ptr<rex::audio::AudioSystem> Create(
      rex::runtime::FunctionDispatcher* dispatcher) {
    return std::make_unique<AudioSystem>(dispatcher);
  }

 protected:
  X_STATUS CreateDriver(size_t index, rex::thread::Semaphore* semaphore,
                        rex::audio::AudioDriver** out_driver) override;
  void DestroyDriver(rex::audio::AudioDriver* driver) override;
};

}  // namespace ps5
