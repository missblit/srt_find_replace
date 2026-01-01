#include <string>
#include <iostream>
#include <fstream>
#include <vector>
#include <sstream>

#include "absl/strings/escaping.h"
#include "absl/flags/flag.h"
#include "absl/flags/parse.h"

#include <unicode/utypes.h>
#include <unicode/unistr.h>
#include <unicode/ustream.h>
#include <unicode/stringpiece.h>

// Build with:
// clang++ main.cpp -licuio -licuuc -labsl_flags_internal -labsl_flags_reflection -labsl_flags_marshalling -labsl_flags_parse -labsl_strings

using namespace icu;

ABSL_FLAG(std::string, find, "", "(C Escaped) text to replace in the SRT file.");
ABSL_FLAG(std::string, replace, "", "The (C escaped) replacement text.");

bool debug = false;

// consume the first line of `s` and return it.
icu::UnicodeString GetLine(icu::UnicodeString &s) {
  icu::UnicodeString line;
  int index = s.indexOf('\n');
  if (index == -1) {
    line.swap(s);
    return line;
  }
  s.extract(0, index, line);
  s.remove(0, index+1);
  return line;
}

// Read a UTF8 file as an icu string.
// removing the BOM and converting DOS style line endings if present.
icu::UnicodeString ReadTextFile(char *filename) {
  FILE *f = fopen(filename, "rb");
  
  constexpr size_t buff_sz = 8192;
  std::array<char, buff_sz>  buff;
  std::vector<char> contents;
  size_t read = 0;
  while (read = std::fread(buff.data(), sizeof(char), buff.size(), f), read > 0) {
    contents.insert(contents.end(), buff.data(), buff.data() + read);
  }  
  fclose(f);

  // TODO: srt files may be in another encoding [1]
  // https://lokalise.com/blog/what-is-an-srt-file-subtitle-format-explained/#srt-files-encoding
  // add ICU encoding detection support.  
  UnicodeString us = UnicodeString::fromUTF8(StringPiece(contents.data(), contents.size()));
  
  // Remove BOM if present
  if (us.char32At(0) == 0xFEFF) {
    us.remove(0, 1);
  }
  // Remove DOS style line endings if present
  us.findAndReplace(UnicodeString("\r\n"), UnicodeString("\n"));
  return us;
}

void WriteTextFile(char *filename, const std::string &contents) {
  std::ofstream ofs(filename, std::ios::binary);
  ofs << contents;
}

struct SrtBlock {
  int id;
  std::string time;
  icu::UnicodeString text;
};

std::string SrtBlockToString(const SrtBlock &block) {
  std::ostringstream ss;
  ss << block.id << "\n";
  ss << block.time << "\n";
  ss << block.text << "\n";
  // post-subtitle blank line
  ss << "\n";
  return ss.str();
}

std::string SrtToString(const std::vector<SrtBlock> &srt) {
  std::ostringstream ss;
  for (auto &block : srt) {
    ss << SrtBlockToString(block);
  }
  return ss.str();
}

SrtBlock ReadSrtBlock(icu::UnicodeString &us) {
  SrtBlock block;
  
  std::string utf8;
  GetLine(us).toUTF8String(utf8);
  if (debug) std::cout << "id: " << utf8 << std::endl;
  block.id = std::stoi(utf8);
  
  block.time = GetLine(us).toUTF8String(block.time);
  if (debug) std::cout << "time: " << block.time << std::endl;
  
  // There is guaranteed to be at least one line.
  // Don't interpret an empty subtitle as the whitespace
  block.text = GetLine(us);
  if (debug) std::cout << "line: " << block.text << std::endl;
  while (true) {
    auto line = GetLine(us);
    if (!line.length()) break;
    if (debug) std::cout << "line: " << line << std::endl;
    block.text += "\n";
    block.text += line;
  }
  return block;
}

void SrtFindReplaceText(std::vector<SrtBlock> &srt, std::string find, std::string replace) {
  std::string unescaped_find, unescaped_replace;
  absl::CUnescape(find, &unescaped_find);
  absl::CUnescape(replace, &unescaped_replace);
  for (auto &block : srt) {
    block.text.findAndReplace(
      icu::UnicodeString(unescaped_find.c_str()),
      icu::UnicodeString(unescaped_replace.c_str()));
  }
}

int main(int argc, char **argv) {
  int remaining_argc = absl::ParseCommandLine(argc, argv).size();
  if (remaining_argc != 3 || absl::GetFlag(FLAGS_find).empty()) {
    std::cout << "Usage: " << argv[0] << " input.srt output.srt --find='text' --replace='text'" << std::endl;
    return 0;
  }
  
  auto us = ReadTextFile(argv[1]);

  std::vector<SrtBlock> subs;
  while (us.length()) {
    subs.push_back(ReadSrtBlock(us));
  }
  
  if (debug) std::cout << "read " << subs.size() << " subtitles\n";
  
  SrtFindReplaceText(subs, absl::GetFlag(FLAGS_find), absl::GetFlag(FLAGS_replace));
  
  WriteTextFile(argv[2], SrtToString(subs));
} 
  
