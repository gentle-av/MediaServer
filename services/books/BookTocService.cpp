#include "BookTocService.h"
#include "BookContentService.h"
#include <nlohmann/json.hpp>

BookTocService &BookTocService::getInstance() {
  static BookTocService instance;
  return instance;
}

std::vector<TocItem>
BookTocService::extractTocFromFile(const std::string &filePath) const {
  std::vector<TocItem> result;
  auto content = BookContentService::getInstance().getContent(filePath);
  if (!content.has_value()) {
    return result;
  }
  result.reserve(content->sections.size());
  for (const auto &sec : content->sections) {
    if (sec.title.empty()) {
      continue;
    }
    TocItem item;
    item.index = sec.index;
    item.depth = sec.depth;
    item.title = sec.title;
    item.charOffset = sec.charOffset;
    result.push_back(std::move(item));
  }
  return result;
}

std::string
BookTocService::serializeToc(const std::vector<TocItem> &toc) const {
  nlohmann::json arr = nlohmann::json::array();
  for (const auto &item : toc) {
    nlohmann::json j;
    j["index"] = item.index;
    j["depth"] = item.depth;
    j["title"] = item.title;
    j["charOffset"] = item.charOffset;
    arr.push_back(std::move(j));
  }
  return arr.dump();
}

std::vector<TocItem>
BookTocService::deserializeToc(const std::string &jsonStr) const {
  std::vector<TocItem> result;
  if (jsonStr.empty()) {
    return result;
  }
  try {
    auto arr = nlohmann::json::parse(jsonStr);
    if (!arr.is_array()) {
      return result;
    }
    result.reserve(arr.size());
    for (const auto &j : arr) {
      TocItem item;
      item.index = j.value("index", 0);
      item.depth = j.value("depth", 0);
      item.title = j.value("title", "");
      item.charOffset = j.value("charOffset", static_cast<size_t>(0));
      result.push_back(std::move(item));
    }
  } catch (...) {
  }
  return result;
}
