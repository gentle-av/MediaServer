#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <json/value.h>
#include <mpv/client.h>

class AudioPlaybackService {
public:
  AudioPlaybackService();
  ~AudioPlaybackService();
  AudioPlaybackService(const AudioPlaybackService &) = delete;
  AudioPlaybackService &operator=(const AudioPlaybackService &) = delete;
  bool setPlaylist(const std::vector<std::string> &paths, int startIndex = 0);
  bool updatePlaylistOrder(const std::vector<std::string> &paths);
  bool updatePlaylistOrder(const std::vector<std::string> &paths,
                           int currentIndex);
  bool play();
  bool pause();
  bool togglePause();
  bool togglePause(bool forcePause);
  bool stop();
  bool next();
  bool previous();
  bool seek(double seconds);
  bool loadTrackByIndex(int index);
  bool setVolume(int percent);
  int getVolume() const;
  bool toggleMute();
  bool isMuted() const;
  bool isPlaying() const;
  bool isPaused() const;
  double getCurrentTime() const;
  double getDuration() const;
  int getCurrentIndex() const;
  std::vector<std::string> getPlaylist() const;
  Json::Value getPlaybackState() const;
  Json::Value getTimeInfo() const;
  void setLoopMode(bool enabled);
  void setShuffleMode(bool enabled);
  bool isLooping() const;
  bool isShuffled() const;
  void onTrackFinished();

private:
  void eventLoop(std::stop_token stopToken);
  void handleMpvEvent(mpv_event *event);
  bool loadTrack(int index);
  void reshufflePreservingCurrent();
  bool sendCommand(const std::vector<std::string> &command);
  mutable std::mutex mutex;
  mpv_handle *mpv = nullptr;
  std::jthread eventThread;
  std::vector<std::string> tracks;
  std::atomic<int> currentIndex{0};
  std::atomic<bool> looping{false};
  std::atomic<bool> shuffled{false};
  std::atomic<bool> muted{false};
  std::atomic<int> lastVolume{100};
};
