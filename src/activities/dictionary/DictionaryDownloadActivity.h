#pragma once

#include <cstddef>

#include "activities/Activity.h"

#ifndef MRCD_DICTIONARY_URL
// StarDict files published by .github/workflows/dictionary.yml as assets of
// the "dictionary-v1" release on the MRCD repository.
#define MRCD_DICTIONARY_URL "https://github.com/jakeg96/mrcd/releases/download/dictionary-v1/"
#endif

// Downloads MRCD's English dictionary (Wiktionary, StarDict format) over
// Wi-Fi into /dictionaries/<folder>/ and selects it. Opened from Home when no
// dictionary is on the card, and from Settings -> Reader.
class DictionaryDownloadActivity final : public Activity {
 public:
  // Folder under /dictionaries/ the dictionary installs to; shown in Settings.
  static constexpr const char* FOLDER = "English Wiktionary";

  DictionaryDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("DictionaryDownload", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state == State::WIFI || state == State::DOWNLOADING; }
  bool skipLoopDelay() override { return state == State::DOWNLOADING; }

  // True when a dictionary is selected or one is on the card to fall back to.
  static bool anyDictionaryAvailable();

 private:
  enum class State { PROMPT, WIFI, DOWNLOADING, DONE, ERROR };

  void startWifi();
  void runDownload();
  // Index of the foot button tapped (0 = top), or -1.
  int tappedFootButton(int count);

  State state = State::PROMPT;
  bool startPending = false;
  bool cancelRequested = false;
  bool usedWifi = false;
  bool hadDictionary = false;  // checked once on entry: picks the prompt's title
  int fileIndex = 0;           // 1-based while downloading
  int fileCount = 0;
  size_t fileDone = 0;
  size_t fileTotal = 0;
  unsigned long lastRepaintMs = 0;
};
