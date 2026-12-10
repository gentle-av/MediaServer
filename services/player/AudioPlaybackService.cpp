#include "AudioPlaybackService.h"

#include <algorithm>
#include <iostream>
#include <random>

AudioPlaybackService::AudioPlaybackService() {
  mpv = mpv_create();
  if (!mpv) {
    std::cerr << "[AudioPlaybackService] Failed to create mpv handle"
              << std::endl;
    return;
  }
  mpv_set_option_string(mpv, "audio-display", "no");
  mpv_set_option_string(mpv, "idle", "yes");
  mpv_set_option_string(mpv, "keep-open", "no");
  mpv_set_option_string(mpv, "gapless-audio", "yes");
  if (mpv_initialize(mpv) < 0) {
    std::cerr << "[AudioPlaybackService] Failed to initialize mpv" << std::endl;
    mpv_terminate_destroy(mpv);
    mpv = nullptr;
    return;
  }
  mpv_observe_property(mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv, 0, "duration", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv, 0, "pause", MPV_FORMAT_FLAG);
  eventThread =
      std::jthread([this](std::stop_token st) { this->eventLoop(st); });
}

AudioPlaybackService::~AudioPlaybackService() {
  eventThread.request_stop();
  if (eventThread.joinable()) {
    eventThread.join();
  }
  if (mpv) {
    mpv_terminate_destroy(mpv);
    mpv = nullptr;
  }
}

bool AudioPlaybackService::sendCommand(
    const std::vector<std::string> &command) {
  if (!mpv || command.empty()) {
    return false;
  }
  std::vector<const char *> args;
  args.reserve(command.size() + 1);
  for (const auto &arg : command) {
    args.push_back(arg.c_str());
  }
  args.push_back(nullptr);
  int rc = mpv_command(mpv, args.data());
  return rc >= 0;
}

bool AudioPlaybackService::setPlaylist(const std::vector<std::string> &paths,
                                       int startIndex) {
  if (!mpv || paths.empty()) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex);
  tracks = paths;
  if (startIndex < 0 || startIndex >= static_cast<int>(tracks.size())) {
    startIndex = 0;
  }
  currentIndex.store(startIndex);
  return loadTrack(startIndex);
}

bool AudioPlaybackService::updatePlaylistOrder(
    const std::vector<std::string> &paths) {
  int idx = currentIndex.load();
  return updatePlaylistOrder(paths, idx);
}

bool AudioPlaybackService::updatePlaylistOrder(
    const std::vector<std::string> &paths, int currentIndexValue) {
  if (paths.empty()) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex);
  tracks = paths;
  if (currentIndexValue < 0 ||
      currentIndexValue >= static_cast<int>(tracks.size())) {
    currentIndexValue = 0;
  }
  currentIndex.store(currentIndexValue);
  return true;
}

bool AudioPlaybackService::loadTrack(int index) {
  if (!mpv) {
    return false;
  }
  if (index < 0 || index >= static_cast<int>(tracks.size())) {
    return false;
  }
  const std::string &path = tracks[index];
  std::vector<std::string> command = {"loadfile", path, "replace"};
  if (!sendCommand(command)) {
    std::cerr << "[AudioPlaybackService] Failed to load: " << path << std::endl;
    return false;
  }
  return true;
}

bool AudioPlaybackService::loadTrackByIndex(int index) {
  if (!mpv) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex);
  if (index < 0 || index >= static_cast<int>(tracks.size())) {
    return false;
  }
  currentIndex.store(index);
  return loadTrack(index);
}

bool AudioPlaybackService::play() {
  if (!mpv) {
    return false;
  }
  return sendCommand({"set", "pause", "no"});
}

bool AudioPlaybackService::pause() {
  if (!mpv) {
    return false;
  }
  return sendCommand({"set", "pause", "yes"});
}

bool AudioPlaybackService::togglePause() {
  if (!mpv) {
    return false;
  }
  return sendCommand({"cycle", "pause"});
}

bool AudioPlaybackService::togglePause(bool forcePause) {
  if (!mpv) {
    return false;
  }
  return sendCommand({"set", "pause", forcePause ? "yes" : "no"});
}

bool AudioPlaybackService::stop() {
  if (!mpv) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex);
  tracks.clear();
  currentIndex.store(0);
  return sendCommand({"stop"});
}

bool AudioPlaybackService::next() {
  int idx = currentIndex.load() + 1;
  int total = 0;
  {
    std::lock_guard<std::mutex> lock(mutex);
    total = static_cast<int>(tracks.size());
  }
  if (total == 0) {
    return false;
  }
  if (idx >= total) {
    if (!looping.load()) {
      return false;
    }
    idx = 0;
  }
  currentIndex.store(idx);
  return loadTrack(idx);
}

bool AudioPlaybackService::previous() {
  int idx = currentIndex.load() - 1;
  if (idx < 0) {
    return false;
  }
  currentIndex.store(idx);
  return loadTrack(idx);
}

bool AudioPlaybackService::seek(double seconds) {
  if (!mpv) {
    return false;
  }
  return sendCommand({"seek", std::to_string(seconds), "absolute"});
}

bool AudioPlaybackService::setVolume(int percent) {
  if (!mpv) {
    return false;
  }
  if (percent < 0) {
    percent = 0;
  }
  if (percent > 100) {
    percent = 100;
  }
  lastVolume.store(percent);
  if (muted.load()) {
    return true;
  }
  return sendCommand({"set", "volume", std::to_string(percent)});
}

int AudioPlaybackService::getVolume() const { return lastVolume.load(); }

bool AudioPlaybackService::toggleMute() {
  if (!mpv) {
    return false;
  }
  bool newMuted = !muted.load();
  muted.store(newMuted);
  if (newMuted) {
    return sendCommand({"set", "volume", "0"});
  }
  return sendCommand({"set", "volume", std::to_string(lastVolume.load())});
}

bool AudioPlaybackService::isMuted() const { return muted.load(); }

bool AudioPlaybackService::isPlaying() const {
  if (!mpv) {
    return false;
  }
  int paused = 1;
  mpv_get_property(mpv, "pause", MPV_FORMAT_FLAG, &paused);
  int idle = 1;
  mpv_get_property(mpv, "idle-active", MPV_FORMAT_FLAG, &idle);
  return paused == 0 && idle == 0;
}

bool AudioPlaybackService::isPaused() const {
  if (!mpv) {
    return false;
  }
  int paused = 0;
  mpv_get_property(mpv, "pause", MPV_FORMAT_FLAG, &paused);
  return paused == 1;
}

double AudioPlaybackService::getCurrentTime() const {
  if (!mpv) {
    return 0.0;
  }
  double value = 0.0;
  mpv_get_property(mpv, "time-pos", MPV_FORMAT_DOUBLE, &value);
  return value;
}

double AudioPlaybackService::getDuration() const {
  if (!mpv) {
    return 0.0;
  }
  double value = 0.0;
  mpv_get_property(mpv, "duration", MPV_FORMAT_DOUBLE, &value);
  return value;
}

int AudioPlaybackService::getCurrentIndex() const {
  return currentIndex.load();
}

std::vector<std::string> AudioPlaybackService::getPlaylist() const {
  std::lock_guard<std::mutex> lock(mutex);
  return tracks;
}

Json::Value AudioPlaybackService::getPlaybackState() const {
  Json::Value state;
  state["playing"] = isPlaying();
  state["paused"] = isPaused();
  state["volume"] = getVolume();
  state["muted"] = isMuted();
  state["looping"] = isLooping();
  state["shuffled"] = isShuffled();
  int idx = getCurrentIndex();
  state["currentIndex"] = idx;
  {
    std::lock_guard<std::mutex> lock(mutex);
    state["trackCount"] = static_cast<int>(tracks.size());
    if (idx >= 0 && idx < static_cast<int>(tracks.size())) {
      state["currentTrackPath"] = tracks[idx];
    } else {
      state["currentTrackPath"] = "";
    }
  }
  return state;
}

Json::Value AudioPlaybackService::getTimeInfo() const {
  Json::Value info;
  double current = getCurrentTime();
  double duration = getDuration();
  info["currentTime"] = current;
  info["duration"] = duration;
  info["remaining"] = duration > 0.0 ? (duration - current) : 0.0;
  info["progress"] = duration > 0.0 ? (current / duration) : 0.0;
  return info;
}

void AudioPlaybackService::setLoopMode(bool enabled) { looping.store(enabled); }

void AudioPlaybackService::setShuffleMode(bool enabled) {
  shuffled.store(enabled);
  if (enabled) {
    reshufflePreservingCurrent();
  }
}

bool AudioPlaybackService::isLooping() const { return looping.load(); }

bool AudioPlaybackService::isShuffled() const { return shuffled.load(); }

void AudioPlaybackService::reshufflePreservingCurrent() {
  std::lock_guard<std::mutex> lock(mutex);
  if (tracks.size() < 2) {
    return;
  }
  int idx = currentIndex.load();
  if (idx < 0 || idx >= static_cast<int>(tracks.size())) {
    return;
  }
  std::string current = tracks[idx];
  std::vector<std::string> others;
  others.reserve(tracks.size() - 1);
  for (int i = 0; i < static_cast<int>(tracks.size()); ++i) {
    if (i != idx) {
      others.push_back(std::move(tracks[i]));
    }
  }
  static std::random_device rd;
  static std::mt19937 g(rd());
  std::shuffle(others.begin(), others.end(), g);
  size_t oi = 0;
  for (int i = 0; i < static_cast<int>(tracks.size()); ++i) {
    tracks[i] = (i == idx) ? std::move(current) : std::move(others[oi++]);
  }
  currentIndex.store(idx);
}

void AudioPlaybackService::onTrackFinished() {
  int total = 0;
  {
    std::lock_guard<std::mutex> lock(mutex);
    total = static_cast<int>(tracks.size());
  }
  if (total == 0) {
    return;
  }
  int idx = currentIndex.load() + 1;
  if (idx >= total) {
    if (!looping.load()) {
      return;
    }
    idx = 0;
  }
  currentIndex.store(idx);
  loadTrack(idx);
}

void AudioPlaybackService::handleMpvEvent(mpv_event *event) {
  if (!event) {
    return;
  }
  if (event->event_id == MPV_EVENT_END_FILE) {
    auto *end = static_cast<mpv_event_end_file *>(event->data);
    if (end && end->reason == MPV_END_FILE_REASON_EOF) {
      onTrackFinished();
    }
  }
}

void AudioPlaybackService::eventLoop(std::stop_token stopToken) {
  if (!mpv) {
    return;
  }
  while (!stopToken.stop_requested()) {
    mpv_event *event = mpv_wait_event(mpv, 0.2);
    if (!event || event->event_id == MPV_EVENT_NONE) {
      continue;
    }
    handleMpvEvent(event);
  }
}
