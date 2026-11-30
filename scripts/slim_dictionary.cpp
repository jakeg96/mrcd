// Rewrites a Wiktionary StarDict dictionary so each entry holds only what
// MRCD's definition screen shows: the pronunciation, and per part of speech
// up to six senses with one example each. Everything the on-device parser
// (src/util/WiktionaryEntry.cpp) throws away is dropped.
//
// The firmware's own parser decides what is kept, and every rewritten entry
// is parsed again and compared with the original's result; on any difference
// (or an entry the parser does not recognise) the original HTML is kept.
//
// Build:  g++ -O2 -std=c++20 -Isrc scripts/slim_dictionary.cpp -o slim_dictionary
// Usage:  slim_dictionary <in.dict> <in.idx> <out.dict> <out.idx>
// The .dict files are uncompressed; dictzip the output afterwards. The word
// list and its order are unchanged, so the .syn and .ifo stay valid.

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "util/WiktionaryEntry.cpp"

namespace {

bool readFile(const char* path, std::string& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

uint32_t readBe32(const unsigned char* p) {
  return (uint32_t{p[0]} << 24) | (uint32_t{p[1]} << 16) | (uint32_t{p[2]} << 8) | uint32_t{p[3]};
}

void writeBe32(std::string& out, const uint32_t v) {
  out += static_cast<char>(v >> 24);
  out += static_cast<char>(v >> 16);
  out += static_cast<char>(v >> 8);
  out += static_cast<char>(v);
}

// Text as the parser decodes it again: only '&' and '<' need escaping.
void appendEscaped(std::string& out, const std::string& text) {
  for (const char c : text) {
    if (c == '&') {
      out += "&amp;";
    } else if (c == '<') {
      out += "&lt;";
    } else {
      out += c;
    }
  }
}

std::string serialize(const wiktionary::Entry& entry) {
  std::string html;
  if (!entry.pronunciation.empty()) {
    html += "<span class=\"IPA\">";
    appendEscaped(html, entry.pronunciation);
    html += "</span>";
  }
  for (const auto& section : entry.sections) {
    html += "<h4>";
    appendEscaped(html, section.partOfSpeech);
    html += "</h4><ol>";
    for (const auto& sense : section.senses) {
      html += "<li>";
      appendEscaped(html, sense.text);
      if (!sense.example.empty()) {
        html += "<i class=\"e-example\">";
        appendEscaped(html, sense.example);
        html += "</i>";
      }
      html += "</li>";
    }
    html += "</ol>";
  }
  return html;
}

bool sameEntry(const wiktionary::Entry& a, const wiktionary::Entry& b) {
  if (a.pronunciation != b.pronunciation || a.sections.size() != b.sections.size()) return false;
  for (size_t i = 0; i < a.sections.size(); ++i) {
    const auto& x = a.sections[i];
    const auto& y = b.sections[i];
    if (x.partOfSpeech != y.partOfSpeech || x.senses.size() != y.senses.size()) return false;
    for (size_t j = 0; j < x.senses.size(); ++j) {
      if (x.senses[j].text != y.senses[j].text || x.senses[j].example != y.senses[j].example) return false;
    }
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 5) {
    fprintf(stderr, "usage: %s <in.dict> <in.idx> <out.dict> <out.idx>\n", argv[0]);
    return 2;
  }
  std::string dict;
  std::string idx;
  if (!readFile(argv[1], dict) || !readFile(argv[2], idx)) {
    fprintf(stderr, "cannot read input\n");
    return 1;
  }

  std::ofstream outDict(argv[3], std::ios::binary);
  std::string outIdx;
  outIdx.reserve(idx.size());
  uint64_t written = 0;
  size_t entries = 0;
  size_t slimmed = 0;
  size_t kept = 0;
  size_t mismatched = 0;

  const auto* p = reinterpret_cast<const unsigned char*>(idx.data());
  const auto* const end = p + idx.size();
  while (p < end) {
    const auto* nul = static_cast<const unsigned char*>(memchr(p, '\0', end - p));
    if (!nul || end - nul < 9) {
      fprintf(stderr, "truncated .idx at entry %zu\n", entries);
      return 1;
    }
    const uint32_t offset = readBe32(nul + 1);
    const uint32_t size = readBe32(nul + 5);
    if (uint64_t{offset} + size > dict.size()) {
      fprintf(stderr, "entry %zu points past the end of the .dict\n", entries);
      return 1;
    }
    const std::string original(dict.data() + offset, size);

    std::string body = original;
    wiktionary::Entry entry;
    if (wiktionary::parse(original, entry)) {
      const std::string slim = serialize(entry);
      wiktionary::Entry check;
      if (wiktionary::parse(slim, check) && sameEntry(entry, check)) {
        if (slim.size() < original.size()) body = slim;
        ++slimmed;
      } else {
        ++mismatched;
      }
    } else {
      ++kept;
    }

    if (written + body.size() > UINT32_MAX) {
      fprintf(stderr, "output .dict passes 4 GB; 32-bit offsets cannot address it\n");
      return 1;
    }
    outIdx.append(reinterpret_cast<const char*>(p), static_cast<size_t>(nul + 1 - p));  // word + NUL
    writeBe32(outIdx, static_cast<uint32_t>(written));
    writeBe32(outIdx, static_cast<uint32_t>(body.size()));
    outDict.write(body.data(), static_cast<std::streamsize>(body.size()));
    written += body.size();
    ++entries;
    p = nul + 9;
  }

  std::ofstream(argv[4], std::ios::binary).write(outIdx.data(), static_cast<std::streamsize>(outIdx.size()));
  if (!outDict) {
    fprintf(stderr, "write failed\n");
    return 1;
  }
  printf("%zu entries: %zu slimmed, %zu kept as-is (not Wiktionary-style), %zu kept (re-parse differed)\n", entries,
         slimmed, kept, mismatched);
  printf(".dict: %zu -> %llu bytes\n", dict.size(), static_cast<unsigned long long>(written));
  return 0;
}
