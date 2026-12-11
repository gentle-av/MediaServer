#include "MusicScanController.h"

MusicScanController::MusicScanController(App &app, MusicRepository &repo,
                                         PlaylistRepository &playlistRepo,
                                         const std::string &musicDir)
    : RestController<App>(app), musicRepository(repo),
      playlistRepository(playlistRepo), musicDirectory(musicDir) {}

nlohmann::json
MusicScanController::handleRemoveMissing(const StringHttpRequest &req) {
  if (musicRepository.isScanning()) {
    auto error = this->error_response(409, "Scan already in progress");
    error["scanning"] = false;
    return error;
  }
  std::string targetDir = musicDirectory;
  auto queryDir = req.getQuery("dir");
  if (!queryDir.empty()) {
    targetDir = queryDir;
  }
  musicRepository.scanMusicDirectoryAsync(targetDir,
                                          [](int total, int processed) {});
  nlohmann::json response = this->success_response("Force rescan started");
  response["scanning"] = true;
  response["directory"] = targetDir;
  return response;
}

nlohmann::json
MusicScanController::handleStartScan(const StringHttpRequest &req) {
  if (musicRepository.isScanning()) {
    auto resp = this->error_response(409, "Scan already in progress");
    resp["scanning"] = true;
    return resp;
  }
  std::string targetDir = musicDirectory;
  auto queryDir = req.getQuery("dir");
  if (!queryDir.empty()) {
    targetDir = queryDir;
  } else {
    auto body = req.getBodyString();
    if (!body.empty()) {
      try {
        auto json = nlohmann::json::parse(body);
        if (json.contains("dir") && json["dir"].is_string()) {
          targetDir = json["dir"].get<std::string>();
        }
      } catch (...) {
      }
    }
  }
  scanTotal = 0;
  scanProcessed = 0;
  scanFinished = false;
  scanSuccess = true;
  auto future = musicRepository.scanMusicDirectoryAsync(
      targetDir, [this](int total, int processed) {
        scanTotal = total;
        scanProcessed = processed;
      });
  std::thread([this, future]() mutable {
    bool ok = future.get();
    scanSuccess = ok;
    scanFinished = true;
  }).detach();
  nlohmann::json resp = this->success_response("Scan started");
  resp["scanning"] = true;
  resp["directory"] = targetDir;
  return resp;
}

nlohmann::json
MusicScanController::handleScanStatus(const StringHttpRequest &req) {
  nlohmann::json resp;
  resp["success"] = true;
  resp["scanning"] = musicRepository.isScanning();
  resp["finished"] = scanFinished.load();
  resp["scan_result"] = scanSuccess.load() ? "ok" : "error";
  resp["total"] = scanTotal.load();
  resp["processed"] = scanProcessed.load();
  resp["progress"] = scanTotal.load() > 0
                         ? (scanProcessed.load() * 100 / scanTotal.load())
                         : 0;
  return resp;
}

void MusicScanController::register_all_routes() {
  this->app_.post("/api/music/remove-missing",
                  [this](const StringHttpRequest &req) -> StringHttpResponse {
                    StringHttpResponse res;
                    auto result = handleRemoveMissing(req);
                    if (result.contains("scanning") &&
                        !result["scanning"].get<bool>()) {
                      res.setStatus(409);
                      res.setJsonContent(result.dump());
                      return res;
                    }
                    res.setJsonContent(result.dump());
                    res.setStatus(200);
                    return res;
                  });
  this->app_.post("/api/music/scan",
                  [this](const StringHttpRequest &req) -> StringHttpResponse {
                    StringHttpResponse res;
                    nlohmann::json result = handleStartScan(req);
                    res.setJsonContent(result.dump());
                    res.setStatus(result.value("success", false) ? 200 : 409);
                    return res;
                  });
  this->app_.get("/api/music/scan/status",
                 [this](const StringHttpRequest &req) -> StringHttpResponse {
                   StringHttpResponse res;
                   nlohmann::json result = handleScanStatus(req);
                   res.setJsonContent(result.dump());
                   res.setStatus(200);
                   return res;
                 });
  this->app_.post("/api/music/embeddings/index",
                  [this](const StringHttpRequest &req) -> StringHttpResponse {
                    StringHttpResponse res;
                    nlohmann::json result = handleStartEmbeddingIndex(req);
                    res.setJsonContent(result.dump());
                    res.setStatus(result.value("success", false) ? 200 : 409);
                    return res;
                  });
  this->app_.get("/api/music/embeddings/status",
                 [this](const StringHttpRequest &req) -> StringHttpResponse {
                   StringHttpResponse res;
                   nlohmann::json result = handleEmbeddingIndexStatus(req);
                   res.setJsonContent(result.dump());
                   res.setStatus(200);
                   return res;
                 });
}

nlohmann::json
MusicScanController::handleStartEmbeddingIndex(const StringHttpRequest &req) {
  if (musicRepository.isIndexingEmbeddings()) {
    auto resp =
        this->error_response(409, "Embedding indexing already in progress");
    resp["indexing"] = true;
    return resp;
  }
  embedTotal = 0;
  embedProcessed = 0;
  embedFinished = false;
  embedSuccess = true;
  auto future =
      musicRepository.indexEmbeddingsAsync([this](int total, int processed) {
        embedTotal = total;
        embedProcessed = processed;
      });
  std::thread([this, future]() mutable {
    bool ok = future.get();
    embedSuccess = ok;
    embedFinished = true;
  }).detach();
  nlohmann::json resp = this->success_response("Embedding indexing started");
  resp["indexing"] = true;
  return resp;
}

nlohmann::json
MusicScanController::handleEmbeddingIndexStatus(const StringHttpRequest &req) {
  nlohmann::json resp;
  resp["success"] = true;
  resp["indexing"] = musicRepository.isIndexingEmbeddings();
  resp["finished"] = embedFinished.load();
  resp["index_result"] = embedSuccess.load() ? "ok" : "error";
  resp["total"] = embedTotal.load();
  resp["processed"] = embedProcessed.load();
  resp["progress"] = embedTotal.load() > 0
                         ? (embedProcessed.load() * 100 / embedTotal.load())
                         : 0;
  return resp;
}
