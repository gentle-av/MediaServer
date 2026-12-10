#include "MusicLibraryController.h"
#include <algorithm>
#include <filesystem>
#include <fstream>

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
  this->app_.get("/api/music/stream",
                 [this](const StringHttpRequest &req) -> StringHttpResponse {
                   return this->handleStreamFile(req);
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

StringHttpResponse
MusicLibraryController::handleStreamFile(const StringHttpRequest &req) {
  StringHttpResponse res;
  std::string rawPath = req.getQuery("path");
  std::string filePath = StringHttpRequest::urlDecode(rawPath);
  if (filePath.empty()) {
    res.setStatus(400);
    res.setJsonContent(this->error_response(400, "Missing path").dump());
    return res;
  }
  auto track = musicRepository.getTrack(filePath);
  if (!track.has_value() || !std::filesystem::exists(filePath)) {
    res.setStatus(404);
    res.setJsonContent(this->error_response(404, "Track not found").dump());
    return res;
  }
  std::ifstream file(filePath, std::ios::binary | std::ios::ate);
  if (!file.is_open()) {
    res.setStatus(500);
    res.setJsonContent(this->error_response(500, "Cannot open file").dump());
    return res;
  }
  size_t totalSize = static_cast<size_t>(file.tellg());
  std::string mime = detectAudioMimeType(filePath);
  res.setHeader("Content-Type", mime);
  res.setHeader("Accept-Ranges", "bytes");
  std::string rangeHeader = req.getHeader("Range");
  if (!rangeHeader.empty() && rangeHeader.rfind("bytes=", 0) == 0) {
    std::string spec = rangeHeader.substr(6);
    size_t dashPos = spec.find('-');
    size_t start = 0;
    size_t end = totalSize > 0 ? totalSize - 1 : 0;
    try {
      if (dashPos != std::string::npos) {
        std::string startStr = spec.substr(0, dashPos);
        std::string endStr = spec.substr(dashPos + 1);
        if (!startStr.empty()) {
          start = std::stoull(startStr);
        }
        if (!endStr.empty()) {
          end = std::stoull(endStr);
        }
      }
    } catch (...) {
      res.setStatus(416);
      return res;
    }
    if (start >= totalSize || end >= totalSize || start > end) {
      res.setStatus(416);
      res.setHeader("Content-Range", "bytes */" + std::to_string(totalSize));
      return res;
    }
    size_t chunkLen = end - start + 1;
    std::string buffer(chunkLen, '\0');
    file.seekg(static_cast<std::streamoff>(start));
    file.read(buffer.data(), static_cast<std::streamsize>(chunkLen));
    res.setStatus(206);
    res.setHeader("Content-Range", "bytes " + std::to_string(start) + "-" +
                                       std::to_string(end) + "/" +
                                       std::to_string(totalSize));
    res.setHeader("Content-Length", std::to_string(chunkLen));
    res.setBodyContent(std::move(buffer));
    return res;
  }
  std::string buffer(totalSize, '\0');
  file.seekg(0);
  file.read(buffer.data(), static_cast<std::streamsize>(totalSize));
  res.setStatus(200);
  res.setHeader("Content-Length", std::to_string(totalSize));
  res.setBodyContent(std::move(buffer));
  return res;
}

std::string
MusicLibraryController::detectAudioMimeType(const std::string &filePath) const {
  std::string ext = std::filesystem::path(filePath).extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
  if (ext == ".mp3")
    return "audio/mpeg";
  if (ext == ".flac")
    return "audio/flac";
  if (ext == ".ogg" || ext == ".opus")
    return "audio/ogg";
  if (ext == ".wav")
    return "audio/wav";
  if (ext == ".m4a" || ext == ".aac")
    return "audio/mp4";
  return "application/octet-stream";
}
