#include "LookupHistory.h"

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>

namespace lookup_history {
namespace {

// Rewrite the file once it grows past this, keeping only the recent words.
constexpr size_t COMPACT_BYTES = 4096;

std::string readAll() {
  std::string data;
  HalFile file;
  if (!Storage.openFileForRead("DICT", FILE_PATH, file)) return data;
  const size_t size = std::min<size_t>(file.fileSize(), 2 * COMPACT_BYTES);
  data.resize(size);
  const int got = file.read(data.data(), size);
  data.resize(got > 0 ? static_cast<size_t>(got) : 0);
  file.close();
  return data;
}

}  // namespace

std::vector<std::string> load() {
  const std::string data = readAll();
  std::vector<std::string> words;
  size_t end = data.size();
  while (end > 0 && words.size() < MAX_WORDS) {
    const size_t nl = data.rfind('\n', end - 1);
    const size_t start = nl == std::string::npos ? 0 : nl + 1;
    std::string word = data.substr(start, end - start);
    if (!word.empty() && std::find(words.begin(), words.end(), word) == words.end()) {
      words.push_back(std::move(word));
    }
    if (nl == std::string::npos) break;
    end = nl;
  }
  return words;
}

void add(const std::string& word) {
  if (word.empty() || word.size() > 64 || word.find('\n') != std::string::npos) return;
  Storage.mkdir("/.crosspoint");
  HalFile file = Storage.open(FILE_PATH, O_RDWR | O_CREAT | O_AT_END);
  if (!file) {
    LOG_ERR("DICT", "Cannot open lookup history");
    return;
  }
  const bool compact = file.fileSize() > COMPACT_BYTES;
  file.write(word.data(), word.size());
  file.write(static_cast<uint8_t>('\n'));
  file.close();
  if (!compact) return;

  // Keep the newest words, oldest first, so appends stay in order.
  std::vector<std::string> recent = load();
  file = Storage.open(FILE_PATH, O_WRITE | O_CREAT | O_TRUNC);
  if (!file) return;
  for (auto it = recent.rbegin(); it != recent.rend(); ++it) {
    file.write(it->data(), it->size());
    file.write(static_cast<uint8_t>('\n'));
  }
  file.close();
}

}  // namespace lookup_history
