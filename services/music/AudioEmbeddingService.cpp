#include "AudioEmbeddingService.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <random>
#include <sys/wait.h>
#include <unistd.h>

size_t AudioEmbeddingService::writeCallback(void *contents, size_t size,
                                            size_t nmemb, void *userp) {
  size_t totalSize = size * nmemb;
  auto *response = static_cast<std::string *>(userp);
  response->append(static_cast<char *>(contents), totalSize);
  return totalSize;
}

std::vector<unsigned char>
AudioEmbeddingService::extractWavSnippet(const std::string &path) {
  std::vector<unsigned char> buffer;
  int pipefd[2];
  if (pipe(pipefd) == -1) {
    return buffer;
  }
  pid_t pid = fork();
  if (pid == -1) {
    close(pipefd[0]);
    close(pipefd[1]);
    return buffer;
  }
  if (pid == 0) {
    close(pipefd[0]);
    dup2(pipefd[1], STDOUT_FILENO);
    close(pipefd[1]);
    execlp("ffmpeg", "ffmpeg", "-v", "quiet", "-ss", "30", "-i", path.c_str(),
           "-t", "15", "-ar", "16000", "-ac", "1", "-f", "wav", "-", nullptr);
    _exit(127);
  }
  close(pipefd[1]);
  unsigned char chunk[4096];
  ssize_t bytesRead = 0;
  while ((bytesRead = read(pipefd[0], chunk, sizeof(chunk))) > 0) {
    buffer.insert(buffer.end(), chunk, chunk + bytesRead);
  }
  close(pipefd[0]);
  int status = 0;
  waitpid(pid, &status, 0);
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    buffer.clear();
  }
  return buffer;
}

std::string
AudioEmbeddingService::encodeBase64(const std::vector<unsigned char> &data) {
  static const char table[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve(((data.size() + 2) / 3) * 4);
  size_t i = 0;
  while (i + 2 < data.size()) {
    unsigned int val = (data[i] << 16) | (data[i + 1] << 8) | data[i + 2];
    out.push_back(table[(val >> 18) & 0x3F]);
    out.push_back(table[(val >> 12) & 0x3F]);
    out.push_back(table[(val >> 6) & 0x3F]);
    out.push_back(table[val & 0x3F]);
    i += 3;
  }
  if (i < data.size()) {
    unsigned int val = data[i] << 16;
    if (i + 1 < data.size()) {
      val |= data[i + 1] << 8;
    }
    out.push_back(table[(val >> 18) & 0x3F]);
    out.push_back(table[(val >> 12) & 0x3F]);
    out.push_back((i + 1 < data.size()) ? table[(val >> 6) & 0x3F] : '=');
    out.push_back('=');
  }
  return out;
}

std::vector<float>
AudioEmbeddingService::computeAudioEmbedding(const std::string &filePath,
                                             const std::string &ollamaUrl,
                                             const std::string &model) {
  auto wavBytes = extractWavSnippet(filePath);
  if (wavBytes.empty()) {
    return {};
  }
  std::string b64 = encodeBase64(wavBytes);
  nlohmann::json payload;
  payload["model"] = model;
  payload["input"] = "";
  payload["audio"] = nlohmann::json::array({b64});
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
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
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
