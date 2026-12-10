#pragma once

#include "../../database/MusicDatabase.h"
#include "../../repositories/MusicRepository.h"
#include "../../services/music/MetadataCache.h"
#include <html-server/app/App.h>
#include <html-server/controllers/RestController.h>
#include <html-server/templates/HttpResponse.h>
#include <memory>
#include <nlohmann/json.hpp>

class MusicMetadataController : public RestController<App> {
public:
  MusicMetadataController(App &app, std::shared_ptr<MusicDatabase> db,
                          std::shared_ptr<MetadataCache> cache,
                          MusicRepository &repo);
  ~MusicMetadataController() = default;

protected:
  void register_all_routes() override;

private:
  std::shared_ptr<MusicDatabase> db;
  std::shared_ptr<MetadataCache> cache;
  MusicRepository &musicRepository;
  StringHttpResponse handleUpdateFileTags(const StringHttpRequest &req);
  StringHttpResponse handleGetDatabaseStats(const StringHttpRequest &req);
};
