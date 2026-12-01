#include "BookService.h"
#include "Fb2MetadataExtractor.h"
#include <filesystem>

BookService::BookService(std::shared_ptr<BookDatabase> db)
    : db(std::move(db)) {}

bool BookService::addBookFromFile(const std::string &filePath) {
  if (!std::filesystem::exists(filePath))
    return false;
  if (db->bookExists(filePath))
    return true;
  Book book;
  if (Fb2MetadataExtractor::extractFull(filePath, book)) {
    auto &tocService = BookTocService::getInstance();
    auto toc = tocService.extractTocFromFile(filePath);
    if (!toc.empty()) {
      book.tocJson = tocService.serializeToc(toc);
    }
    return db->addBook(book);
  }
  return false;
}

bool BookService::removeBook(const std::string &filePath) {
  return db->removeBook(filePath);
}

std::vector<Book> BookService::getAllBooks() {
  if (!db) {
    return {};
  }
  return db->getAllBooks();
}

std::vector<char> BookService::getBookCover(const std::string &filePath) {
  return db->getBookCover(filePath);
}

std::vector<TocItem> BookService::getBookToc(const std::string &filePath) {
  auto &tocService = BookTocService::getInstance();
  std::string cachedJson = db->getBookToc(filePath);
  if (!cachedJson.empty()) {
    return tocService.deserializeToc(cachedJson);
  }
  if (!std::filesystem::exists(filePath)) {
    return {};
  }
  auto toc = tocService.extractTocFromFile(filePath);
  if (!toc.empty() && db->bookExists(filePath)) {
    db->saveBookToc(filePath, tocService.serializeToc(toc));
  }
  return toc;
}

bool BookService::refreshBookToc(const std::string &filePath) {
  if (!std::filesystem::exists(filePath)) {
    return false;
  }
  auto &tocService = BookTocService::getInstance();
  auto toc = tocService.extractTocFromFile(filePath);
  return db->saveBookToc(filePath, tocService.serializeToc(toc));
}

bool BookService::saveBookmark(const Bookmark &bookmark) {
  return db->saveBookmark(bookmark);
}

std::vector<Bookmark> BookService::getBookmarks(const std::string &bookPath) {
  return db->getBookmarks(bookPath);
}

bool BookService::removeBookmark(int id) { return db->removeBookmark(id); }

bool BookService::hasBookCover(const std::string &filePath) {
  return db->hasBookCover(filePath);
}
