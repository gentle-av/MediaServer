#pragma once

#include "../../services/books/BookService.h"
#include <html-server/app/App.h>
#include <html-server/controllers/RestController.h>
#include <html-server/templates/HttpResponse.h>
#include <memory>
#include <nlohmann/json.hpp>

class BookTocController : public RestController<App> {
public:
  BookTocController(App &app, std::shared_ptr<BookService> service);
  ~BookTocController() override = default;

protected:
  void register_all_routes() override;

private:
  std::shared_ptr<BookService> bookService;
  StringHttpResponse handleGetBookToc(const StringHttpRequest &req);
  StringHttpResponse handleRefreshBookToc(const StringHttpRequest &req);
};
