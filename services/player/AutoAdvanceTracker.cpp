#include "AutoAdvanceTracker.h"
#include <algorithm>
#include <iostream>
#include <random>

AutoAdvanceTracker::AutoAdvanceTracker(CommandSenderFunc sender,
                                       LoadTrackFunc loader)
    : commandSender(std::move(sender)), loadTrack(std::move(loader)) {}

AutoAdvanceTracker::~AutoAdvanceTracker() { stop(); }

void AutoAdvanceTracker::start(std::atomic<bool> &looping,
                               std::atomic<bool> &shuffled,
                               std::vector<std::string> &tracks,
                               std::atomic<int> &currentIndex,
                               mpv_handle *mpv) {
  if (running.load(std::memory_order_acquire)) {
    return;
  }
  std::lock_guard<std::mutex> lock(startMutex);
  if (running.load(std::memory_order_relaxed)) {
    return;
  }
  loopingRef = &looping;
  shuffledRef = &shuffled;
  tracksRef = &tracks;
  currentIndexRef = &currentIndex;
  mpvHandle = mpv;
  running.store(true, std::memory_order_release);
  worker = std::jthread([this](std::stop_token st) { this->eventLoop(st); });
}

void AutoAdvanceTracker::stop() {
  if (!running.exchange(false, std::memory_order_acq_rel)) {
    return;
  }
  if (worker.joinable()) {
    worker.request_stop();
    worker.join();
  }
  loopingRef = nullptr;
  shuffledRef = nullptr;
  tracksRef = nullptr;
  currentIndexRef = nullptr;
  mpvHandle = nullptr;
}

bool AutoAdvanceTracker::isRunning() const {
  return running.load(std::memory_order_acquire);
}

void AutoAdvanceTracker::reshufflePreservingCurrent() {
  if (!tracksRef || !currentIndexRef) {
    return;
  }
  auto &tracks = *tracksRef;
  if (tracks.size() < 2) {
    return;
  }
  int idx = currentIndexRef->load();
  if (idx < 0 || idx >= static_cast<int>(tracks.size())) {
    return;
  }
  std::string current = std::move(tracks[idx]);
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
}

void AutoAdvanceTracker::eventLoop(std::stop_token stopToken) {
  while (!stopToken.stop_requested() &&
         running.load(std::memory_order_acquire)) {
    mpv_event *event = mpv_wait_event(mpvHandle, 0.5);
    if (!event || event->event_id == MPV_EVENT_NONE) {
      continue;
    }
    if (event->event_id != MPV_EVENT_END_FILE) {
      continue;
    }
    auto *end = static_cast<mpv_event_end_file *>(event->data);
    if (end->reason != MPV_END_FILE_REASON_EOF) {
      continue;
    }
    if (onFinished) {
      onFinished();
      continue;
    }
    if (!tracksRef || !currentIndexRef) {
      continue;
    }
    if (shuffledRef && shuffledRef->load()) {
      reshufflePreservingCurrent();
    }
    const int total = static_cast<int>(tracksRef->size());
    const int next = currentIndexRef->load() + 1;
    if (next < total) {
      currentIndexRef->store(next);
      if (loadTrack) {
        loadTrack(next);
      }
    } else if (loopingRef && loopingRef->load()) {
      currentIndexRef->store(0);
      if (loadTrack) {
        loadTrack(0);
      }
    } else {
      std::cout << "[AutoAdvanceTracker] End of audio playlist" << std::endl;
    }
  }
}
