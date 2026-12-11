#include "PlaylistController.h"
#include <algorithm>
#include <filesystem>
#include <random>

PlaylistController::PlaylistController(
    App &app, PlaylistRepository &playlistRepo, MusicRepository &musicRepo,
    std::shared_ptr<AudioPlaybackService> playbackService)
    : RestController<App>(app), playlistRepository(playlistRepo),
      musicRepository(musicRepo), playbackService(std::move(playbackService)) {}

void PlaylistController::register_all_routes() {
  this->app_.get("/api/playlists",
                 [this](const StringHttpRequest &req) -> StringHttpResponse {
                   return this->handleGetPlaylists(req);
                 });
  this->app_.get("/api/playlists/:name",
                 [this](const StringHttpRequest &req) -> StringHttpResponse {
                   return this->handleGetPlaylist(req);
                 });
  this->app_.post("/api/playlists",
                  [this](const StringHttpRequest &req) -> StringHttpResponse {
                    return this->handleCreatePlaylist(req);
                  });
  this->app_.put("/api/playlists/:name",
                 [this](const StringHttpRequest &req) -> StringHttpResponse {
                   return this->handleUpdatePlaylist(req);
                 });
  this->app_.del("/api/playlists/:name",
                 [this](const StringHttpRequest &req) -> StringHttpResponse {
                   return this->handleDeletePlaylist(req);
                 });
  this->app_.post("/api/playlists/:name/shuffle",
                  [this](const StringHttpRequest &req) -> StringHttpResponse {
                    return this->handleShufflePlaylist(req);
                  });
}

StringHttpResponse
PlaylistController::handleGetPlaylists(const StringHttpRequest &req) {
  return executeSafe([this]() {
    auto names = playlistRepository.getAllPlaylistNames();
    nlohmann::json response;
    response["success"] = true;
    response["playlists"] = playlistListToJson(names);
    response["count"] = static_cast<int>(names.size());
    StringHttpResponse res;
    res.setJsonContent(response.dump());
    res.setStatus(200);
    return res;
  });
}

StringHttpResponse
PlaylistController::handleCreatePlaylist(const StringHttpRequest &req) {
  return executeSafe([this, &req]() {
    auto body = parseRequestBody(req);
    if (!body) {
      return makeErrorResponse(400, "Invalid JSON body");
    }
    if (!body->contains("name") || !(*body)["name"].is_string()) {
      return makeErrorResponse(400, "Missing required field: name");
    }
    std::string name = (*body)["name"].get<std::string>();
    if (playlistRepository.playlistExists(name)) {
      return makeErrorResponse(409, "Playlist already exists: " + name);
    }
    std::vector<std::string> paths = extractTrackPaths(*body);
    Playlist playlist = playlistRepository.createFromFilePaths(paths);
    if (!playlistRepository.savePlaylist(name, playlist)) {
      return makeErrorResponse(500, "Failed to save playlist");
    }
    nlohmann::json response;
    response["success"] = true;
    response["message"] = "Playlist created successfully";
    response["name"] = name;
    response["track_count"] = static_cast<int>(playlist.size());
    StringHttpResponse res;
    res.setJsonContent(response.dump());
    res.setStatus(201);
    return res;
  });
}

StringHttpResponse
PlaylistController::handleUpdatePlaylist(const StringHttpRequest &req) {
  return executeSafe([this, &req]() {
    std::string name = StringHttpRequest::urlDecode(req.getParam("name"));
    if (!playlistRepository.playlistExists(name)) {
      return makeErrorResponse(404, "Playlist not found: " + name);
    }
    auto body = parseRequestBody(req);
    if (!body) {
      return makeErrorResponse(400, "Invalid JSON body");
    }
    if (!body->contains("tracks") || !(*body)["tracks"].is_array()) {
      return makeErrorResponse(400, "Missing or invalid field: tracks");
    }
    std::vector<std::string> paths = extractTrackPaths(*body);
    int currentIndex = 0;
    if (playbackService) {
      auto activeTracks = playbackService->getPlaylist();
      int activeIdx = playbackService->getCurrentIndex();
      if (activeIdx >= 0 && activeIdx < static_cast<int>(activeTracks.size())) {
        const std::string &activePath = activeTracks[activeIdx];
        for (int i = 0; i < static_cast<int>(paths.size()); ++i) {
          if (paths[i] == activePath) {
            currentIndex = i;
            break;
          }
        }
      }
    }
    Playlist playlist = playlistRepository.createFromFilePaths(paths);
    if (!playlist.empty()) {
      playlist.setCurrentIndex(currentIndex);
    }
    if (!playlistRepository.savePlaylist(name, playlist)) {
      return makeErrorResponse(500, "Failed to update playlist");
    }
    syncPlaybackState(playlist);
    nlohmann::json response;
    response["success"] = true;
    response["message"] = "Playlist updated successfully";
    response["name"] = name;
    response["track_count"] = static_cast<int>(playlist.size());
    StringHttpResponse res;
    res.setJsonContent(response.dump());
    res.setStatus(200);
    return res;
  });
}

StringHttpResponse
PlaylistController::handleDeletePlaylist(const StringHttpRequest &req) {
  return executeSafe([this, &req]() {
    std::string name = StringHttpRequest::urlDecode(req.getParam("name"));
    if (!playlistRepository.playlistExists(name)) {
      return makeErrorResponse(404, "Playlist not found: " + name);
    }
    if (!playlistRepository.deletePlaylist(name)) {
      return makeErrorResponse(500, "Failed to delete playlist");
    }
    nlohmann::json response;
    response["success"] = true;
    response["message"] = "Playlist deleted successfully";
    response["name"] = name;
    StringHttpResponse res;
    res.setJsonContent(response.dump());
    res.setStatus(200);
    return res;
  });
}

StringHttpResponse
PlaylistController::handleShufflePlaylist(const StringHttpRequest &req) {
  return executeSafe([this, &req]() {
    std::string name = StringHttpRequest::urlDecode(req.getParam("name"));
    auto playlist = playlistRepository.loadPlaylist(name);
    if (!playlist) {
      return makeErrorResponse(404, "Playlist not found: " + name);
    }
    auto tracks = playlist->getAllTracks();
    std::string activeTrackPath;
    if (playbackService) {
      auto activeList = playbackService->getPlaylist();
      int activeIdx = playbackService->getCurrentIndex();
      if (activeIdx >= 0 && activeIdx < static_cast<int>(activeList.size())) {
        activeTrackPath = activeList[activeIdx];
      }
    }
    if (activeTrackPath.empty()) {
      int savedIdx = playlist->getCurrentIndex();
      if (savedIdx >= 0 && savedIdx < static_cast<int>(tracks.size())) {
        activeTrackPath = tracks[savedIdx].filePath;
      }
    }
    if (tracks.size() >= 2) {
      static std::random_device rd;
      static std::mt19937 g(rd());
      std::shuffle(tracks.begin(), tracks.end(), g);
    }
    int newCurrentIndex = 0;
    if (!activeTrackPath.empty()) {
      for (int i = 0; i < static_cast<int>(tracks.size()); ++i) {
        if (tracks[i].filePath == activeTrackPath) {
          newCurrentIndex = i;
          break;
        }
      }
    }
    Playlist shuffledPlaylist(std::move(tracks));
    if (!shuffledPlaylist.empty()) {
      shuffledPlaylist.setCurrentIndex(newCurrentIndex);
    }
    if (!playlistRepository.savePlaylist(name, shuffledPlaylist)) {
      return makeErrorResponse(500, "Failed to shuffle playlist");
    }
    syncPlaybackState(shuffledPlaylist);
    nlohmann::json response;
    response["success"] = true;
    response["message"] = "Playlist shuffled successfully";
    response["name"] = name;
    response["current_index"] = newCurrentIndex;
    StringHttpResponse res;
    res.setJsonContent(response.dump());
    res.setStatus(200);
    return res;
  });
}

StringHttpResponse PlaylistController::executeSafe(
    const std::function<StringHttpResponse()> &action) {
  try {
    return action();
  } catch (const std::exception &e) {
    return makeErrorResponse(500, e.what());
  }
}

StringHttpResponse
PlaylistController::makeErrorResponse(int status, const std::string &message) {
  StringHttpResponse res;
  res.setStatus(status);
  res.setJsonContent(this->error_response(status, message).dump());
  return res;
}

std::optional<nlohmann::json>
PlaylistController::parseRequestBody(const StringHttpRequest &req) {
  try {
    return nlohmann::json::parse(req.getBodyString());
  } catch (...) {
    return std::nullopt;
  }
}

std::vector<std::string>
PlaylistController::extractTrackPaths(const nlohmann::json &body) const {
  std::vector<std::string> paths;
  if (body.contains("tracks") && body["tracks"].is_array()) {
    for (const auto &track : body["tracks"]) {
      if (track.is_string()) {
        paths.push_back(track.get<std::string>());
      }
    }
  }
  return paths;
}

void PlaylistController::syncPlaybackState(const Playlist &playlist) {
  if (!playbackService) {
    return;
  }
  std::vector<std::string> paths;
  paths.reserve(playlist.size());
  for (const auto &track : playlist.getAllTracks()) {
    paths.push_back(track.filePath);
  }
  playbackService->updatePlaylistOrder(paths, playlist.getCurrentIndex());
}

nlohmann::json
PlaylistController::playlistToJson(const Playlist &playlist,
                                   const std::string &name) const {
  nlohmann::json obj;
  obj["name"] = name;
  obj["current_index"] = playlist.getCurrentIndex();
  obj["track_count"] = static_cast<int>(playlist.size());
  obj["empty"] = playlist.empty();
  nlohmann::json tracksJson = nlohmann::json::array();
  for (const auto &track : playlist.getAllTracks()) {
    nlohmann::json trackJson;
    trackJson["file_path"] = track.filePath;
    trackJson["title"] = track.title.empty() ? "Unknown" : track.title;
    trackJson["artist"] = track.artist;
    trackJson["album"] = track.album;
    trackJson["duration"] = track.duration;
    trackJson["track"] = track.track;
    trackJson["year"] = track.year;
    trackJson["genre"] = track.genre;
    tracksJson.push_back(std::move(trackJson));
  }
  obj["tracks"] = std::move(tracksJson);
  return obj;
}

nlohmann::json PlaylistController::playlistListToJson(
    const std::vector<std::string> &names) const {
  nlohmann::json arr = nlohmann::json::array();
  for (const auto &name : names) {
    nlohmann::json obj;
    obj["name"] = name;
    obj["track_count"] = playlistRepository.getTrackCount(name);
    arr.push_back(std::move(obj));
  }
  return arr;
}

StringHttpResponse
PlaylistController::handleGetPlaylist(const StringHttpRequest &req) {
  return executeSafe([this, &req]() {
    std::string name = StringHttpRequest::urlDecode(req.getParam("name"));
    auto playlist = playlistRepository.loadPlaylist(name);
    if (!playlist) {
      return makeErrorResponse(404, "Playlist not found: " + name);
    }
    nlohmann::json response;
    response["success"] = true;
    response["playlist"] = playlistToJson(*playlist, name);
    StringHttpResponse res;
    res.setJsonContent(response.dump());
    res.setStatus(200);
    return res;
  });
}
