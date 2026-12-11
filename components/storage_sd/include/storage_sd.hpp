#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <ff.h>

namespace photodrive::storage {

// Edgehax S3-PRO / ESP32-S3-WROOM-1 N16R8 onboard microSD (SPI)
inline constexpr int kSdCsPin = 10;
inline constexpr int kSdMosiPin = 11;
inline constexpr int kSdSckPin = 12;
inline constexpr int kSdMisoPin = 13;
inline constexpr uint32_t kSdSpiFreqHz = 20'000'000;
inline constexpr const char *kSdMountPath = "/sd";
inline constexpr uint8_t kSdMaxOpenFiles = 5;
// Rule: firmware must never format the user's SD card automatically.
inline constexpr bool kSdFormatIfEmpty = false;

struct EntryInfo {
  std::string name;
  uint32_t size = 0;
  uint16_t fat_date = 0;
  uint16_t fat_time = 0;
  bool is_dir = false;
};

enum class FsStatus {
  Ok,
  NotFound,
  Exists,
  NoPath,
  IoError,
};

/// RAII wrapper around FatFs FIL ensuring files are never leaked open.
class FatFile {
 public:
  FatFile() = default;
  ~FatFile();

  FatFile(const FatFile &) = delete;
  FatFile &operator=(const FatFile &) = delete;

  bool openRead(std::string_view fat_path);
  bool openWriteTruncate(std::string_view fat_path);
  bool read(void *dst, std::size_t max_bytes, std::size_t &bytes_read);
  bool writeAll(const void *src, std::size_t bytes);
  bool close();

 private:
  FIL file_ = {};
  bool open_ = false;
};

/// Manages the SPI microSD card and FatFs operations on drive "0:".
class SdStorage {
 public:
  using DirCallback = bool (*)(const EntryInfo &entry, void *ctx);

  /// Mount the microSD card without ever formatting it.
  bool mount();
  bool isMounted() const { return mounted_; }

  /// Stat a FatFs path ("0:/..." including "0:/").
  bool stat(std::string_view fat_path, EntryInfo &out) const;

  /// Iterate directory entries under `fat_path`. Stops early if `cb` returns false.
  bool listDir(std::string_view fat_path, DirCallback cb, void *ctx) const;

  FsStatus mkdir(std::string_view fat_path) const;
  FsStatus rename(std::string_view from_fat_path, std::string_view to_fat_path) const;
  bool removeTree(std::string_view fat_path) const;
  bool unlink(std::string_view fat_path) const;

 private:
  bool mounted_ = false;
};

}  // namespace photodrive::storage
