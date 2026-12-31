#include "storage_sd.hpp"

#include <string>

#include <SD.h>
#include <SPI.h>
#include <esp_log.h>

namespace photodrive::storage {
namespace {

constexpr const char *kTag = "storage_sd";

EntryInfo toEntryInfo(const FILINFO &fi) {
  EntryInfo info;
  info.name = fi.fname;
  info.size = static_cast<uint32_t>(fi.fsize);
  info.fat_date = fi.fdate;
  info.fat_time = fi.ftime;
  info.is_dir = (fi.fattrib & AM_DIR) != 0;
  return info;
}

FsStatus mapFresult(FRESULT fr) {
  switch (fr) {
    case FR_OK:
      return FsStatus::Ok;
    case FR_NO_FILE:
      return FsStatus::NotFound;
    case FR_EXIST:
      return FsStatus::Exists;
    case FR_NO_PATH:
      return FsStatus::NoPath;
    default:
      return FsStatus::IoError;
  }
}

// A restart in the middle of a write leaves the card waiting for the rest of a block (512 + 2 CRC bytes); until then
// it takes our commands as data. Send the rest (the card rejects it: wrong CRC), then the token that ends a write.
void finishInterruptedWrite() {
  pinMode(kSdCsPin, OUTPUT);
  SPI.beginTransaction(SPISettings(400'000, MSBFIRST, SPI_MODE0));
  digitalWrite(kSdCsPin, LOW);
  bool answered = false;  // a card that waits for nothing stays silent (0xFF)
  for (int i = 0; i < 515; ++i) {
    const uint8_t answer = SPI.transfer(0xFF);
    if (answer != 0xFF && !answered) ESP_LOGW(kTag, "Finished an interrupted write: 0x%02x after %d bytes", answer, i);
    answered |= answer != 0xFF;
  }
  SPI.transfer(0xFD);
  SPI.transfer(0xFF);
  digitalWrite(kSdCsPin, HIGH);
  SPI.endTransaction();
}

}  // namespace

FatFile::~FatFile() {
  if (open_) {
    f_close(&file_);
    open_ = false;
  }
}

bool FatFile::openRead(std::string_view fat_path) {
  close();
  const std::string path(fat_path);
  if (f_open(&file_, path.c_str(), FA_READ) != FR_OK) return false;
  open_ = true;
  return true;
}

bool FatFile::openWriteTruncate(std::string_view fat_path) {
  close();
  const std::string path(fat_path);
  if (f_open(&file_, path.c_str(), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
  open_ = true;
  return true;
}

bool FatFile::read(void *dst, std::size_t max_bytes, std::size_t &bytes_read) {
  if (!open_) return false;
  UINT n = 0;
  if (f_read(&file_, dst, static_cast<UINT>(max_bytes), &n) != FR_OK) return false;
  bytes_read = static_cast<std::size_t>(n);
  return true;
}

bool FatFile::writeAll(const void *src, std::size_t bytes) {
  if (!open_) return false;
  UINT bw = 0;
  return f_write(&file_, src, static_cast<UINT>(bytes), &bw) == FR_OK &&
         bw == static_cast<UINT>(bytes);
}

bool FatFile::close() {
  if (!open_) return true;
  const FRESULT fr = f_close(&file_);
  open_ = false;
  return fr == FR_OK;
}

bool SdStorage::mount() {
  SPI.begin(kSdSckPin, kSdMisoPin, kSdMosiPin, kSdCsPin);
  finishInterruptedWrite();
  mounted_ =
      SD.begin(kSdCsPin, SPI, kSdSpiFreqHz, kSdMountPath, kSdMaxOpenFiles, kSdFormatIfEmpty);
  if (!mounted_) {
    ESP_LOGE(kTag, "SD mount failed (CS=%d MOSI=%d SCK=%d MISO=%d)", kSdCsPin, kSdMosiPin,
             kSdSckPin, kSdMisoPin);
  } else {
    ESP_LOGI(kTag, "SD mounted at %s (SPI %lu Hz, format_if_empty=false)", kSdMountPath,
             static_cast<unsigned long>(kSdSpiFreqHz));
  }
  return mounted_;
}

bool SdStorage::stat(std::string_view fat_path, EntryInfo &out) const {
  if (fat_path == "0:/") {
    out = {};
    out.name = "/";
    out.is_dir = true;
    out.fat_date = (1U << 5) | 1U;  // 1980-01-01
    return true;
  }
  const std::string path(fat_path);
  FILINFO fi = {};
  if (f_stat(path.c_str(), &fi) != FR_OK) return false;
  out = toEntryInfo(fi);
  return true;
}

bool SdStorage::listDir(std::string_view fat_path, DirCallback cb, void *ctx) const {
  const std::string path(fat_path);
  FF_DIR dir = {};
  if (f_opendir(&dir, path.c_str()) != FR_OK) return false;
  FILINFO fi = {};
  while (f_readdir(&dir, &fi) == FR_OK && fi.fname[0] != '\0') {
    if (!cb(toEntryInfo(fi), ctx)) break;
  }
  f_closedir(&dir);
  return true;
}

FsStatus SdStorage::mkdir(std::string_view fat_path) const {
  const std::string path(fat_path);
  return mapFresult(f_mkdir(path.c_str()));
}

FsStatus SdStorage::rename(std::string_view from_fat_path, std::string_view to_fat_path) const {
  const std::string from(from_fat_path);
  const std::string to(to_fat_path);
  return mapFresult(f_rename(from.c_str(), to.c_str()));
}

bool SdStorage::removeTree(std::string_view fat_path) const {
  const std::string path(fat_path);
  FILINFO fi = {};
  if (f_stat(path.c_str(), &fi) != FR_OK) return false;
  // Re-open directory after each child removal: FatFs forbids mutating an open directory.
  while ((fi.fattrib & AM_DIR) != 0) {
    FF_DIR dir = {};
    FILINFO child = {};
    if (f_opendir(&dir, path.c_str()) != FR_OK) return false;
    const FRESULT fr = f_readdir(&dir, &child);
    f_closedir(&dir);
    if (fr != FR_OK) return false;
    if (child.fname[0] == '\0') break;
    if (!removeTree(path + "/" + child.fname)) return false;
  }
  return f_unlink(path.c_str()) == FR_OK;
}

bool SdStorage::unlink(std::string_view fat_path) const {
  const std::string path(fat_path);
  return f_unlink(path.c_str()) == FR_OK;
}

}  // namespace photodrive::storage
