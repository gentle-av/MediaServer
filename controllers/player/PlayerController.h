#pragma once

#include "database/MusicDatabase.h"
#include "services/player/AudioOutputService.h"
#include "services/player/AudioPlaybackService.h"
#include <html-server/app/App.h>
#include <html-server/controllers/RestController.h>
#include <json/value.h>
#include <memory>
#include <nlohmann/json.hpp>

class PlayerController : public RestController<App> {
public:
  explicit PlayerController(
      App &app, std::shared_ptr<AudioPlaybackService> playbackService,
      std::shared_ptr<AudioOutputService> outputService,
      std::shared_ptr<MusicDatabase> musicDb);

protected:
  void register_all_routes() override;

private:
  nlohmann::json jsonValueToNlohmann(const Json::Value &value) const;
  std::shared_ptr<AudioPlaybackService> playbackService;
  std::shared_ptr<AudioOutputService> outputService;
  std::shared_ptr<MusicDatabase> musicDb;
};
