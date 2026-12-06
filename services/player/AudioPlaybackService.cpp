#include "AudioPlaybackService.h"
#include <mutex>

AudioPlaybackService::AudioPlaybackService(
    std::unique_ptr<MpvIpcClient> ipcClient)
    : ipcClient(std::move(ipcClient)) {}

AudioPlaybackService::~AudioPlaybackService() {
  if (pollerThread.joinable()) {
    pollerThread.request_stop();
    pollerThread.join();
  }
}

void AudioPlaybackService::ensurePollerStarted() {
  if (pollerStarted.load(std::memory_order_acquire)) {
    return;
  }
  std::lock_guard<std::mutex> lock(pollerStartMutex);
  if (pollerStarted.load(std::memory_order_relaxed)) {
    return;
  }
  pollerThread = std::jthread(
      [this](std::stop_token stopToken) { this->pollerLoop(stopToken); });
  pollerStarted.store(true, std::memory_order_release);
}

void AudioPlaybackService::pollerLoop(std::stop_token stopToken) {
  while (!stopToken.stop_requested()) {
    if (!pollerEnabled.load()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
      continue;
    }
    int mpvPos =
        static_cast<int>(ipcClient->parseResponseValue(ipcClient->sendCommand(
            R"({"command": ["get_property", "playlist-pos"]})")));
    nlohmann::json snapshot;
    {
      std::unique_lock lock(serviceMutex);
      if (currentTracks.empty()) {
        lock.unlock();
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        continue;
      }
      if (mpvPos >= 0 && mpvPos < static_cast<int>(currentTracks.size()) &&
          mpvPos != currentIndex) {
        currentIndex = mpvPos;
      }
      snapshot["currentIndex"] = currentIndex;
      snapshot["totalTracks"] = static_cast<int>(currentTracks.size());
      snapshot["currentTrack"] =
          (currentIndex >= 0 &&
           currentIndex < static_cast<int>(currentTracks.size()))
              ? currentTracks[currentIndex]
              : "";
      snapshot["isPlaying"] = isPlaying;
    }
    std::string pauseResp =
        ipcClient->sendCommand(R"({"command": ["get_property", "pause"]})");
    bool paused = pauseResp.find("\"data\":true") != std::string::npos;
    double currentTime = ipcClient->parseResponseValue(
        ipcClient->sendCommand(R"({"command": ["get_property", "time-pos"]})"));
    double duration = ipcClient->parseResponseValue(
        ipcClient->sendCommand(R"({"command": ["get_property", "duration"]})"));
    snapshot["currentTime"] = currentTime;
    snapshot["duration"] = duration > 0 ? duration : 0.0;
    snapshot["progress"] = duration > 0 ? (currentTime / duration * 100) : 0.0;
    snapshot["isPlaying"] = snapshot.value("isPlaying", false) && !paused;
    snapshot["paused"] = paused;
    {
      std::unique_lock cacheLock(cacheMutex);
      cachedState = snapshot;
      cachedStateTime = std::chrono::steady_clock::now();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
}

void AudioPlaybackService::setPlaylist(std::vector<std::string> tracks,
                                       int initialIndex) {
  ensurePollerStarted();
  const uint64_t gen = ++playlistGeneration;
  {
    std::unique_lock lock(serviceMutex);
    currentTracks = std::move(tracks);
    currentIndex = -1;
    isPlaying = false;
    if (currentTracks.empty()) {
      pollerEnabled.store(false);
      return;
    }
  }
  std::thread([this, initialIndex, gen]() {
    if (playlistGeneration.load() != gen) {
      return;
    }
    std::vector<std::string> localTracks;
    {
      std::shared_lock lock(serviceMutex);
      localTracks = currentTracks;
    }
    if (localTracks.empty() || playlistGeneration.load() != gen) {
      return;
    }
    ipcClient->startMpvIfNeeded();
    ipcClient->sendCommand(R"({"command": ["stop"]})");
    ipcClient->sendCommand(R"({"command": ["playlist-clear"]})");
    for (size_t i = 0; i < localTracks.size(); ++i) {
      if (playlistGeneration.load() != gen) {
        return;
      }
      nlohmann::json item;
      item["command"] =
          nlohmann::json::array({"loadfile", localTracks[i], "append"});
      ipcClient->sendCommand(item.dump());
    }
    if (playlistGeneration.load() != gen) {
      return;
    }
    if (initialIndex >= 0 &&
        initialIndex < static_cast<int>(localTracks.size())) {
      {
        std::unique_lock lock(serviceMutex);
        currentIndex = initialIndex;
        isPlaying = true;
      }
      nlohmann::json playCmd;
      playCmd["command"] =
          nlohmann::json::array({"playlist-play-index", initialIndex});
      ipcClient->sendCommand(playCmd.dump());
      nlohmann::json unpauseCmd;
      unpauseCmd["command"] =
          nlohmann::json::array({"set_property", "pause", false});
      ipcClient->sendCommand(unpauseCmd.dump());
    }
    pollerEnabled.store(true);
  }).detach();
}

void AudioPlaybackService::loadTrackByIndex(int index) {
  {
    std::unique_lock lock(serviceMutex);
    if (index < 0 || index >= static_cast<int>(currentTracks.size())) {
      return;
    }
    currentIndex = index;
    isPlaying = true;
  }
  nlohmann::json cmd;
  cmd["command"] = nlohmann::json::array({"playlist-play-index", index});
  ipcClient->sendCommand(cmd.dump());
  nlohmann::json unpauseCmd;
  unpauseCmd["command"] =
      nlohmann::json::array({"set_property", "pause", false});
  ipcClient->sendCommand(unpauseCmd.dump());
  pollerEnabled.store(true);
}

void AudioPlaybackService::togglePause(bool pause) {
  nlohmann::json cmd;
  cmd["command"] = nlohmann::json::array({"set_property", "pause", pause});
  ipcClient->sendCommand(cmd.dump());
}

void AudioPlaybackService::stop() {
  ++playlistGeneration;
  pollerEnabled.store(false);
  ipcClient->sendCommand(R"({"command": ["stop"]})");
  ipcClient->sendCommand(R"({"command": ["playlist-clear"]})");
  {
    std::unique_lock lock(serviceMutex);
    currentTracks.clear();
    currentIndex = -1;
    isPlaying = false;
  }
  {
    std::unique_lock cacheLock(cacheMutex);
    cachedState = nlohmann::json{{"currentIndex", -1}, {"totalTracks", 0},
                                 {"currentTrack", ""}, {"isPlaying", false},
                                 {"paused", false},    {"currentTime", 0.0},
                                 {"duration", 0.0},    {"progress", 0.0}};
    cachedStateTime = std::chrono::steady_clock::now();
  }
}

void AudioPlaybackService::seek(double seconds) {
  nlohmann::json cmd;
  cmd["command"] = nlohmann::json::array({"seek", seconds, "absolute"});
  ipcClient->sendCommand(cmd.dump());
}

nlohmann::json AudioPlaybackService::getPlaybackState() const {
  std::shared_lock cacheLock(cacheMutex);
  return cachedState;
}

nlohmann::json AudioPlaybackService::getTimeInfo() const {
  std::shared_lock cacheLock(cacheMutex);
  nlohmann::json result;
  result["currentTime"] = cachedState.value("currentTime", 0.0);
  result["duration"] = cachedState.value("duration", 0.0);
  return result;
}
