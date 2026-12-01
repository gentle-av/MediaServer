#pragma once

#include <string>
#include <vector>

struct TocItem {
  int index = 0;
  int depth = 0;
  std::string title;
  size_t charOffset = 0;
};

class BookTocService {
public:
  static BookTocService &getInstance();
  std::vector<TocItem> extractTocFromFile(const std::string &filePath) const;
  std::string serializeToc(const std::vector<TocItem> &toc) const;
  std::vector<TocItem> deserializeToc(const std::string &jsonStr) const;

private:
  BookTocService() = default;
  ~BookTocService() = default;
  BookTocService(const BookTocService &) = delete;
  BookTocService &operator=(const BookTocService &) = delete;
};
