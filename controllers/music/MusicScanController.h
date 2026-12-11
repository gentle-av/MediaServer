#pragma once

#include "../../repositories/MusicRepository.h"
#include "../../repositories/PlaylistRepository.h"
#include <atomic>
#include <html-server/app/App.h>
#include <html-server/controllers/RestController.h>

class MusicScanController : public RestController<App> {
private:
  MusicRepository &musicRepository;
  PlaylistRepository &playlistRepository;
  std::string musicDirectory;
  std::atomic<int> scanTotal{0};
  std::atomic<int> scanProcessed{0};
  std::atomic<bool> scanFinished{false};
  std::atomic<bool> scanSuccess{true};
  std::atomic<int> embedTotal{0};
  std::atomic<int> embedProcessed{0};
  std::atomic<bool> embedFinished{false};
  std::atomic<bool> embedSuccess{true};

public:
  explicit MusicScanController(App &app, MusicRepository &repo,
                               PlaylistRepository &playlistRepo,
                               const std::string &musicDir);
  ~MusicScanController() = default;

protected:
  void register_all_routes() override;

private:
  nlohmann::json handleRemoveMissing(const StringHttpRequest &req);
  nlohmann::json handleStartScan(const StringHttpRequest &req);
  nlohmann::json handleScanStatus(const StringHttpRequest &req);
  nlohmann::json handleStartEmbeddingIndex(const StringHttpRequest &req);
  nlohmann::json handleEmbeddingIndexStatus(const StringHttpRequest &req);
};
