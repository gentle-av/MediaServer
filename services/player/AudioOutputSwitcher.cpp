#include "services/player/AudioOutputSwitcher.h"
#include "services/system/AlsaMixer.h"
#include "services/system/WpVolumeControl.h"
#include <iostream>

AudioOutputSwitcher::AudioOutputSwitcher() {
  std::cout << "[AudioOutputSwitcher::ctor] constructed (lazy init)"
            << std::endl;
}
AudioOutputSwitcher::~AudioOutputSwitcher() = default;

void AudioOutputSwitcher::ensureInitialized() {
  if (initialized.load(std::memory_order_acquire)) {
    return;
  }
  std::lock_guard<std::mutex> lock(initMutex);
  if (initialized.load(std::memory_order_relaxed)) {
    return;
  }
  try {
    int vol = WpVolumeControl::getInstance().getVolume();
    if (vol >= 0) {
      currentOutput = WpVolumeControl::getInstance().getCurrentOutput();
    }
  } catch (...) {
    currentOutput = "unknown";
  }
  initialized.store(true, std::memory_order_release);
}

bool AudioOutputSwitcher::switchToSpeakers() {
  bool ok = AlsaMixer::getInstance().switchToSpeakers();
  if (ok) {
    std::lock_guard<std::mutex> lock(initMutex);
    currentOutput = "speakers";
  }
  return ok;
}

bool AudioOutputSwitcher::switchToHeadphones() {
  bool ok = AlsaMixer::getInstance().switchToHeadphones();
  if (ok) {
    std::lock_guard<std::mutex> lock(initMutex);
    currentOutput = "headphones";
  }
  return ok;
}

std::string AudioOutputSwitcher::getCurrentOutput() {
  std::string realOutput = AlsaMixer::getInstance().getCurrentOutput();
  {
    std::lock_guard<std::mutex> lock(initMutex);
    currentOutput = realOutput;
  }
  return realOutput;
}

std::vector<std::string> AudioOutputSwitcher::getAvailableOutputs() const {
  return WpVolumeControl::getInstance().getAvailableOutputs();
}
