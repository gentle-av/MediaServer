#include "MusicLibraryController.h"
#include <filesystem>

MusicLibraryController::MusicLibraryController(
    App &app, MusicRepository &repo, std::shared_ptr<MetadataCache> cache)
    : RestController<App>(app), musicRepository(repo), metadataCache(cache) {
  this->musicRepository.getEventBus().subscribe(
      "cacheinvalidated", [this](const std::string &) { this->clear_cache(); });
}

void MusicLibraryController::register_all_routes() {
  this->app_.get("/api/music/list",
                 [this](const StringHttpRequest &req) -> StringHttpResponse {
                   return this->handleListFiles(req);
                 });
}

StringHttpResponse
MusicLibraryController::handleListFiles(const StringHttpRequest &req) {
  StringHttpResponse res;
  try {
    auto allFiles = musicRepository.getAllTracks();
    nlohmann::json filesJson = nlohmann::json::array();
    for (const auto &track : *allFiles) {
      if (!std::filesystem::exists(track.filePath)) {
        continue;
      }
      nlohmann::json fileInfo;
      fileInfo["path"] = track.filePath;
      fileInfo["filename"] =
          std::filesystem::path(track.filePath).filename().string();
      fileInfo["title"] = track.title;
      fileInfo["artist"] = track.artist;
      fileInfo["album"] = track.album;
      fileInfo["duration"] = track.duration;
      fileInfo["track"] = track.track;
      fileInfo["year"] = track.year;
      fileInfo["genre"] = track.genre;
      filesJson.push_back(fileInfo);
    }
    nlohmann::json response;
    response["success"] = true;
    response["files"] = filesJson;
    response["count"] = static_cast<int>(filesJson.size());
    res.setJsonContent(response.dump());
    res.setStatus(200);
  } catch (const std::exception &e) {
    auto error = this->error_response(500, e.what());
    res.setStatus(500);
    res.setJsonContent(error.dump());
  }
  return res;
}
