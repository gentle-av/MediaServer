#include "AudioOutputService.h"
#include "../../services/system/AlsaMixer.h"
#include <iostream>
#include <mutex>

AudioOutputService::AudioOutputService() {
  std::cout << "[AudioOutputService::ctor] constructed (lazy switcher)"
            << std::endl;
}

AudioOutputService::~AudioOutputService() = default;

std::unique_ptr<AudioOutputSwitcher> &AudioOutputService::getSwitcher() {
  if (!outputSwitcher) {
    std::lock_guard<std::mutex> lock(switcherMutex);
    if (!outputSwitcher) {
      outputSwitcher = std::make_unique<AudioOutputSwitcher>();
    }
  }
  return outputSwitcher;
}

int AudioOutputService::getVolume() const {
  return AlsaMixer::getInstance().getVolume();
}

void AudioOutputService::setVolume(int percent) {
  AlsaMixer::getInstance().setVolume(percent);
}

void AudioOutputService::adjustVolume(int delta) {
  if (delta > 0) {
    AlsaMixer::getInstance().increaseVolume(delta);
  } else {
    AlsaMixer::getInstance().decreaseVolume(-delta);
  }
}

void AudioOutputService::toggleMute() { AlsaMixer::getInstance().toggleMute(); }

bool AudioOutputService::isMuted() const {
  return AlsaMixer::getInstance().isMuted();
}

bool AudioOutputService::switchToSpeakers() {
  std::cout << "[AudioOutputService] Switching to Speakers via ALSA"
            << std::endl;
  return getSwitcher()->switchToSpeakers();
}

bool AudioOutputService::switchToHeadphones() {
  std::cout << "[AudioOutputService] Switching to Headphones via ALSA"
            << std::endl;
  return getSwitcher()->switchToHeadphones();
}

std::string AudioOutputService::getCurrentOutput() const {
  if (!outputSwitcher) {
    return "default";
  }
  return outputSwitcher->getCurrentOutput();
}

std::vector<std::string> AudioOutputService::getAvailableOutputs() const {
  if (!outputSwitcher) {
    return {};
  }
  return outputSwitcher->getAvailableOutputs();
}
