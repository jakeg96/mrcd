#include "WiktionaryEntry.h"

#include <strings.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace wiktionary {
namespace {

constexpr size_t MAX_TEXT = 360;
constexpr size_t MAX_EXAMPLE = 160;

bool classHas(const std::string& attrs, const char* name) {
  const size_t at = attrs.find("class=\"");
  if (at == std::string::npos) return false;
  const size_t end = attrs.find('"', at + 7);
  const std::string classes = attrs.substr(at + 7, end == std::string::npos ? std::string::npos : end - at - 7);
  return classes.find(name) != std::string::npos;
}

void appendUtf8(std::string& out, const unsigned long cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

// Appends text with entities decoded and whitespace collapsed, up to limit bytes.
void appendText(std::string& out, const char* text, const size_t length, const size_t limit) {
  for (size_t i = 0; i < length && out.size() < limit; ++i) {
    char c = text[i];
    if (c == '&') {
      const char* semi = static_cast<const char*>(memchr(text + i, ';', std::min<size_t>(10, length - i)));
      if (semi) {
        const std::string name(text + i + 1, semi);
        unsigned long cp = 0;
        if (name == "amp")
          cp = '&';
        else if (name == "lt")
          cp = '<';
        else if (name == "gt")
          cp = '>';
        else if (name == "quot")
          cp = '"';
        else if (name == "apos")
          cp = '\'';
        else if (name == "nbsp")
          cp = ' ';
        else if (!name.empty() && name[0] == '#')
          cp = name.size() > 1 && (name[1] == 'x' || name[1] == 'X') ? strtoul(name.c_str() + 2, nullptr, 16)
                                                                     : strtoul(name.c_str() + 1, nullptr, 10);
        if (cp != 0) {
          if (cp == ' ' && (out.empty() || out.back() == ' ')) {
          } else {
            appendUtf8(out, cp);
          }
          i = static_cast<size_t>(semi - text);
          continue;
        }
      }
    }
    if (isspace(static_cast<unsigned char>(c))) {
      if (!out.empty() && out.back() != ' ') out += ' ';
      continue;
    }
    out += c;
  }
}

void trim(std::string& s) {
  while (!s.empty() && (s.back() == ' ' || s.back() == ':')) s.pop_back();
  size_t start = 0;
  while (start < s.size() && s[start] == ' ') ++start;
  s.erase(0, start);
}

}  // namespace

bool parse(const std::string& html, Entry& out) {
  out = Entry{};
  // Fixed capacities: the section/sense pointers below must never move.
  out.sections.reserve(MAX_SECTIONS);
  const char* p = html.c_str();
  const char* const end = p + html.size();

  int olDepth = 0, ulDepth = 0, dlDepth = 0;
  // Per open <span>/<i>: whether it starts a skipped, IPA or example run.
  std::vector<uint8_t> spanKinds;  // 0 plain, 1 skip, 2 IPA
  std::vector<uint8_t> iKinds;     // 0 plain, 1 example
  int skipSpans = 0;
  bool inIpa = false, inExample = false, inHeading = false, inStyle = false;
  bool takeIpa = false;
  bool exampleDone = false;  // the current sense already has its one example
  std::string heading;
  Section* pending = nullptr;  // part of speech awaiting its <ol>
  Section* current = nullptr;  // section receiving senses
  Sense* sense = nullptr;

  while (p < end) {
    if (*p != '<') {
      const char* next = static_cast<const char*>(memchr(p, '<', end - p));
      if (!next) next = end;
      const size_t n = static_cast<size_t>(next - p);
      if (inStyle) {
      } else if (inHeading) {
        appendText(heading, p, n, 64);
      } else if (inIpa && takeIpa) {
        appendText(out.pronunciation, p, n, 64);
      } else if (inExample && sense && !exampleDone) {
        appendText(sense->example, p, n, MAX_EXAMPLE);
      } else if (sense && olDepth == 1 && ulDepth == 0 && dlDepth == 0 && skipSpans == 0) {
        appendText(sense->text, p, n, MAX_TEXT);
      }
      p = next;
      continue;
    }

    const char* close = static_cast<const char*>(memchr(p, '>', end - p));
    if (!close) break;
    const bool closing = p[1] == '/';
    const char* nameStart = p + (closing ? 2 : 1);
    const char* nameEnd = nameStart;
    while (nameEnd < close && isalnum(static_cast<unsigned char>(*nameEnd))) ++nameEnd;
    const std::string tag(nameStart, nameEnd);
    const std::string attrs(nameEnd, close);
    p = close + 1;

    if (tag == "style") {
      inStyle = !closing;
    } else if (tag == "h4") {
      if (!closing) {
        inHeading = true;
        heading.clear();
      } else {
        inHeading = false;
        trim(heading);
        pending = nullptr;
        current = nullptr;
        sense = nullptr;
        if (!heading.empty() && olDepth == 0) {
          // Repeated parts of speech (one per etymology) share a section.
          for (auto& section : out.sections) {
            if (strcasecmp(section.partOfSpeech.c_str(), heading.c_str()) == 0) pending = &section;
          }
          if (!pending && out.sections.size() < MAX_SECTIONS) {
            out.sections.push_back(Section{heading, {}});
            out.sections.back().senses.reserve(MAX_SENSES_PER_SECTION);
            pending = &out.sections.back();
          }
        }
      }
    } else if (tag == "ol") {
      if (!closing) {
        if (olDepth == 0 && ulDepth == 0) current = pending;
        ++olDepth;
      } else if (olDepth > 0) {
        if (--olDepth == 0) {
          current = nullptr;
          pending = nullptr;
          sense = nullptr;
        }
      }
    } else if (tag == "ul") {
      ulDepth += closing ? -1 : 1;
      if (ulDepth < 0) ulDepth = 0;
    } else if (tag == "dl") {
      dlDepth += closing ? -1 : 1;
      if (dlDepth < 0) dlDepth = 0;
    } else if (tag == "li") {
      if (!closing && current && olDepth == 1 && ulDepth == 0 && dlDepth == 0) {
        if (current->senses.size() < MAX_SENSES_PER_SECTION) {
          current->senses.push_back(Sense{});
          sense = &current->senses.back();
          exampleDone = false;
        } else {
          sense = nullptr;
        }
      } else if (closing && olDepth == 1 && ulDepth == 0 && dlDepth == 0) {
        sense = nullptr;
      }
    } else if (tag == "span") {
      if (!closing) {
        uint8_t kind = 0;
        if (classHas(attrs, "usage-label") || classHas(attrs, "nyms") || classHas(attrs, "ib-")) kind = 1;
        if (classHas(attrs, "IPA")) kind = 2;
        spanKinds.push_back(kind);
        if (kind == 1) ++skipSpans;
        if (kind == 2) {
          inIpa = true;
          takeIpa = out.pronunciation.empty();
        }
      } else if (!spanKinds.empty()) {
        const uint8_t kind = spanKinds.back();
        spanKinds.pop_back();
        if (kind == 1 && skipSpans > 0) --skipSpans;
        if (kind == 2) inIpa = false;
      }
    } else if (tag == "i") {
      if (!closing) {
        const uint8_t kind = classHas(attrs, "e-example") ? 1 : 0;
        iKinds.push_back(kind);
        if (kind == 1) inExample = true;
      } else if (!iKinds.empty()) {
        if (iKinds.back() == 1) {
          inExample = false;
          if (sense && !sense->example.empty()) exampleDone = true;
        }
        iKinds.pop_back();
      }
    }
  }

  // Drop headings that never got senses (Etymology, Synonyms, ...), tidy text.
  std::vector<Section> kept;
  for (auto& section : out.sections) {
    std::vector<Sense> senses;
    for (auto& s : section.senses) {
      trim(s.text);
      trim(s.example);
      if (!s.text.empty()) senses.push_back(std::move(s));
    }
    if (!senses.empty()) kept.push_back(Section{std::move(section.partOfSpeech), std::move(senses)});
  }
  // Proper nouns (names, places) go last, after the common senses.
  std::stable_partition(kept.begin(), kept.end(), [](const Section& section) {
    return strcasecmp(section.partOfSpeech.c_str(), "Proper noun") != 0;
  });
  out.sections = std::move(kept);
  trim(out.pronunciation);
  return !out.sections.empty();
}

}  // namespace wiktionary
