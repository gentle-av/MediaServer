#include "PlaylistManager.h"
#include "services/system/AlsaMixer.h"
#include <algorithm>
#include <iostream>
#include <random>

void PlaylistManager::reshufflePreservingCurrent() {
  if (currentPlaylist.size() < 2 || currentIndex < 0 ||
      currentIndex >= static_cast<int>(currentPlaylist.size())) {
    return;
  }
  MusicMetadata currentTrack = std::move(currentPlaylist[currentIndex]);
  std::vector<MusicMetadata> others;
  others.reserve(currentPlaylist.size() - 1);
  for (int i = 0; i < static_cast<int>(currentPlaylist.size()); ++i) {
    if (i != currentIndex) {
      others.push_back(std::move(currentPlaylist[i]));
    }
  }
  static std::random_device rd;
  static std::mt19937 g(rd());
  std::shuffle(others.begin(), others.end(), g);
  size_t oi = 0;
  for (int i = 0; i < static_cast<int>(currentPlaylist.size()); ++i) {
    if (i == currentIndex) {
      currentPlaylist[i] = std::move(currentTrack);
    } else {
      currentPlaylist[i] = std::move(others[oi++]);
    }
  }
}

bool PlaylistManager::adoptPlaylistPreservingCurrent(const Playlist &playlist) {
  auto tracks = playlist.getAllTracks();
  if (tracks.empty()) {
    return false;
  }
  std::string currentPath;
  if (currentIndex >= 0 &&
      currentIndex < static_cast<int>(currentPlaylist.size())) {
    currentPath = currentPlaylist[currentIndex].filePath;
  }
  currentPlaylist = std::move(tracks);
  currentIndex = -1;
  if (!currentPath.empty()) {
    for (int i = 0; i < static_cast<int>(currentPlaylist.size()); ++i) {
      if (currentPlaylist[i].filePath == currentPath) {
        currentIndex = i;
        break;
      }
    }
  }
  if (currentIndex < 0) {
    int idx = playlist.getCurrentIndex();
    if (idx < 0 || idx >= static_cast<int>(currentPlaylist.size())) {
      idx = 0;
    }
    currentIndex = idx;
  }
  return true;
}

bool PlaylistManager::playPlaylist(const Playlist &playlist) {
  auto tracks = playlist.getAllTracks();
  if (tracks.empty()) {
    std::cerr << "[PlaylistManager] Cannot play empty playlist" << std::endl;
    return false;
  }
  stop();
  currentPlaylist = std::move(tracks);
  currentIndex = 0;
  if (!loadTrack(0)) {
    return false;
  }
  if (shuffled) {
    reshufflePreservingCurrent();
  }
  return true;
}

bool PlaylistManager::playPlaylist(Playlist &&playlist) {
  auto tracks = playlist.getAllTracks();
  if (tracks.empty()) {
    std::cerr << "[PlaylistManager] Cannot play empty playlist" << std::endl;
    return false;
  }
  stop();
  currentPlaylist = std::move(tracks);
  currentIndex = 0;
  if (!loadTrack(0)) {
    return false;
  }
  if (shuffled) {
    reshufflePreservingCurrent();
  }
  return true;
}

bool PlaylistManager::playTracks(const std::vector<MusicMetadata> &tracks) {
  if (tracks.empty()) {
    std::cerr << "[PlaylistManager] Cannot play empty track list" << std::endl;
    return false;
  }
  stop();
  currentPlaylist = tracks;
  currentIndex = 0;
  if (!loadTrack(0)) {
    return false;
  }
  if (shuffled) {
    reshufflePreservingCurrent();
  }
  return true;
}

bool PlaylistManager::playTracks(std::vector<MusicMetadata> &&tracks) {
  if (tracks.empty()) {
    std::cerr << "[PlaylistManager] Cannot play empty track list" << std::endl;
    return false;
  }
  stop();
  currentPlaylist = std::move(tracks);
  currentIndex = 0;
  if (!loadTrack(0)) {
    return false;
  }
  if (shuffled) {
    reshufflePreservingCurrent();
  }
  return true;
}

bool PlaylistManager::playFilePaths(const std::vector<std::string> &paths) {
  if (paths.empty()) {
    std::cerr << "[PlaylistManager] Cannot play empty file list" << std::endl;
    return false;
  }
  stop();
  currentPlaylist.clear();
  currentPlaylist.reserve(paths.size());
  for (const auto &path : paths) {
    MusicMetadata meta;
    meta.filePath = path;
    currentPlaylist.push_back(std::move(meta));
  }
  currentIndex = 0;
  if (!loadTrack(0)) {
    return false;
  }
  if (shuffled) {
    reshufflePreservingCurrent();
  }
  return true;
}

bool PlaylistManager::loadTrack(int index) {
  if (index < 0 || index >= static_cast<int>(currentPlaylist.size())) {
    std::cerr << "[PlaylistManager] Invalid track index: " << index
              << std::endl;
    return false;
  }
  const auto &track = currentPlaylist[index];
  currentIndex = index;
  Json::Value response =
      videoControl.handleOpen(track.filePath, activeSocket, true);
  bool success = response.get("success", false).asBool();
  if (success) {
    if (response.isMember("socket") && response["socket"].isString()) {
      activeSocket = response["socket"].asString();
    }
    std::cout << "[PlaylistManager] Playing track " << index + 1 << "/"
              << currentPlaylist.size() << ": "
              << (track.title.empty() ? track.filePath : track.title)
              << std::endl;
  } else {
    std::cerr << "[PlaylistManager] Failed to load track: " << track.filePath
              << " - " << response.get("error", "unknown error").asString()
              << std::endl;
    if (index + 1 < static_cast<int>(currentPlaylist.size())) {
      return loadTrack(index + 1);
    }
  }
  return success;
}

void PlaylistManager::pause() {
  videoControl.handleControl("pause", activeSocket);
}

void PlaylistManager::resume() {
  videoControl.handleControl("play", activeSocket);
}

void PlaylistManager::togglePause() {
  auto status = getStatus();
  bool isPaused = status.get("paused", false).asBool();
  if (isPaused) {
    resume();
  } else {
    pause();
  }
}

void PlaylistManager::stop() {
  if (!activeSocket.empty()) {
    videoControl.handleClose(activeSocket);
    activeSocket.clear();
  }
  currentPlaylist.clear();
  currentIndex = -1;
}

bool PlaylistManager::seek(double seconds) {
  if (activeSocket.empty()) {
    std::cerr << "[PlaylistManager] No active video to seek" << std::endl;
    return false;
  }
  Json::Value response = videoControl.handleSeek(seconds, activeSocket);
  return response.get("success", false).asBool();
}

bool PlaylistManager::next() {
  if (currentPlaylist.empty()) {
    return false;
  }
  int nextIndex = currentIndex + 1;
  if (nextIndex >= static_cast<int>(currentPlaylist.size())) {
    if (looping) {
      nextIndex = 0;
    } else {
      std::cout << "[PlaylistManager] End of playlist" << std::endl;
      return false;
    }
  }
  return loadTrack(nextIndex);
}

bool PlaylistManager::previous() {
  if (currentPlaylist.empty() || currentIndex <= 0) {
    return false;
  }
  return loadTrack(currentIndex - 1);
}

bool PlaylistManager::setVolume(int percent) {
  auto &mixer = AlsaMixer::getInstance();
  return mixer.setVolume(percent);
}

int PlaylistManager::getVolume() const {
  auto &mixer = AlsaMixer::getInstance();
  return mixer.getVolume();
}

bool PlaylistManager::toggleMute() {
  auto &mixer = AlsaMixer::getInstance();
  return mixer.toggleMute();
}

bool PlaylistManager::isMuted() const {
  auto &mixer = AlsaMixer::getInstance();
  return mixer.isMuted();
}

bool PlaylistManager::isPlaying() const {
  if (activeSocket.empty()) {
    return false;
  }
  auto status = getStatus();
  return status.get("playing", false).asBool();
}

Json::Value PlaylistManager::getStatus() const {
  if (activeSocket.empty()) {
    Json::Value status;
    status["playing"] = false;
    status["reason"] = "no_active_video";
    return status;
  }
  return playbackStatus.getStatus(activeSocket);
}

double PlaylistManager::getCurrentTime() const {
  auto status = getStatus();
  return status.get("currentTime", 0.0).asDouble();
}

double PlaylistManager::getDuration() const {
  auto status = getStatus();
  return status.get("duration", 0.0).asDouble();
}

void PlaylistManager::setLoopMode(bool enabled) {
  looping = enabled;
  std::cout << "[PlaylistManager] Loop mode: " << (enabled ? "ON" : "OFF")
            << std::endl;
}

void PlaylistManager::setShuffleMode(bool enabled) {
  shuffled = enabled;
  std::cout << "[PlaylistManager] Shuffle mode: " << (enabled ? "ON" : "OFF")
            << std::endl;
  if (enabled) {
    reshufflePreservingCurrent();
  }
}

void PlaylistManager::onTrackFinished() {
  std::cout << "[PlaylistManager] Track finished: " << currentIndex + 1
            << std::endl;
  if (currentPlaylist.empty()) {
    return;
  }
  if (looping || currentIndex + 1 < static_cast<int>(currentPlaylist.size())) {
    if (looping &&
        currentIndex + 1 >= static_cast<int>(currentPlaylist.size())) {
      loadTrack(0);
    } else {
      loadTrack(currentIndex + 1);
    }
  } else {
    std::cout << "[PlaylistManager] Playlist finished" << std::endl;
    currentIndex = static_cast<int>(currentPlaylist.size()) - 1;
  }
}

std::vector<std::string> PlaylistManager::getFilePaths() const {
  std::vector<std::string> paths;
  paths.reserve(currentPlaylist.size());
  for (const auto &track : currentPlaylist) {
    paths.push_back(track.filePath);
  }
  return paths;
}
