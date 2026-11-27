#pragma once

#include <string>
#include <vector>

// Words looked up in the dictionary, from books and from search, newest last
// in a small text file (one word per line).
namespace lookup_history {

constexpr const char* FILE_PATH = "/.crosspoint/lookups.txt";
constexpr size_t MAX_WORDS = 50;

void add(const std::string& word);
// Most recent first, without duplicates, at most MAX_WORDS.
std::vector<std::string> load();

}  // namespace lookup_history
