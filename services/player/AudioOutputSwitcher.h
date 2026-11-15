#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

class AudioOutputSwitcher {
public:
  AudioOutputSwitcher();
  ~AudioOutputSwitcher();
  bool switchToSpeakers();
  bool switchToHeadphones();
  std::string getCurrentOutput();
  std::vector<std::string> getAvailableOutputs() const;

private:
  void ensureInitialized();
  std::string currentOutput;
  mutable std::mutex initMutex;
  std::atomic<bool> initialized{false};
};
