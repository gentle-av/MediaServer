#pragma once

#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

class AudioEmbeddingService {
public:
  static std::vector<float> computeAudioEmbedding(
      const std::string &filePath,
      const std::string &ollamaUrl = "http://localhost:11434/api/embed",
      const std::string &model = "embeddinggemma-2:440m");
  static float cosineSimilarity(const std::vector<float> &a,
                                const std::vector<float> &b);
  static std::string findNextRecommendedTrack(
      const std::vector<float> &currentEmbedding,
      const std::vector<std::pair<std::string, std::vector<float>>>
          &allEmbeddings,
      const std::unordered_set<std::string> &excludePaths, int topK = 10);

private:
  static std::vector<unsigned char> extractWavSnippet(const std::string &path);
  static std::string encodeBase64(const std::vector<unsigned char> &data);
  static size_t writeCallback(void *contents, size_t size, size_t nmemb,
                              void *userp);
};
