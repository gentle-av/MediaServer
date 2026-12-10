#pragma once

#include "../../repositories/MusicRepository.h"
#include "../../services/music/MetadataCache.h"
#include <html-server/app/App.h>
#include <html-server/controllers/RestController.h>
#include <html-server/templates/HttpResponse.h>
#include <nlohmann/json.hpp>
#include <string>

class MusicLibraryController : public RestController<App> {
public:
  explicit MusicLibraryController(
      App &app, MusicRepository &repo,
      std::shared_ptr<MetadataCache> cache = nullptr);
  ~MusicLibraryController() = default;

protected:
  void register_all_routes() override;

private:
  MusicRepository &musicRepository;
  std::shared_ptr<MetadataCache> metadataCache;
  StringHttpResponse handleListFiles(const StringHttpRequest &req);
  StringHttpResponse handleStreamFile(const StringHttpRequest &req);
  std::string detectAudioMimeType(const std::string &filePath) const;
};
