#pragma once

#include "../../models/MusicMetadata.h"
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

class AudioEmbeddingService {
public:
  static std::vector<float> computeMetadataEmbedding(
      const MusicMetadata &metadata,
      const std::string &ollamaUrl = "http://localhost:11434/api/embed",
      const std::string &model = "embeddinggemma-2:440m");
  static float cosineSimilarity(const std::vector<float> &a,
                                const std::vector<float> &b);
  static std::string findNextRecommendedTrack(
      const std::vector<float> &currentEmbedding,
      const std::vector<std::pair<std::string, std::vector<float>>>
          &allEmbeddings,
      const std::unordered_set<std::string> &excludePaths, int topK = 10);
  static std::vector<std::string> findRecommendedTracks(
      const std::vector<float> &currentEmbedding,
      const std::vector<std::pair<std::string, std::vector<float>>>
          &allEmbeddings,
      const std::unordered_set<std::string> &excludePaths, int count = 12,
      int poolMultiplier = 3);

private:
  static std::string buildTrackDescription(const MusicMetadata &metadata);
  static size_t writeCallback(void *contents, size_t size, size_t nmemb,
                              void *userp);
};
