#pragma once

#include <string>
#include <vector>

// A dictionary entry reduced to what the definition screen shows: the
// pronunciation, and for each part of speech its numbered senses with one
// example each. Built from Wiktionary-style StarDict HTML (an <h4> part of
// speech followed by an <ol> of senses); other HTML yields no sections.
namespace wiktionary {

struct Sense {
  std::string text;
  std::string example;
};

struct Section {
  std::string partOfSpeech;
  std::vector<Sense> senses;
};

struct Entry {
  std::string pronunciation;  // first IPA transcription, e.g. "/laɪt/"
  std::vector<Section> sections;
};

constexpr size_t MAX_SECTIONS = 8;
constexpr size_t MAX_SENSES_PER_SECTION = 6;

// True when at least one part of speech with senses was found.
bool parse(const std::string& html, Entry& out);

}  // namespace wiktionary
