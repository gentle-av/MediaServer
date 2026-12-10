#pragma once

#include "../../repositories/MusicRepository.h"
#include "../../repositories/PlaylistRepository.h"
#include "../../services/player/AudioPlaybackService.h"
#include <functional>
#include <html-server/app/App.h>
#include <html-server/controllers/RestController.h>
#include <html-server/templates/HttpResponse.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

class PlaylistController : public RestController<App> {
public:
  explicit PlaylistController(
      App &app, PlaylistRepository &playlistRepo, MusicRepository &musicRepo,
      std::shared_ptr<AudioPlaybackService> playbackService);
  ~PlaylistController() override = default;

protected:
  void register_all_routes() override;

private:
  PlaylistRepository &playlistRepository;
  MusicRepository &musicRepository;
  std::shared_ptr<AudioPlaybackService> playbackService;
  StringHttpResponse handleGetPlaylists(const StringHttpRequest &req);
  StringHttpResponse handleGetPlaylist(const StringHttpRequest &req);
  StringHttpResponse handleCreatePlaylist(const StringHttpRequest &req);
  StringHttpResponse handleUpdatePlaylist(const StringHttpRequest &req);
  StringHttpResponse handleDeletePlaylist(const StringHttpRequest &req);
  StringHttpResponse handleShufflePlaylist(const StringHttpRequest &req);
  StringHttpResponse
  executeSafe(const std::function<StringHttpResponse()> &action);
  StringHttpResponse makeErrorResponse(int status, const std::string &message);
  std::optional<nlohmann::json> parseRequestBody(const StringHttpRequest &req);
  std::vector<std::string> extractTrackPaths(const nlohmann::json &body) const;
  void syncPlaybackState(const Playlist &playlist);
  nlohmann::json playlistToJson(const Playlist &playlist,
                                const std::string &name) const;
  nlohmann::json
  playlistListToJson(const std::vector<std::string> &names) const;
};
