#include "AlsaMixer.h"
#include <alsa/asoundlib.h>
#include <array>
#include <cstdio>
#include <regex>
#include <sys/select.h>
#include <sys/wait.h>
#include <unistd.h>

const std::vector<std::string> AlsaMixer::availableOutputs = {"speakers",
                                                              "headphones"};

AlsaMixer::AlsaMixer()
    : controlName("Master"), currentVolume(30), muted(false),
      currentOutput("speakers"), initialized(false), initAttempted(false) {}

AlsaMixer::~AlsaMixer() {}

AlsaMixer &AlsaMixer::getInstance() {
  static AlsaMixer instance;
  return instance;
}

bool AlsaMixer::init() {
  std::lock_guard<std::recursive_mutex> lock(mutex);
  if (initialized) {
    return true;
  }
  snd_mixer_t *handle = nullptr;
  if (snd_mixer_open(&handle, 0) < 0) {
    return false;
  }
  if (snd_mixer_attach(handle, "default") < 0 ||
      snd_mixer_selem_register(handle, nullptr, nullptr) < 0 ||
      snd_mixer_load(handle) < 0) {
    snd_mixer_close(handle);
    return false;
  }
  snd_mixer_selem_id_t *sid = nullptr;
  snd_mixer_selem_id_alloca(&sid);
  snd_mixer_selem_id_set_index(sid, 0);
  snd_mixer_selem_id_set_name(sid, controlName.c_str());
  snd_mixer_elem_t *elem = snd_mixer_find_selem(handle, sid);
  if (elem) {
    long minVal = 0;
    long maxVal = 0;
    long curVal = 0;
    snd_mixer_selem_get_playback_volume_range(elem, &minVal, &maxVal);
    if (snd_mixer_selem_get_playback_volume(elem, SND_MIXER_SCHN_FRONT_LEFT,
                                            &curVal) >= 0 &&
        maxVal > minVal) {
      currentVolume =
          static_cast<int>(((curVal - minVal) * 100 + (maxVal - minVal) / 2) /
                           (maxVal - minVal));
    }
    int sw = 1;
    if (snd_mixer_selem_get_playback_switch(elem, SND_MIXER_SCHN_FRONT_LEFT,
                                            &sw) >= 0) {
      muted = (sw == 0);
    }
  }
  snd_mixer_close(handle);
  snd_mixer_t *hwHandle = nullptr;
  if (snd_mixer_open(&hwHandle, 0) >= 0) {
    if (snd_mixer_attach(hwHandle, "hw:II") >= 0 &&
        snd_mixer_selem_register(hwHandle, nullptr, nullptr) >= 0 &&
        snd_mixer_load(hwHandle) >= 0) {
      snd_mixer_selem_id_set_name(sid, "Analog Output");
      snd_mixer_elem_t *outElem = snd_mixer_find_selem(hwHandle, sid);
      if (outElem && snd_mixer_selem_is_enumerated(outElem)) {
        unsigned int idx = 0;
        if (snd_mixer_selem_get_enum_item(outElem, SND_MIXER_SCHN_FRONT_LEFT,
                                          &idx) >= 0) {
          currentOutput = (idx == 0) ? "speakers" : "headphones";
        }
      }
    }
    snd_mixer_close(hwHandle);
  }
  initialized = true;
  initAttempted = true;
  return true;
}

bool AlsaMixer::runAmixerRaw(const std::string &command, std::string &output) {
  std::string fullCmd = "timeout 1 amixer " + command + " 2>&1";
  FILE *pipe = popen(fullCmd.c_str(), "r");
  if (!pipe)
    return false;
  std::array<char, 512> buffer;
  while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
    output += buffer.data();
  }
  int status = pclose(pipe);
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool AlsaMixer::executeAmixer(const std::string &command, std::string &output) {
  if (!initAttempted)
    init();
  if (!initialized)
    return false;
  return runAmixerRaw(command, output);
}

int AlsaMixer::parseVolumeFromOutput(const std::string &output) {
  std::regex volumePattern(R"(\[(\d{1,3})%\])");
  std::smatch match;
  if (std::regex_search(output, match, volumePattern)) {
    try {
      return std::stoi(match.str());
    } catch (...) {
      return -1;
    }
  }
  return -1;
}

int AlsaMixer::getVolume() {
  std::lock_guard<std::recursive_mutex> lock(mutex);
  snd_mixer_t *handle = nullptr;
  if (snd_mixer_open(&handle, 0) < 0) {
    return currentVolume;
  }
  if (snd_mixer_attach(handle, "default") < 0 ||
      snd_mixer_selem_register(handle, nullptr, nullptr) < 0 ||
      snd_mixer_load(handle) < 0) {
    snd_mixer_close(handle);
    return currentVolume;
  }
  snd_mixer_selem_id_t *sid = nullptr;
  snd_mixer_selem_id_alloca(&sid);
  snd_mixer_selem_id_set_index(sid, 0);
  snd_mixer_selem_id_set_name(sid, controlName.c_str());
  snd_mixer_elem_t *elem = snd_mixer_find_selem(handle, sid);
  if (elem) {
    long minVal = 0;
    long maxVal = 0;
    long curVal = 0;
    snd_mixer_selem_get_playback_volume_range(elem, &minVal, &maxVal);
    if (snd_mixer_selem_get_playback_volume(elem, SND_MIXER_SCHN_FRONT_LEFT,
                                            &curVal) >= 0 &&
        maxVal > minVal) {
      currentVolume =
          static_cast<int>(((curVal - minVal) * 100 + (maxVal - minVal) / 2) /
                           (maxVal - minVal));
    }
  }
  snd_mixer_close(handle);
  return currentVolume;
}

bool AlsaMixer::setVolume(int percent) {
  std::lock_guard<std::recursive_mutex> lock(mutex);
  if (!init()) {
    return false;
  }
  if (percent < 0) {
    percent = 0;
  }
  if (percent > 100) {
    percent = 100;
  }
  snd_mixer_t *handle = nullptr;
  if (snd_mixer_open(&handle, 0) < 0) {
    return false;
  }
  if (snd_mixer_attach(handle, "default") < 0 ||
      snd_mixer_selem_register(handle, nullptr, nullptr) < 0 ||
      snd_mixer_load(handle) < 0) {
    snd_mixer_close(handle);
    return false;
  }
  snd_mixer_selem_id_t *sid = nullptr;
  snd_mixer_selem_id_alloca(&sid);
  snd_mixer_selem_id_set_index(sid, 0);
  snd_mixer_selem_id_set_name(sid, controlName.c_str());
  snd_mixer_elem_t *elem = snd_mixer_find_selem(handle, sid);
  bool ok = false;
  if (elem) {
    long minVal = 0;
    long maxVal = 0;
    snd_mixer_selem_get_playback_volume_range(elem, &minVal, &maxVal);
    long target = minVal + ((maxVal - minVal) * percent + 50) / 100;
    if (snd_mixer_selem_set_playback_volume_all(elem, target) >= 0) {
      currentVolume = percent;
      ok = true;
    }
  }
  snd_mixer_close(handle);
  return ok;
}

bool AlsaMixer::increaseVolume(int delta) {
  std::lock_guard<std::recursive_mutex> lock(mutex);
  if (delta <= 0 || !init()) {
    return false;
  }
  return setVolume(std::min(100, currentVolume + delta));
}

bool AlsaMixer::decreaseVolume(int delta) {
  std::lock_guard<std::recursive_mutex> lock(mutex);
  if (delta <= 0 || !init()) {
    return false;
  }
  return setVolume(std::max(0, currentVolume - delta));
}

bool AlsaMixer::toggleMute() {
  std::lock_guard<std::recursive_mutex> lock(mutex);
  if (!init()) {
    return false;
  }
  snd_mixer_t *handle = nullptr;
  if (snd_mixer_open(&handle, 0) < 0) {
    return false;
  }
  if (snd_mixer_attach(handle, "default") < 0 ||
      snd_mixer_selem_register(handle, nullptr, nullptr) < 0 ||
      snd_mixer_load(handle) < 0) {
    snd_mixer_close(handle);
    return false;
  }
  snd_mixer_selem_id_t *sid = nullptr;
  snd_mixer_selem_id_alloca(&sid);
  snd_mixer_selem_id_set_index(sid, 0);
  snd_mixer_selem_id_set_name(sid, controlName.c_str());
  snd_mixer_elem_t *elem = snd_mixer_find_selem(handle, sid);
  bool ok = false;
  if (elem) {
    int newSwitch = muted ? 1 : 0;
    if (snd_mixer_selem_set_playback_switch_all(elem, newSwitch) >= 0) {
      muted = !muted;
      ok = true;
    }
  }
  snd_mixer_close(handle);
  return ok;
}

bool AlsaMixer::isMuted() {
  std::lock_guard<std::recursive_mutex> lock(mutex);
  snd_mixer_t *handle = nullptr;
  if (snd_mixer_open(&handle, 0) < 0) {
    return muted;
  }
  if (snd_mixer_attach(handle, "default") < 0 ||
      snd_mixer_selem_register(handle, nullptr, nullptr) < 0 ||
      snd_mixer_load(handle) < 0) {
    snd_mixer_close(handle);
    return muted;
  }
  snd_mixer_selem_id_t *sid = nullptr;
  snd_mixer_selem_id_alloca(&sid);
  snd_mixer_selem_id_set_index(sid, 0);
  snd_mixer_selem_id_set_name(sid, controlName.c_str());
  snd_mixer_elem_t *elem = snd_mixer_find_selem(handle, sid);
  if (elem) {
    int sw = 1;
    if (snd_mixer_selem_get_playback_switch(elem, SND_MIXER_SCHN_FRONT_LEFT,
                                            &sw) >= 0) {
      muted = (sw == 0);
    }
  }
  snd_mixer_close(handle);
  return muted;
}

std::string AlsaMixer::getControlName() { return controlName; }

bool AlsaMixer::switchToSpeakers() {
  std::lock_guard<std::recursive_mutex> lock(mutex);
  if (!init()) {
    return false;
  }
  snd_mixer_t *handle = nullptr;
  if (snd_mixer_open(&handle, 0) < 0) {
    return false;
  }
  if (snd_mixer_attach(handle, "hw:II") < 0 ||
      snd_mixer_selem_register(handle, nullptr, nullptr) < 0 ||
      snd_mixer_load(handle) < 0) {
    snd_mixer_close(handle);
    return false;
  }
  snd_mixer_selem_id_t *sid = nullptr;
  snd_mixer_selem_id_alloca(&sid);
  snd_mixer_selem_id_set_index(sid, 0);
  snd_mixer_selem_id_set_name(sid, "Analog Output");
  snd_mixer_elem_t *elem = snd_mixer_find_selem(handle, sid);
  bool ok = false;
  if (elem && snd_mixer_selem_is_enumerated(elem)) {
    if (snd_mixer_selem_set_enum_item(elem, SND_MIXER_SCHN_FRONT_LEFT, 0) >=
        0) {
      currentOutput = "speakers";
      ok = true;
    }
  }
  snd_mixer_close(handle);
  return ok;
}

bool AlsaMixer::switchToHeadphones() {
  std::lock_guard<std::recursive_mutex> lock(mutex);
  if (!init()) {
    return false;
  }
  snd_mixer_t *handle = nullptr;
  if (snd_mixer_open(&handle, 0) < 0) {
    return false;
  }
  if (snd_mixer_attach(handle, "hw:II") < 0 ||
      snd_mixer_selem_register(handle, nullptr, nullptr) < 0 ||
      snd_mixer_load(handle) < 0) {
    snd_mixer_close(handle);
    return false;
  }
  snd_mixer_selem_id_t *sid = nullptr;
  snd_mixer_selem_id_alloca(&sid);
  snd_mixer_selem_id_set_index(sid, 0);
  snd_mixer_selem_id_set_name(sid, "Analog Output");
  snd_mixer_elem_t *elem = snd_mixer_find_selem(handle, sid);
  bool ok = false;
  if (elem && snd_mixer_selem_is_enumerated(elem)) {
    if (snd_mixer_selem_set_enum_item(elem, SND_MIXER_SCHN_FRONT_LEFT, 1) >=
        0) {
      currentOutput = "headphones";
      ok = true;
    }
  }
  snd_mixer_close(handle);
  return ok;
}

std::string AlsaMixer::getCurrentOutput() {
  std::lock_guard<std::recursive_mutex> lock(mutex);
  snd_mixer_t *handle = nullptr;
  if (snd_mixer_open(&handle, 0) < 0) {
    return currentOutput;
  }
  if (snd_mixer_attach(handle, "default") < 0 ||
      snd_mixer_selem_register(handle, nullptr, nullptr) < 0 ||
      snd_mixer_load(handle) < 0) {
    snd_mixer_close(handle);
    return currentOutput;
  }
  snd_mixer_selem_id_t *sid = nullptr;
  snd_mixer_selem_id_alloca(&sid);
  snd_mixer_selem_id_set_index(sid, 0);
  snd_mixer_selem_id_set_name(sid, "Analog Output");
  snd_mixer_elem_t *outElem = snd_mixer_find_selem(handle, sid);
  if (outElem && snd_mixer_selem_is_enumerated(outElem)) {
    unsigned int idx = 0;
    if (snd_mixer_selem_get_enum_item(outElem, SND_MIXER_SCHN_FRONT_LEFT,
                                      &idx) >= 0) {
      currentOutput = (idx == 0) ? "speakers" : "headphones";
    }
  }
  snd_mixer_close(handle);
  return currentOutput;
}

std::vector<std::string> AlsaMixer::getAvailableOutputs() {
  return availableOutputs;
}

void AlsaMixer::detectCurrentOutput() {
  std::lock_guard<std::recursive_mutex> lock(mutex);
  detectCurrentOutputUnlocked();
}

void AlsaMixer::detectCurrentOutputUnlocked() {}
