#include "src/base/file_list.h"

#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace {

bool WildcardMatch(std::string_view pattern, std::string_view text) {
  size_t p = 0;
  size_t t = 0;
  size_t star_idx = std::string_view::npos;
  size_t match_idx = 0;

  while (t < text.size()) {
    if (p < pattern.size() &&
        (pattern[p] == '?' ||
         std::tolower(static_cast<unsigned char>(pattern[p])) ==
             std::tolower(static_cast<unsigned char>(text[t])))) {
      ++p;
      ++t;
    } else if (p < pattern.size() && pattern[p] == '*') {
      star_idx = p++;
      match_idx = t;
    } else if (star_idx != std::string_view::npos) {
      p = star_idx + 1;
      t = ++match_idx;
    } else {
      return false;
    }
  }

  while (p < pattern.size() && pattern[p] == '*') {
    ++p;
  }
  return p == pattern.size();
}

}  // namespace

bool exists(std::string_view fname) {
  std::error_code ec;
  return std::filesystem::is_regular_file(fname, ec);
}

FileList::FileList(std::string_view Mask, std::string_view Path /* ="" */,
                   bool Recursive /* =false */) {
  ExpandSearch(Mask, Path, Recursive);
}

FileList::FileList() = default;

void FileList::ExpandSearch(std::string_view Mask, std::string_view Path,
                            bool Recursive, bool getDirectories) {
  namespace fs = std::filesystem;
  std::string ValidPath(Path);
  if (ValidPath.empty()) {
    ValidPath = "./";
  } else if (ValidPath.back() != '/' && ValidPath.back() != '\\') {
    ValidPath += "/";
  }

  std::error_code ec;
  if (!fs::exists(ValidPath, ec) || !fs::is_directory(ValidPath, ec)) {
    return;
  }

  std::string_view mask_view = (Mask == "*.*") ? "*" : Mask;

  for (const auto& entry : fs::directory_iterator(ValidPath, ec)) {
    std::string filename = entry.path().filename().string();
    if (filename == "." || filename == "..") continue;

    bool is_dir = entry.is_directory(ec);
    if (!is_dir) {
      if (mask_view.empty() || mask_view == "*" ||
          WildcardMatch(mask_view, filename)) {
        Files.emplace_back(ValidPath, filename);
      }
    } else {
      if (getDirectories) {
        FileListEntry e(ValidPath, filename);
        e.isDirectory = true;
        Files.emplace_back(e);
      }
      if (Recursive) {
        ExpandSearch(Mask, ValidPath + filename + "/", Recursive,
                     getDirectories);
      }
    }
  }
}

FileList::~FileList() = default;

FileListEntry::FileListEntry(std::string&& pth, std::string&& fn)
    :

      Path(std::move(pth)),
      FileName(std::move(fn)) {}

FileListEntry::FileListEntry(std::string pth, std::string fn)
    : Path(std::move(pth)), FileName(std::move(fn)) {}

FileListEntry::FileListEntry() = default;
