#include "AudioEmbeddingService.h"
#include <algorithm>
#include <cmath>
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <random>

size_t AudioEmbeddingService::writeCallback(void *contents, size_t size,
                                            size_t nmemb, void *userp) {
  size_t totalSize = size * nmemb;
  auto *response = static_cast<std::string *>(userp);
  response->append(static_cast<char *>(contents), totalSize);
  return totalSize;
}

std::string
AudioEmbeddingService::buildTrackDescription(const MusicMetadata &metadata) {
  std::string desc;
  if (!metadata.artist.empty() && metadata.artist != "Unknown") {
    desc += "Artist: " + metadata.artist + ". ";
  }
  if (!metadata.title.empty() && metadata.title != "Unknown") {
    desc += "Track: " + metadata.title + ". ";
  }
  if (!metadata.album.empty() && metadata.album != "Unknown") {
    desc += "Album: " + metadata.album + ". ";
  }
  if (!metadata.genre.empty() && metadata.genre != "Unknown") {
    desc += "Genre: " + metadata.genre + ". ";
  }
  if (metadata.year > 0) {
    desc += "Year: " + std::to_string(metadata.year) + ".";
  }
  if (desc.empty()) {
    desc = metadata.filePath;
  }
  return desc;
}

std::vector<float>
AudioEmbeddingService::computeMetadataEmbedding(const MusicMetadata &metadata,
                                                const std::string &ollamaUrl,
                                                const std::string &model) {
  std::string description = buildTrackDescription(metadata);
  if (description.empty()) {
    return {};
  }
  nlohmann::json payload;
  payload["model"] = model;
  payload["input"] = description;
  std::string body = payload.dump();
  CURL *curl = curl_easy_init();
  if (!curl) {
    return {};
  }
  std::string responseString;
  struct curl_slist *headers = nullptr;
  headers = curl_slist_append(headers, "Content-Type: application/json");
  curl_easy_setopt(curl, CURLOPT_URL, ollamaUrl.c_str());
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
  curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &responseString);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
  CURLcode res = curl_easy_perform(curl);
  curl_slist_free_all(headers);
  curl_easy_cleanup(curl);
  if (res != CURLE_OK || responseString.empty()) {
    return {};
  }
  try {
    auto json = nlohmann::json::parse(responseString);
    if (json.contains("embeddings") && json["embeddings"].is_array() &&
        !json["embeddings"].empty()) {
      return json["embeddings"][0].get<std::vector<float>>();
    }
  } catch (...) {
  }
  return {};
}

float AudioEmbeddingService::cosineSimilarity(const std::vector<float> &a,
                                              const std::vector<float> &b) {
  if (a.empty() || a.size() != b.size()) {
    return -1.0f;
  }
  float dot = 0.0f;
  float normA = 0.0f;
  float normB = 0.0f;
  for (size_t i = 0; i < a.size(); ++i) {
    dot += a[i] * b[i];
    normA += a[i] * a[i];
    normB += b[i] * b[i];
  }
  if (normA <= 0.0f || normB <= 0.0f) {
    return -1.0f;
  }
  return dot / (std::sqrt(normA) * std::sqrt(normB));
}

std::string AudioEmbeddingService::findNextRecommendedTrack(
    const std::vector<float> &currentEmbedding,
    const std::vector<std::pair<std::string, std::vector<float>>>
        &allEmbeddings,
    const std::unordered_set<std::string> &excludePaths, int topK) {
  if (currentEmbedding.empty() || allEmbeddings.empty()) {
    return "";
  }
  std::vector<std::pair<float, std::string>> scored;
  scored.reserve(allEmbeddings.size());
  for (const auto &[path, vec] : allEmbeddings) {
    if (excludePaths.contains(path)) {
      continue;
    }
    float sim = cosineSimilarity(currentEmbedding, vec);
    if (sim > -0.9f) {
      scored.emplace_back(sim, path);
    }
  }
  if (scored.empty()) {
    return "";
  }
  std::sort(scored.begin(), scored.end(), [](const auto &lhs, const auto &rhs) {
    return lhs.first > rhs.first;
  });
  int limit = std::min(topK, static_cast<int>(scored.size()));
  static std::random_device rd;
  static std::mt19937 gen(rd());
  std::uniform_int_distribution<int> dist(0, limit - 1);
  return scored[dist(gen)].second;
}

std::vector<std::string> AudioEmbeddingService::findRecommendedTracks(
    const std::vector<float> &currentEmbedding,
    const std::vector<std::pair<std::string, std::vector<float>>>
        &allEmbeddings,
    const std::unordered_set<std::string> &excludePaths, int count,
    int poolMultiplier) {
  std::vector<std::string> result;
  if (currentEmbedding.empty() || allEmbeddings.empty() || count <= 0) {
    return result;
  }
  std::vector<std::pair<float, std::string>> scored;
  scored.reserve(allEmbeddings.size());
  for (const auto &[path, vec] : allEmbeddings) {
    if (excludePaths.contains(path)) {
      continue;
    }
    float sim = cosineSimilarity(currentEmbedding, vec);
    if (sim > -0.9f) {
      scored.emplace_back(sim, path);
    }
  }
  if (scored.empty()) {
    return result;
  }
  std::sort(scored.begin(), scored.end(), [](const auto &lhs, const auto &rhs) {
    return lhs.first > rhs.first;
  });
  int poolSize =
      std::min(static_cast<int>(scored.size()), count * poolMultiplier);
  std::vector<std::string> pool;
  pool.reserve(poolSize);
  for (int i = 0; i < poolSize; ++i) {
    pool.push_back(scored[i].second);
  }
  static std::random_device rd;
  static std::mt19937 gen(rd());
  std::shuffle(pool.begin(), pool.end(), gen);
  int take = std::min(count, static_cast<int>(pool.size()));
  result.assign(pool.begin(), pool.begin() + take);
  return result;
}
