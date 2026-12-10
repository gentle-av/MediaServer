#include "AlbumArtController.h"
#include <filesystem>
namespace fs = std::filesystem;

AlbumArtController::AlbumArtController(App &app,
                                       std::shared_ptr<MusicDatabase> db,
                                       MusicRepository &repo)
    : RestController<App>(app), db(db), musicRepository(repo) {}

void AlbumArtController::register_all_routes() {
  this->app_.get("/api/music/albumart/by-album",
                 [this](const StringHttpRequest &req) -> StringHttpResponse {
                   return this->handleGetAlbumArtByAlbum(req);
                 });
  this->app_.post("/api/music/upload-album-art",
                  [this](const StringHttpRequest &req) -> StringHttpResponse {
                    return this->handleUploadAlbumArt(req);
                  });
}

StringHttpResponse
AlbumArtController::handleGetAlbumArtByAlbum(const StringHttpRequest &req) {
  StringHttpResponse res;
  std::string album = this->getQueryParam(req, "album");
  std::string artistFilter = this->getQueryParam(req, "artist");
  if (album.empty()) {
    res.setStatus(400);
    res.setJsonContent("{\"error\":\"Missing album parameter\"}");
    return res;
  }
  if (!db) {
    res.setStatus(500);
    res.setJsonContent("{\"error\":\"Database not initialized\"}");
    return res;
  }
  std::string filePath = db->getFilePathByAlbumRaw(album, artistFilter);
  if (!filePath.empty()) {
    auto albumArt = db->getAlbumArt(filePath);
    if (!albumArt.data.empty()) {
      return createImageResponse(albumArt.data);
    }
  }
  auto tracks = db->getTracksByAlbumRaw(album, artistFilter);
  for (const auto &track : tracks) {
    auto albumArt = db->getAlbumArt(track.filePath);
    if (!albumArt.data.empty()) {
      return createImageResponse(albumArt.data);
    }
  }
  res.setStatus(404);
  res.setJsonContent("{\"error\":\"Album art not found\"}");
  return res;
}

StringHttpResponse
AlbumArtController::handleUploadAlbumArt(const StringHttpRequest &req) {
  StringHttpResponse res;
  auto json = parseJsonBody(req);
  if (json.is_null() || !json.contains("path") ||
      !json.contains("image_data")) {
    res.setStatus(400);
    res.setJsonContent(
        this->error_response(400, "Missing required parameters").dump());
    return res;
  }
  std::string filePath = json["path"].get<std::string>();
  std::string imageBase64 = json["image_data"].get<std::string>();
  if (!fs::exists(filePath)) {
    res.setStatus(404);
    res.setJsonContent(this->error_response(404, "File does not exist").dump());
    return res;
  }
  std::vector<char> imageData = base64Decode(imageBase64);
  if (imageData.empty()) {
    res.setStatus(400);
    res.setJsonContent(
        this->error_response(400, "Failed to decode base64").dump());
    return res;
  }
  db->saveAlbumArt(filePath, imageData);
  musicRepository.invalidateAll();
  nlohmann::json responseData;
  responseData["success"] = true;
  responseData["path"] = filePath;
  responseData["size"] = static_cast<int>(imageData.size());
  responseData["status"] = "success";
  res.setStatus(200);
  res.setJsonContent(responseData.dump());
  return res;
}

StringHttpResponse
AlbumArtController::createImageResponse(const std::vector<char> &artData) {
  StringHttpResponse res;
  if (artData.empty()) {
    res.setStatus(404);
    return res;
  }
  std::string mime = detectMimeType(artData);
  res.setHeader("Content-Type", mime);
  res.setHeader("Content-Length", std::to_string(artData.size()));
  res.setBodyContent(std::string(artData.data(), artData.size()));
  res.setStatus(200);
  return res;
}

std::string AlbumArtController::detectMimeType(const std::vector<char> &data) {
  if (data.size() >= 4) {
    if (data[0] == (char)0xFF && data[1] == (char)0xD8)
      return "image/jpeg";
    if (data[0] == (char)0x89 && data[1] == (char)0x50)
      return "image/png";
    if (data[0] == (char)0x47 && data[1] == (char)0x49)
      return "image/gif";
  }
  return "application/octet-stream";
}

std::string
AlbumArtController::getQueryParam(const StringHttpRequest &req,
                                  const std::string &key,
                                  const std::string &defaultValue) const {
  auto value = req.getQuery(key);
  return value.empty() ? defaultValue : value;
}

nlohmann::json
AlbumArtController::parseJsonBody(const StringHttpRequest &req) const {
  try {
    return nlohmann::json::parse(req.getBodyString());
  } catch (...) {
    return nlohmann::json();
  }
}

std::vector<char>
AlbumArtController::base64Decode(const std::string &base64Str) {
  static const std::string b64Chars =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::vector<int> b64Table(256, -1);
  for (int i = 0; i < 64; i++)
    b64Table[b64Chars[i]] = i;
  std::vector<char> decodedData;
  int bitBuffer = 0;
  int bitCount = -8;
  for (unsigned char currentChar : base64Str) {
    if (b64Table[currentChar] == -1)
      continue;
    bitBuffer = (bitBuffer << 6) + b64Table[currentChar];
    bitCount += 6;
    if (bitCount >= 0) {
      decodedData.push_back(char((bitBuffer >> bitCount) & 0xFF));
      bitCount -= 8;
    }
  }
  return decodedData;
}
