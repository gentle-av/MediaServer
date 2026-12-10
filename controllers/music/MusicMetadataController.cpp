#include "controllers/music/MusicMetadataController.h"
#include "services/music/MetadataExtractor.h"
#include <filesystem>
#include <unordered_set>
namespace fs = std::filesystem;

MusicMetadataController::MusicMetadataController(
    App &app, std::shared_ptr<MusicDatabase> db,
    std::shared_ptr<MetadataCache> cache, MusicRepository &repo)
    : RestController<App>(app), db(db), cache(cache), musicRepository(repo) {}

void MusicMetadataController::register_all_routes() {
  this->app_.post("/api/music/update-tags",
                  [this](const StringHttpRequest &req) -> StringHttpResponse {
                    return this->handleUpdateFileTags(req);
                  });
  this->app_.get("/api/music/stats",
                 [this](const StringHttpRequest &req) -> StringHttpResponse {
                   return this->handleGetDatabaseStats(req);
                 });
}

StringHttpResponse
MusicMetadataController::handleUpdateFileTags(const StringHttpRequest &req) {
  StringHttpResponse res;
  nlohmann::json json;
  try {
    json = nlohmann::json::parse(req.getBody());
  } catch (...) {
    res.setStatus(400);
    res.setJsonContent(this->error_response(400, "Invalid JSON body").dump());
    return res;
  }
  if (!json.contains("path")) {
    res.setStatus(400);
    res.setJsonContent(
        this->error_response(400, "Parameter 'path' is required").dump());
    return res;
  }
  std::string decodedPath = json["path"].get<std::string>();
  try {
    if (!fs::exists(decodedPath)) {
      res.setStatus(404);
      res.setJsonContent(
          this->error_response(404, "File does not exist").dump());
      return res;
    }
    auto existingArt = db->getAlbumArt(decodedPath);
    MusicMetadata newMetadata;
    if (json.contains("title"))
      newMetadata.title = json["title"].get<std::string>();
    if (json.contains("artist"))
      newMetadata.artist = json["artist"].get<std::string>();
    if (json.contains("album"))
      newMetadata.album = json["album"].get<std::string>();
    if (json.contains("genre"))
      newMetadata.genre = json["genre"].get<std::string>();
    if (json.contains("track"))
      newMetadata.track = json["track"].get<int>();
    if (json.contains("year"))
      newMetadata.year = json["year"].get<int>();
    if (!MetadataExtractor::updateFileTags(decodedPath, newMetadata)) {
      res.setStatus(500);
      res.setJsonContent(
          this->error_response(
                  500, "Failed to update tags. Only FLAC files are supported.")
              .dump());
      return res;
    }
    MusicMetadata updatedMetadata;
    if (MetadataExtractor::extractMetadata(decodedPath, updatedMetadata)) {
      db->addFile(decodedPath, updatedMetadata);
      cache->erase(decodedPath);
      cache->put(decodedPath, updatedMetadata);
      std::vector<char> albumArt;
      if (MetadataExtractor::extractAlbumArt(decodedPath, albumArt)) {
        db->saveAlbumArt(decodedPath, albumArt);
      } else if (!existingArt.data.empty()) {
        db->saveAlbumArt(decodedPath, existingArt.data);
      }
    }
    musicRepository.invalidateAll();
    nlohmann::json data = this->success_response("Tags updated successfully");
    data["path"] = decodedPath;
    data["title"] = updatedMetadata.title;
    data["artist"] = updatedMetadata.artist;
    data["album"] = updatedMetadata.album;
    data["track"] = updatedMetadata.track;
    data["year"] = updatedMetadata.year;
    data["genre"] = updatedMetadata.genre;
    res.setJsonContent(data.dump());
    res.setStatus(200);
  } catch (const std::exception &e) {
    res.setStatus(500);
    res.setJsonContent(this->error_response(500, e.what()).dump());
  }
  return res;
}

StringHttpResponse
MusicMetadataController::handleGetDatabaseStats(const StringHttpRequest &req) {
  StringHttpResponse res;
  try {
    auto allFiles = db->getAllFilePaths();
    int filesWithTags = 0;
    int filesWithoutTitle = 0;
    int filesWithArtist = 0;
    int filesWithAlbum = 0;
    std::unordered_set<std::string> uniqueArtists;
    std::unordered_set<std::string> uniqueAlbums;
    for (const auto &filePath : allFiles) {
      MusicMetadata metadata;
      if (db->getMetadata(filePath, metadata)) {
        if (!metadata.title.empty() && metadata.title != "Unknown") {
          filesWithTags++;
        } else {
          filesWithoutTitle++;
        }
        if (!metadata.artist.empty() && metadata.artist != "Unknown") {
          filesWithArtist++;
          uniqueArtists.insert(metadata.artist);
        }
        if (!metadata.album.empty() && metadata.album != "Unknown") {
          filesWithAlbum++;
          uniqueAlbums.insert(metadata.album);
        }
      }
    }
    nlohmann::json data = this->success_response("Stats retrieved");
    data["total_files"] = static_cast<int>(allFiles.size());
    data["files_with_tags"] = filesWithTags;
    data["files_without_title"] = filesWithoutTitle;
    data["files_with_artist"] = filesWithArtist;
    data["files_with_album"] = filesWithAlbum;
    data["unique_artists"] = static_cast<int>(uniqueArtists.size());
    data["unique_albums"] = static_cast<int>(uniqueAlbums.size());
    data["tag_coverage_percent"] =
        allFiles.empty() ? 0 : (filesWithTags * 100 / allFiles.size());
    res.setJsonContent(data.dump());
    res.setStatus(200);
  } catch (const std::exception &e) {
    res.setStatus(500);
    res.setJsonContent(this->error_response(500, e.what()).dump());
  }
  return res;
}
