#pragma once

#include <cstdint>
#include <optional>
#include <string>

struct VocabularyContext {
  std::string title;
  std::string author;
  std::string series;
  std::optional<float> seriesIndex;
  std::string chapter;
  uint16_t page = 0;
  uint16_t spine = 0;
  uint32_t startOffset = UINT32_MAX;
};

class VocabularyStore {
 public:
  static constexpr const char* FILE_PATH = "/Vocabulary.txt";

  // A failed export must never prevent a successful dictionary lookup.
  static bool append(const VocabularyContext& context, const std::string& word, const std::string& headword,
                     const std::string& definition, bool htmlDefinition);

  // Delete the record that starts at `offset` (byte offset of its line, as the list reports it).
  // Rewrites the file through a temp file; false leaves the history untouched.
  static bool removeAt(uint32_t offset);
};
