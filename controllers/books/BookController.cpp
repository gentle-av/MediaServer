#include "BookController.h"
#include "../../services/books/BookContentService.h"
#include <filesystem>

BookController::BookController(App &app, std::shared_ptr<BookService> service)
    : RestController<App>(app), bookService(std::move(service)) {}

void BookController::register_all_routes() {
  app_.get("/api/books", [this](const StringHttpRequest &req) {
    return handleGetBooks(req);
  });
  app_.get("/api/books/cover", [this](const StringHttpRequest &req) {
    return handleGetCover(req);
  });
  app_.post("/api/books/content", [this](const StringHttpRequest &req) {
    return handleGetBookContent(req);
  });
  app_.post("/api/books/progress", [this](const StringHttpRequest &req) {
    return handleSaveProgress(req);
  });
  app_.get("/api/books/progress", [this](const StringHttpRequest &req) {
    return handleGetProgress(req);
  });
}

StringHttpResponse
BookController::handleGetBooks(const StringHttpRequest &req) {
  StringHttpResponse res;
  try {
    auto books = bookService->getAllBooks();
    nlohmann::json arr = nlohmann::json::array();
    for (const auto &b : books) {
      nlohmann::json j;
      j["id"] = b.id;
      j["path"] = b.filePath;
      j["title"] = b.title;
      j["genre"] = b.genre;
      j["lang"] = b.language;
      j["sequence"] = b.sequence;
      j["seq_number"] = b.sequenceNumber;
      j["has_cover"] = bookService->hasBookCover(b.filePath);
      j["author"] = b.author;
      arr.push_back(j);
    }
    nlohmann::json resp;
    resp["success"] = true;
    resp["books"] = arr;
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
BookController::handleGetCover(const StringHttpRequest &req) {
  StringHttpResponse res;
  std::string path = req.getQuery("path");
  auto cover = bookService->getBookCover(path);
  if (cover.empty()) {
    res.setStatus(404);
  } else {
    std::string mime = "image/jpeg";
    if (cover.size() > 4 && cover[0] == '\x89' && cover[1] == 'P')
      mime = "image/png";
    res.setHeader("Content-Type", mime);
    res.setBodyContent(std::string(cover.data(), cover.size()));
    res.setStatus(200);
  }
  return res;
}

StringHttpResponse
BookController::handleGetBookContent(const StringHttpRequest &req) {
  StringHttpResponse res;
  try {
    auto json = nlohmann::json::parse(req.getBodyString());
    std::string path = json.value("path", "");
    if (path.empty() || !std::filesystem::exists(path)) {
      nlohmann::json resp;
      resp["success"] = false;
      resp["error"] = "File not found";
      res.setJsonContent(resp.dump());
      res.setStatus(404);
      return res;
    }
    auto &contentService = BookContentService::getInstance();
    auto bookData = contentService.getContent(path);
    if (!bookData.has_value() || bookData->sections.empty()) {
      nlohmann::json resp;
      resp["success"] = false;
      resp["error"] = "Failed to parse book chapters";
      res.setJsonContent(resp.dump());
      res.setStatus(422);
      return res;
    }
    size_t totalSize = 0;
    for (const auto &section : bookData->sections)
      totalSize += section.html.size();
    std::string fullHtmlContent;
    fullHtmlContent.reserve(totalSize);
    for (const auto &section : bookData->sections)
      fullHtmlContent += section.html;
    nlohmann::json resp;
    resp["success"] = true;
    resp["content"] = std::move(fullHtmlContent);
    res.setJsonContent(resp.dump());
    res.setStatus(200);
  } catch (const std::exception &e) {
    nlohmann::json resp;
    resp["success"] = false;
    resp["error"] = e.what();
    res.setJsonContent(resp.dump());
    res.setStatus(500);
  }
  return res;
}

StringHttpResponse
BookController::handleSaveProgress(const StringHttpRequest &req) {
  StringHttpResponse res;
  try {
    auto json = nlohmann::json::parse(req.getBodyString());
    std::string path = json.value("path", "");
    int position = json.value("position", 0);
    if (path.empty()) {
      nlohmann::json resp;
      resp["success"] = false;
      resp["error"] = "Missing path";
      res.setJsonContent(resp.dump());
      res.setStatus(400);
      return res;
    }
    Bookmark bm;
    bm.bookPath = path;
    bm.position = static_cast<double>(position);
    bm.progressText = std::to_string(position);
    bookService->saveBookmark(bm);
    nlohmann::json resp;
    resp["success"] = true;
    res.setJsonContent(resp.dump());
    res.setStatus(200);
  } catch (const std::exception &e) {
    nlohmann::json resp;
    resp["success"] = false;
    resp["error"] = e.what();
    res.setJsonContent(resp.dump());
    res.setStatus(500);
  }
  return res;
}

StringHttpResponse
BookController::handleGetProgress(const StringHttpRequest &req) {
  StringHttpResponse res;
  try {
    std::string path = req.getQuery("path");
    if (path.empty()) {
      auto body = req.getBodyString();
      if (!body.empty()) {
        auto json = nlohmann::json::parse(body);
        path = json.value("path", "");
      }
    }
    if (path.empty()) {
      nlohmann::json resp;
      resp["success"] = false;
      resp["error"] = "Missing path";
      res.setJsonContent(resp.dump());
      res.setStatus(400);
      return res;
    }
    auto bms = bookService->getBookmarks(path);
    int position = 0;
    if (!bms.empty()) {
      position = static_cast<int>(bms.front().position);
    }
    nlohmann::json resp;
    resp["success"] = true;
    resp["position"] = position;
    res.setJsonContent(resp.dump());
    res.setStatus(200);
  } catch (const std::exception &e) {
    nlohmann::json resp;
    resp["success"] = false;
    resp["error"] = e.what();
    res.setJsonContent(resp.dump());
    res.setStatus(500);
  }
  return res;
}
