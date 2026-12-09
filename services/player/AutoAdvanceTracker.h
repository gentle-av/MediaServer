#pragma once

#include <atomic>
#include <functional>
#include <mpv/client.h>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class AutoAdvanceTracker {
public:
  using CommandSenderFunc = std::function<std::string(const std::string &)>;
  using LoadTrackFunc = std::function<void(int)>;
  using OnFinishedFunc = std::function<void()>;
  AutoAdvanceTracker(CommandSenderFunc sender, LoadTrackFunc loader);
  ~AutoAdvanceTracker();
  void start(std::atomic<bool> &looping, std::atomic<bool> &shuffled,
             std::vector<std::string> &tracks, std::atomic<int> &currentIndex,
             mpv_handle *mpv);
  void stop();
  bool isRunning() const;
  void setOnFinished(OnFinishedFunc cb) { onFinished = std::move(cb); }

private:
  void eventLoop(std::stop_token stopToken);
  void reshufflePreservingCurrent();
  CommandSenderFunc commandSender;
  LoadTrackFunc loadTrack;
  OnFinishedFunc onFinished;
  std::atomic<bool> *loopingRef = nullptr;
  std::atomic<bool> *shuffledRef = nullptr;
  std::vector<std::string> *tracksRef = nullptr;
  std::atomic<int> *currentIndexRef = nullptr;
  mpv_handle *mpvHandle = nullptr;
  std::atomic<bool> running{false};
  std::mutex startMutex;
  std::jthread worker;
};
