#include "PlayerController.h"
#include <iostream>

PlayerController::PlayerController(
    App &app, std::shared_ptr<AudioPlaybackService> playbackService,
    std::shared_ptr<AudioOutputService> outputService)
    : RestController<App>(app), playbackService(playbackService),
      outputService(outputService) {}

nlohmann::json
PlayerController::jsonValueToNlohmann(const Json::Value &value) const {
  nlohmann::json result;
  if (value.isNull()) {
    return result;
  }
  if (value.isBool()) {
    return value.asBool();
  }
  if (value.isInt()) {
    return value.asInt();
  }
  if (value.isUInt()) {
    return value.asUInt();
  }
  if (value.isInt64()) {
    return value.asInt64();
  }
  if (value.isUInt64()) {
    return value.asUInt64();
  }
  if (value.isDouble()) {
    return value.asDouble();
  }
  if (value.isString()) {
    return value.asString();
  }
  if (value.isArray()) {
    result = nlohmann::json::array();
    for (const auto &item : value) {
      result.push_back(jsonValueToNlohmann(item));
    }
    return result;
  }
  if (value.isObject()) {
    for (const auto &key : value.getMemberNames()) {
      result[key] = jsonValueToNlohmann(value[key]);
    }
    return result;
  }
  return result;
}

void PlayerController::register_all_routes() {
  app_.post("/api/audio/play", [this](const StringHttpRequest &) {
    playbackService->togglePause(false);
    StringHttpResponse res;
    res.setJsonContent("{\"success\":true}");
    res.setStatus(200);
    return res;
  });
  app_.post("/api/audio/pause", [this](const StringHttpRequest &) {
    playbackService->togglePause(true);
    StringHttpResponse res;
    res.setJsonContent("{\"success\":true}");
    res.setStatus(200);
    return res;
  });
  app_.post("/api/audio/stop", [this](const StringHttpRequest &) {
    playbackService->stop();
    StringHttpResponse res;
    res.setJsonContent("{\"success\":true}");
    res.setStatus(200);
    return res;
  });
  app_.post("/api/audio/seek", [this](const StringHttpRequest &req) {
    StringHttpResponse res;
    try {
      auto json = nlohmann::json::parse(req.getBodyString());
      double position = json["position"].get<double>();
      playbackService->seek(position);
      res.setJsonContent("{\"success\":true}");
      res.setStatus(200);
    } catch (...) {
      res.setJsonContent("{\"success\":false,\"error\":\"Invalid JSON\"}");
      res.setStatus(400);
    }
    return res;
  });
  app_.post("/api/audio/playlist", [this](const StringHttpRequest &req) {
    StringHttpResponse res;
    try {
      auto json = nlohmann::json::parse(req.getBodyString());
      std::vector<std::string> tracks;
      for (const auto &track : json["tracks"]) {
        tracks.push_back(
            StringHttpRequest::urlDecode(track.get<std::string>()));
      }
      int initialIndex = json.value("index", 0);
      playbackService->setPlaylist(std::move(tracks), initialIndex);
      res.setJsonContent("{\"success\":true}");
      res.setStatus(200);
    } catch (...) {
      res.setJsonContent("{\"success\":false,\"error\":\"Invalid JSON\"}");
      res.setStatus(400);
    }
    return res;
  });
  app_.post("/api/audio/index", [this](const StringHttpRequest &req) {
    StringHttpResponse res;
    try {
      auto json = nlohmann::json::parse(req.getBodyString());
      if (!json.contains("index")) {
        res.setJsonContent(
            "{\"success\":false,\"error\":\"Missing index parameter\"}");
        res.setStatus(400);
        return res;
      }
      int index = json["index"].get<int>();
      playbackService->loadTrackByIndex(index);
      res.setJsonContent("{\"success\":true}");
      res.setStatus(200);
    } catch (...) {
      res.setJsonContent("{\"success\":false,\"error\":\"Invalid JSON\"}");
      res.setStatus(400);
    }
    return res;
  });
  app_.post("/api/audio/file", [this](const StringHttpRequest &req) {
    StringHttpResponse res;
    try {
      auto json = nlohmann::json::parse(req.getBodyString());
      std::string path = json["path"].get<std::string>();
      playbackService->setPlaylist({path});
      res.setJsonContent("{\"success\":true}");
      res.setStatus(200);
    } catch (...) {
      res.setJsonContent("{\"success\":false,\"error\":\"Invalid JSON\"}");
      res.setStatus(400);
    }
    return res;
  });
  app_.get("/api/audio/state", [this](const StringHttpRequest &) {
    StringHttpResponse res;
    nlohmann::json state =
        jsonValueToNlohmann(playbackService->getPlaybackState());
    nlohmann::json wrapped;
    wrapped["success"] = true;
    wrapped["data"] = state;
    res.setJsonContent(wrapped.dump());
    res.setStatus(200);
    return res;
  });
  app_.get("/api/audio/time", [this](const StringHttpRequest &) {
    StringHttpResponse res;
    nlohmann::json timeInfo =
        jsonValueToNlohmann(playbackService->getTimeInfo());
    nlohmann::json wrapped;
    wrapped["success"] = true;
    wrapped["data"] = timeInfo;
    res.setJsonContent(wrapped.dump());
    res.setStatus(200);
    return res;
  });
  app_.get("/api/audio/volume", [this](const StringHttpRequest &) {
    StringHttpResponse res;
    nlohmann::json wrapped;
    wrapped["success"] = true;
    wrapped["data"]["volume"] = outputService->getVolume();
    res.setJsonContent(wrapped.dump());
    res.setStatus(200);
    return res;
  });
  app_.post("/api/audio/volume", [this](const StringHttpRequest &req) {
    StringHttpResponse res;
    try {
      auto json = nlohmann::json::parse(req.getBodyString());
      outputService->setVolume(json["volume"].get<int>());
      res.setJsonContent("{\"success\":true}");
      res.setStatus(200);
    } catch (...) {
      res.setStatus(400);
    }
    return res;
  });
  app_.post("/api/audio/mute", [this](const StringHttpRequest &) {
    outputService->toggleMute();
    StringHttpResponse res;
    nlohmann::json wrapped;
    wrapped["success"] = true;
    wrapped["data"]["muted"] = outputService->isMuted();
    res.setJsonContent(wrapped.dump());
    res.setStatus(200);
    return res;
  });
  app_.get("/api/audio/output", [this](const StringHttpRequest &) {
    StringHttpResponse res;
    nlohmann::json wrapped;
    wrapped["success"] = true;
    wrapped["data"]["current"] = outputService->getCurrentOutput();
    wrapped["data"]["available"] = outputService->getAvailableOutputs();
    res.setJsonContent(wrapped.dump());
    res.setStatus(200);
    return res;
  });
  app_.post("/api/audio/output", [this](const StringHttpRequest &req) {
    StringHttpResponse res;
    std::cout << "[PlayerController] POST /api/audio/output: handler called"
              << std::endl;
    std::cout << "[PlayerController] body: '" << req.getBodyString() << "'"
              << std::endl;
    try {
      auto json = nlohmann::json::parse(req.getBodyString());
      if (!json.contains("output") || !json["output"].is_string()) {
        std::cout << "[PlayerController] missing 'output' field" << std::endl;
        res.setJsonContent(
            "{\"success\":false,\"error\":\"Missing output parameter\"}");
        res.setStatus(400);
        return res;
      }
      std::string target = json["output"].get<std::string>();
      std::cout << "[PlayerController] target='" << target << "'" << std::endl;
      bool ok = false;
      if (target == "speakers") {
        std::cout << "[PlayerController] calling switchToSpeakers()"
                  << std::endl;
        ok = outputService->switchToSpeakers();
        std::cout << "[PlayerController] switchToSpeakers returned " << ok
                  << std::endl;
      } else if (target == "headphones") {
        std::cout << "[PlayerController] calling switchToHeadphones()"
                  << std::endl;
        ok = outputService->switchToHeadphones();
        std::cout << "[PlayerController] switchToHeadphones returned " << ok
                  << std::endl;
      } else {
        std::cout << "[PlayerController] unknown target" << std::endl;
        res.setJsonContent(
            "{\"success\":false,\"error\":\"Unknown output target\"}");
        res.setStatus(400);
        return res;
      }
      nlohmann::json wrapped;
      wrapped["success"] = ok;
      if (!ok) {
        wrapped["error"] = "Failed to switch output";
      }
      res.setJsonContent(wrapped.dump());
      res.setStatus(ok ? 200 : 500);
      std::cout << "[PlayerController] response: " << wrapped.dump()
                << std::endl;
    } catch (const std::exception &e) {
      std::cout << "[PlayerController] exception: " << e.what() << std::endl;
      res.setJsonContent("{\"success\":false,\"error\":\"Invalid JSON\"}");
      res.setStatus(400);
    }
    return res;
  });
}
