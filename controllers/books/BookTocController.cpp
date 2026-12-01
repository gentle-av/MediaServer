#include "BookTocController.h"
#include "../../services/books/BookContentService.h"

BookTocController::BookTocController(App &app,
                                     std::shared_ptr<BookService> service)
    : RestController<App>(app), bookService(std::move(service)) {}

void BookTocController::register_all_routes() {
  this->app_.get("/api/books/toc",
                 [this](const StringHttpRequest &req) -> StringHttpResponse {
                   return this->handleGetBookToc(req);
                 });
  this->app_.post("/api/books/toc/refresh",
                  [this](const StringHttpRequest &req) -> StringHttpResponse {
                    return this->handleRefreshBookToc(req);
                  });
}

StringHttpResponse
BookTocController::handleGetBookToc(const StringHttpRequest &req) {
  StringHttpResponse res;
  try {
    std::string path = StringHttpRequest::urlDecode(req.getQuery("path"));
    if (path.empty()) {
      auto body = req.getBodyString();
      if (!body.empty()) {
        auto json = nlohmann::json::parse(body);
        path = json.value("path", "");
      }
    }
    if (path.empty()) {
      res.setStatus(400);
      res.setJsonContent(this->error_response(400, "Missing path").dump());
      return res;
    }
    auto toc = bookService->getBookToc(path);
    nlohmann::json arr = nlohmann::json::array();
    for (const auto &item : toc) {
      nlohmann::json j;
      j["index"] = item.index;
      j["depth"] = item.depth;
      j["title"] = item.title;
      j["charOffset"] = item.charOffset;
      arr.push_back(std::move(j));
    }
    nlohmann::json resp;
    resp["success"] = true;
    resp["path"] = path;
    resp["toc"] = std::move(arr);
    resp["count"] = static_cast<int>(toc.size());
    res.setJsonContent(
        resp.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
    res.setStatus(200);
  } catch (const std::exception &e) {
    res.setStatus(500);
    res.setJsonContent(this->error_response(500, e.what()).dump());
  }
  return res;
}

StringHttpResponse
BookTocController::handleRefreshBookToc(const StringHttpRequest &req) {
  StringHttpResponse res;
  try {
    auto json = nlohmann::json::parse(req.getBodyString());
    std::string path = json.value("path", "");
    if (path.empty()) {
      res.setStatus(400);
      res.setJsonContent(this->error_response(400, "Missing path").dump());
      return res;
    }
    BookContentService::getInstance().invalidateCache(path);
    if (bookService->refreshBookToc(path)) {
      res.setJsonContent(this->success_response("TOC refreshed").dump());
      res.setStatus(200);
    } else {
      res.setJsonContent(
          this->error_response(404, "File not found or failed to parse")
              .dump());
      res.setStatus(404);
    }
  } catch (const std::exception &e) {
    res.setStatus(500);
    res.setJsonContent(this->error_response(500, e.what()).dump());
  }
  return res;
}
