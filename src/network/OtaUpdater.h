#pragma once

#include <string>

class OtaUpdater {
  // Beta channel: the newest owner test build published on the repository's "beta" branch (beta.txt + the .bin),
  // instead of the latest GitHub release.
  bool beta_ = false;
  int latestBuild_ = 0;
  bool updateAvailable = false;
  std::string latestVersion;
  std::string otaUrl;
  size_t otaSize = 0;
  size_t processedSize = 0;
  size_t totalSize = 0;

 public:
  using ProgressCallback = void (*)(void* ctx);

  enum OtaUpdaterError {
    OK = 0,
    NO_UPDATE,
    HTTP_ERROR,
    JSON_PARSE_ERROR,
    UPDATE_OLDER_ERROR,
    INTERNAL_UPDATE_ERROR,
    OOM_ERROR,
    WRONG_DEVICE_ERROR,
  };

  size_t getOtaSize() const { return otaSize; }

  size_t getProcessedSize() const { return processedSize; }

  size_t getTotalSize() const { return totalSize; }

  explicit OtaUpdater(bool beta = false) : beta_(beta) {}
  bool isBeta() const { return beta_; }
  bool isUpdateNewer() const;
  const std::string& getLatestVersion() const;
  OtaUpdaterError checkForUpdate();
  OtaUpdaterError checkForBetaUpdate();
  // Reads a channel manifest (beta.txt / stable.txt) from a branch served raw by GitHub.
  static OtaUpdaterError fetchManifest(const char* baseUrl, const char* file, int& build, std::string& version,
                                       long& size);
  // HTTP status of the last request (0 = no response: Wi-Fi, DNS, TLS).
  static int lastHttpStatus();
  OtaUpdaterError installUpdate(ProgressCallback onProgress = nullptr, void* ctx = nullptr);
};
