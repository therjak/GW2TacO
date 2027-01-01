module;

#include <tchar.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/base/color.h"
#include "src/base/logger.h"

module whiteboard;

import :font;

using math::Point;
using math::Rect;
using math::Size;

namespace gui {
namespace {

class ByteCursor {
 public:
  explicit ByteCursor(std::span<const uint8_t> data) : data_(data) {}

  bool eof() const { return offset_ >= data_.size(); }

  bool ReadByte(uint8_t* out) {
    if (1 > data_.size() - offset_) return false;
    *out = data_[offset_++];
    return true;
  }

  bool ReadDWord(uint32_t* out) {
    if (sizeof(uint32_t) > data_.size() - offset_) return false;
    std::memcpy(out, data_.data() + offset_, sizeof(uint32_t));
    offset_ += sizeof(uint32_t);
    return true;
  }

  bool Read(void* dst, size_t count) {
    if (count > data_.size() - offset_) return false;
    std::memcpy(dst, data_.data() + offset_, count);
    offset_ += count;
    return true;
  }

  std::optional<std::span<const uint8_t>> ReadSpan(size_t count) {
    if (count > data_.size() - offset_) return std::nullopt;
    auto slice = data_.subspan(offset_, count);
    offset_ += count;
    return slice;
  }

 private:
  std::span<const uint8_t> data_;
  size_t offset_ = 0;
};

}  // namespace

uint32_t DictionaryHash(const KerningPair& i) {
  return i.first_ + (i.second_ << 16);
}

KerningPair::KerningPair() : first_(0), second_(0) {}

KerningPair::KerningPair(uint16_t a, uint16_t b) : first_(a), second_(b) {}

FontDescription::FontDescription() = default;

FontDescription::~FontDescription() = default;

bool FontDescription::LoadBMFontBinary(uint8_t* Binary, int32_t BinarySize,
                                       const uint8_t* img, int32_t xr,
                                       int32_t yr,
                                       std::vector<int>* enabledGlyphs) {
  if (!img || !Binary || BinarySize <= 0 || xr <= 0 || yr <= 0) return false;

  x_res_ = xr;
  y_res_ = yr;
  image_ = std::make_unique<uint8_t[]>(xr * yr * 4);
  memcpy(image_.get(), img, xr * yr * 4);

#pragma pack(push, 1)

  struct BMCOMMON {
    uint16_t lineHeight;
    uint16_t base;
    uint16_t scaleW;
    uint16_t scaleH;
    uint16_t pages;
    uint8_t bitField;
    uint8_t alphaChnl;
    uint8_t redChnl;
    uint8_t greenChnl;
    uint8_t blueChnl;
  };

  struct BMCHAR {
    uint32_t id;
    uint16_t x;
    uint16_t y;
    uint16_t width;
    uint16_t height;
    int16_t xoffset;
    int16_t yoffset;
    int16_t xadvance;
    uint8_t page;
    uint8_t chnl;
  };

  struct BMKERNINGDATA {
    uint32_t first;
    uint32_t second;
    int16_t amount;
  };

#pragma pack(pop)

  ByteCursor cursor(
      std::span<const uint8_t>(Binary, static_cast<size_t>(BinarySize)));

  uint8_t header[4]{};
  if (!cursor.Read(header, sizeof(header)) || header[0] != 'B' ||
      header[1] != 'M' || header[2] != 'F' || header[3] != 3) {
    Log_Err(
        "[gui] Error loading font data: bad fileformat or unsupported version");
    return false;
  }

  while (!cursor.eof()) {
    uint8_t block_type = 0;
    uint32_t block_size = 0;
    if (!cursor.ReadByte(&block_type) || !cursor.ReadDWord(&block_size)) {
      Log_Err("[gui] Error loading font data: unable to read block header");
      return false;
    }

    const auto block_data = cursor.ReadSpan(block_size);
    if (!block_data) {
      Log_Err("[gui] Error loading font data: unable to read block data");
      return false;
    }

    switch (block_type) {
      case 1:  // info block, ignored
        break;
      case 2:  // common data
      {
        if (block_data->size() != sizeof(BMCOMMON)) {
          Log_Err(
              "[gui] Error loading font data: common block size doesn't match");
          return false;
        }
        const auto* cmn =
            reinterpret_cast<const BMCOMMON*>(block_data->data());
        if (cmn->pages > 1) {
          Log_Err(
              "[gui] Error loading font data: only single page fonts are "
              "supported");
          return false;
        }
        line_height_ = cmn->lineHeight;
        base_ = cmn->base;
      } break;
      case 3:  // page name list
        break;
      case 4:  // characters
      {
        if (block_data->size() % sizeof(BMCHAR) != 0) {
          Log_Err(
              "[gui] Error loading font data: character block size doesn't "
              "match");
          return false;
        }

        const auto* c = reinterpret_cast<const BMCHAR*>(block_data->data());

        for (size_t x = 0; x < block_data->size() / sizeof(BMCHAR); x++) {
          if (!enabledGlyphs || enabledGlyphs->empty() ||
              std::find(enabledGlyphs->begin(), enabledGlyphs->end(),
                        c[x].id) != enabledGlyphs->end()) {
            SymbolInput s;
            s.id = c[x].id;
            s.advance = c[x].xadvance;
            s.offset = Point(c[x].xoffset, c[x].yoffset);
            s.uv =
                Rect(c[x].x, c[x].y, c[x].x + c[x].width, c[x].y + c[x].height);

            if (c[x].id >= 0 && c[x].id <= 0xffff) alphabet_.push_back(s);
          }
        }
      } break;
      case 5:  // kerning data
      {
        if (block_data->size() % sizeof(BMKERNINGDATA) != 0) {
          Log_Err(
              "[gui] Error loading font data: kerning block size doesn't "
              "match");
          return false;
        }

        const auto* k =
            reinterpret_cast<const BMKERNINGDATA*>(block_data->data());

        for (size_t x = 0; x < block_data->size() / sizeof(BMKERNINGDATA);
             x++) {
          KerningData d{};
          d.first = k[x].first;
          d.second = k[x].second;
          d.amount = k[x].amount;
          kerning_data_.push_back(d);
        }
      } break;

      default:
        Log_Err("[gui] Error loading font data: unknown block type");
        return false;
    }
  }

  return true;
}

bool ReadInt(const std::string& s, const std::string& val, int32_t* result) {
  auto p = s.find(val + "=");
  if (p == s.npos) return false;
  return std::sscanf(s.substr(p).c_str(), (val + "=%d").c_str(), result) == 1;
}

bool FontDescription::LoadBMFontText(uint8_t* Binary, int32_t BinarySize,
                                     const uint8_t* img, int32_t xr, int32_t yr,
                                     std::vector<int>* enabledGlyphs) {
  if (!img || !Binary || BinarySize <= 0 || xr <= 0 || yr <= 0) return false;

  x_res_ = xr;
  y_res_ = yr;
  image_ = std::make_unique<uint8_t[]>(xr * yr * 4);
  memcpy(image_.get(), img, xr * yr * 4);

  const std::string_view text(reinterpret_cast<const char*>(Binary),
                              static_cast<size_t>(BinarySize));
  if (text.size() < 4 || text.substr(0, 4) != "info") {
    Log_Err(
        "[gui] Error loading font data: bad fileformat or unsupported version");
    return false;
  }

  size_t pos = 0;
  while (pos < text.size()) {
    size_t line_end = text.find('\n', pos);
    std::string_view line = (line_end == std::string_view::npos)
                                ? text.substr(pos)
                                : text.substr(pos, line_end - pos);
    pos = (line_end == std::string_view::npos) ? text.size() : line_end + 1;
    std::string s;
    s.reserve(line.size());
    for (char ch : line) {
      if (ch == '\0') break;
      if (ch != '\r') s.push_back(ch);
    }
    if (s.empty()) break;

    if (s.find("info") == 0) continue;

    if (s.find("common") == 0) {
      if (!ReadInt(s, "lineHeight", &line_height_)) return false;
      if (!ReadInt(s, "base", &base_)) return false;
      continue;
    }

    if (s.find("page") == 0) {
      continue;
    }

    if (s.find("char") == 0) {
      if (s.find("chars") == 0) continue;

      SymbolInput r;
      int32_t v = 0;

      if (!ReadInt(s, "id", &v)) return false;
      r.id = v;

      if (!ReadInt(s, "xadvance", &v)) return false;
      r.advance = v;

      if (!ReadInt(s, "xoffset", &v)) return false;
      r.offset.x = v;

      if (!ReadInt(s, "yoffset", &v)) return false;
      r.offset.y = v;

      int x = 0, y = 0, width = 0, height = 0;

      if (!ReadInt(s, "x", &x)) return false;
      if (!ReadInt(s, "y", &y)) return false;
      if (!ReadInt(s, "width", &width)) return false;
      if (!ReadInt(s, "height", &height)) return false;

      r.uv = Rect(x, y, x + width, y + height);

      if (!enabledGlyphs || enabledGlyphs->empty() ||
          std::find(enabledGlyphs->begin(), enabledGlyphs->end(), r.id) !=
              enabledGlyphs->end()) {
        if (r.id >= 0 && r.id <= 0xffff) {
          alphabet_.push_back(r);
        }
      }

      continue;
    }

    if (s.find("kerning") == 0) {
      if (s.find("kernings") == 0) continue;

      KerningData d{};
      int32_t v = 0;

      if (!ReadInt(s, "first", &v)) return false;
      d.first = v;

      if (!ReadInt(s, "second", &v)) return false;
      d.second = v;

      if (!ReadInt(s, "amount", &v)) return false;
      d.amount = v;

      kerning_data_.push_back(d);
      continue;
    }
  }

  return true;
}

Font::Font(Atlas* atlas) : atlas_(atlas) {}

Font::~Font() { ReleaseAtlasHandles(); }

void Font::ReleaseAtlasHandles() {
  if (!alphabet_ || !atlas_) return;
  for (int32_t x = 0; x < alphabet_size_; x++) {
    if (alphabet_[x].valid && alphabet_[x].owns_handle &&
        alphabet_[x].handle != 0) {
      atlas_->DeleteImage(alphabet_[x].handle);
      alphabet_[x].handle = 0;
      alphabet_[x].owns_handle = false;
    }
  }
}

const Symbol* Font::FindSymbol(int32_t codepoint) const {
  if (!alphabet_ || codepoint < 0 || codepoint >= alphabet_size_) {
    return nullptr;
  }
  const Symbol& sym = alphabet_[codepoint];
  return sym.valid ? &sym : nullptr;
}

const Symbol* Font::FindMissingSymbol() const {
  return FindSymbol(static_cast<unsigned char>(missing_char_));
}

void Font::AddSymbol(uint16_t Char, AtlasHandle Handle, const Size& Size,
                     const Point& Offset, int32_t Advance, Rect contentRect) {
  if (!alphabet_ || Char >= alphabet_size_) return;

  Symbol s;
  s.id = Char;
  s.handle = Handle;
  s.offset_x = Offset.x;
  s.offset_y = Offset.y;
  s.advance = Advance;
  s.size_x = Size.x;
  s.size_y = Size.y;
  s.valid = true;
  s.owns_handle = (Handle != 0);
  s.calculated_content_rect = contentRect;

  alphabet_[Char] = s;
  // alphabet_.Add(Char, s);

  if (Char == 'x') {
    offset_x_char_ = Offset.y + contentRect.y1;
    height_x_char_ = contentRect.x2 - contentRect.x1;
  }
}

uint32_t ReadUTF8Char(char const*& Text) {
  uint32_t Char = *Text;
  Text++;

  if ((Char & 0x80)) {
    // decode utf-8
    if ((Char & 0xe0) == 0xc0) {
      Char = Char & ((1 << 5) - 1);
      for (int z = 0; z < 1; z++) {
        if (*(Text)) {
          Char = (Char << 6) + ((*(Text)) & 0x3f);
          Text++;
        }
      }
    } else if ((Char & 0xf0) == 0xe0) {
      Char = Char & ((1 << 4) - 1);
      for (int z = 0; z < 2; z++) {
        if (*(Text)) {
          Char = (Char << 6) + ((*(Text)) & 0x3f);
          Text++;
        }
      }
    } else if ((Char & 0xf8) == 0xf0) {
      Char = Char & ((1 << 3) - 1);
      for (int z = 0; z < 3; z++) {
        if (*(Text)) {
          Char = (Char << 6) + ((*(Text)) & 0x3f);
          Text++;
        }
      }
    } else if ((Char & 0xfc) == 0xf8) {
      Char = Char & ((1 << 2) - 1);
      for (int z = 0; z < 4; z++) {
        if (*(Text)) {
          Char = (Char << 6) + ((*(Text)) & 0x3f);
          Text++;
        }
      }
    } else if ((Char & 0xfe) == 0xfc) {
      Char = Char & ((1 << 1) - 1);
      for (int z = 0; z < 5; z++) {
        if (*(Text)) {
          Char = (Char << 6) + ((*(Text)) & 0x3f);
          Text++;
        }
      }
    }
  }

  return Char;
}

int32_t Font::WriteChar(DrawAPI* DrawApi, int Char, int32_t x, int32_t y,
                        Color color) {
  const Symbol* sym = FindSymbol(Char);
  if (!sym) {
    // missing character replaced by a simple rectangle
    const Symbol* mc = FindMissingSymbol();
    if (!mc) {
      Log_Warn(
          "[font] Used character {:d} and fallback character {:d} also missing "
          "from font.",
          Char, missing_char_);
      return 0;
    }

    const int32_t width = mc->advance;

    if (Char != ' ' && DrawApi) {
      DrawApi->DrawRectBorder(
          Rect(x + mc->offset_x, y + mc->offset_y,
               x + mc->offset_x + mc->size_x, y + mc->offset_y + mc->size_y),
          color);
    }
    return width;
  }

  const int32_t width = sym->advance;
  if (!width) return 0;
  // DrawApi->DrawRect(Rect(x + Symbol.OffsetX, y + Symbol.OffsetY, x +
  // Symbol.OffsetX + Symbol.SizeX, y + Symbol.OffsetY + Symbol.SizeY),
  // 0x80808080);
  if (DrawApi && sym->handle != 0) {
    DrawApi->DrawAtlasElement(sym->handle, x + sym->offset_x,
                              y + sym->offset_y, color);
  }
  return width;
}

int32_t Font::Write(DrawAPI* DrawApi, std::string_view String, int32_t x,
                    int32_t y, Color color, TextTransform Transform,
                    bool DoKerning) {
  if (String.empty()) return 0;
  std::string t(String);  // make sure we have a \0 at the correct place.
  auto Text = t.c_str();
  int32_t xp = x;
  int32_t yp = y;

  while (*Text) {
    // Increments Text
    const uint16_t Char = ApplyTextTransformUtf8(t.c_str(), Text, Transform);

    if (Char == '\n') {
      xp = x;
      yp += GetLineHeight();
      continue;
    }

    xp += WriteChar(DrawApi, Char, xp, yp, color);

    if (DoKerning && *Text && !kerning_.empty()) {
      auto next = Text;
      const uint16_t NextChar =
          ApplyTextTransformUtf8(t.c_str(), next, Transform);
      const KerningPair k = KerningPair(Char, NextChar);
      if (kerning_.find(k) != kerning_.end()) xp += kerning_[k];
    }
  }

  return xp - x;
}

int32_t Font::WriteChar(DrawAPI* DrawApi, int Char, const Point& p,
                        Color color) {
  return WriteChar(DrawApi, Char, p.x, p.y, color);
}

int32_t Font::Write(DrawAPI* DrawApi, std::string_view String, const Point& p,
                    Color color, TextTransform Transform, bool DoKerning) {
  return Write(DrawApi, String, p.x, p.y, color, Transform, DoKerning);
}

int32_t Font::GetWidth(uint16_t Char, bool Advance) {
  const Symbol* sym = FindSymbol(Char);
  if (!sym) {
    // missing character
    const Symbol* mc = FindMissingSymbol();
    return mc ? mc->advance : 0;
  }
  return Advance ? sym->advance
                 : (sym->offset_x + sym->calculated_content_rect.x2);
}

int32_t Font::GetWidth(std::string_view String, bool AdvanceLastChar,
                       TextTransform Transform, bool DoKerning,
                       bool firstCharHack) {
  if (String.empty()) return 0;
  std::string t(String);  // make sure we have a \0 at the correct place.
  auto Text = t.c_str();
  int32_t xp = 0;
  int32_t maxXp = 0;

  constexpr bool firstChar = true;

  while (*Text) {
    const uint16_t Char = ApplyTextTransformUtf8(t.c_str(), Text, Transform);

    if (Char == '\n') {
      maxXp = std::max(xp, maxXp);
      xp = 0;
      continue;
    }

    if (firstCharHack && firstChar && !AdvanceLastChar) {
      const Symbol* sym = FindSymbol(Char);
      if (!sym) sym = FindMissingSymbol();
      if (sym) {
        xp -= sym->calculated_content_rect.x1;
      }
    }

    if (AdvanceLastChar) {
      xp += GetWidth(Char);
    } else {
      if (*Text) {
        xp += GetWidth(Char);
      } else {
        xp += GetWidth(Char, false);
      }
    }

    if (DoKerning && *Text && !kerning_.empty()) {
      auto next = Text;
      const uint16_t NextChar =
          ApplyTextTransformUtf8(t.c_str(), next, Transform);
      const KerningPair k = KerningPair(Char, NextChar);
      if (kerning_.find(k) != kerning_.end()) xp += kerning_[k];
    }
  }

  return std::max(maxXp, xp);
}

void Font::AddKerningPair(uint16_t First, uint16_t Second, int16_t Amount) {
  kerning_[KerningPair(First, Second)] = Amount;
}

bool Font::Initialize(FontDescription* Description, TCHAR mc) {
  missing_char_ = mc;
  if (!Description) return false;
  if (!atlas_) return false;
  if (!Description->image_) return false;

  ReleaseAtlasHandles();
  alphabet_size_ = 0;
  for (const auto& abc : Description->alphabet_) {
    alphabet_size_ = std::max<int32_t>(alphabet_size_, abc.id + 1);
  }

  alphabet_ = std::make_unique<Symbol[]>(alphabet_size_);

  for (const auto& abc : Description->alphabet_) {
    if (abc.uv.Area() > 0) {
      const AtlasHandle h =
          atlas_->AddImage(Description->image_.get(), Description->x_res_,
                           Description->y_res_, abc.uv);

      if (!h) {
        Log_Err("[gui] Atlas Error while creating font!");
        return false;
      }

      Rect content = Rect(abc.uv.x2, abc.uv.y2, abc.uv.x1, abc.uv.y1);
      bool hadContent = false;

      for (int j = abc.uv.y1; j < abc.uv.y2; j++) {
        for (int i = abc.uv.x1; i < abc.uv.x2; i++) {
          const uint8_t* c =
              &Description->image_[(j * Description->x_res_ + i) * 4];

          if (c[3] > 10) {
            hadContent = true;
            content.x1 = std::min(content.x1, i);
            content.x2 = std::max(content.x2, i);
            content.y1 = std::min(content.y1, j);
            content.y2 = std::max(content.y2, j);
          }
        }
      }

      if (hadContent) {
        content -= abc.uv.TopLeft();
      } else {
        content = Rect(0, 0, abc.uv.Width(), abc.uv.Height());
      }

      AddSymbol(abc.id, h, abc.uv.Size(), abc.offset, abc.advance, content);
    }
  }

  for (const auto& kd : Description->kerning_data_) {
    AddKerningPair(kd.first, kd.second, kd.amount);
  }

  line_height_ = Description->line_height_;
  base_ = Description->base_;

  return true;
}

int32_t Font::GetLineHeight() { return line_height_; }

int32_t Font::GetBase() { return base_; }

int32_t Font::GetOffsetX(TCHAR Char) {
  const Symbol* sym = FindSymbol(static_cast<unsigned char>(Char));
  if (!sym) sym = FindMissingSymbol();
  return sym ? sym->offset_x : 0;
}

int32_t Font::GetOffsetY(TCHAR Char) {
  const Symbol* sym = FindSymbol(static_cast<unsigned char>(Char));
  if (!sym) sym = FindMissingSymbol();
  return sym ? sym->offset_y : 0;
}

int32_t Font::GetCenterWidth(int32_t x1, int32_t x2, std::string_view Text,
                             TextTransform Transform) {
  return (x1 + x2 - GetWidth(Text, false, Transform, true)) /
         2;  // -GetOffsetX(Char);
}

int32_t Font::GetCenterHeight(int32_t y1, int32_t y2) {
  return y1 + (y2 - y1) / 2 - GetMedian();
}

Point Font::GetCenter(std::string_view Text, Rect Rect,
                      TextTransform Transform) {
  return Point(GetCenterWidth(Rect.x1, Rect.x2, Text, Transform),
               GetCenterHeight(Rect.y1, Rect.y2));
}

int32_t Font::GetMedian() { return offset_x_char_ + height_x_char_ / 2; }

void Font::ConvertToUppercase() {
  if (!alphabet_) return;
  for (int32_t x = 0; x < alphabet_size_; x++) {
    if (!alphabet_[x].valid) continue;
    Symbol& c = alphabet_[x];
    const auto upper_raw = towupper(c.id);
    if (upper_raw == c.id) continue;
    const auto upper = static_cast<int32_t>(upper_raw);
    if (upper < 0 || upper >= alphabet_size_ || !alphabet_[upper].valid) {
      continue;
    }

    const Symbol& uc = alphabet_[upper];
    if (c.owns_handle && c.handle != 0 && c.handle != uc.handle && atlas_) {
      atlas_->DeleteImage(c.handle);
    }
    c.advance = uc.advance;
    c.handle = uc.handle;
    c.owns_handle = false;
    c.offset_x = uc.offset_x;
    c.offset_y = uc.offset_y;
    c.size_x = uc.size_x;
    c.size_y = uc.size_y;
    c.calculated_content_rect = uc.calculated_content_rect;
  }
}

char Font::ApplyTextTransform(const char* Text, const char* CurrPos,
                              TextTransform Transform) {
  switch (Transform) {
    default:
    case TextTransform::WBTT_NONE:
      return *CurrPos;
      break;
    case TextTransform::WBTT_CAPITALIZE:
      if (Text == CurrPos || (CurrPos > Text && std::isspace(*(CurrPos - 1)))) {
        return std::toupper(*CurrPos);
      }
      return std::tolower(*CurrPos);
      break;
    case TextTransform::WBTT_UPPERCASE:
      return std::toupper(*CurrPos);
      break;
    case TextTransform::WBTT_LOWERCASE:
      return std::tolower(*CurrPos);
      break;
  }
  return 0;
}

// Also increments CurrPos.
uint16_t Font::ApplyTextTransformUtf8(const char* Text, char const*& CurrPos,
                                      TextTransform Transform) {
  const uint32_t decoded = ReadUTF8Char(CurrPos);

  switch (Transform) {
    default:
    case TextTransform::WBTT_NONE:
      return decoded;
      break;
    case TextTransform::WBTT_CAPITALIZE:
      if (Text == CurrPos || (CurrPos > Text && std::isspace(*(CurrPos - 1)))) {
        return std::toupper(decoded);
      }
      return std::tolower(decoded);
      break;
    case TextTransform::WBTT_UPPERCASE:
      return std::toupper(decoded);
      break;
    case TextTransform::WBTT_LOWERCASE:
      return std::tolower(decoded);
      break;
  }
  return 0;
}

int32_t Font::GetHeight(uint16_t Char) { return GetLineHeight(); }

int32_t Font::GetHeight(std::string_view String) {
  int32_t lineCount = 1;
  for (const auto& c : String) {
    if (c == '\n') lineCount++;
  }

  return line_height_ * lineCount;
}

Point Font::GetTextPosition(std::string_view String, const Rect& Container,
                            TextAlignmentX XAlign, TextAlignmentY YAlign,
                            TextTransform Transform /*= WBTT_NONE*/,
                            bool DoKerning /*= true*/) {
  Point p = Container.TopLeft();

  const int32_t Width = GetWidth(String, false, Transform, DoKerning);
  const int32_t Height = GetLineHeight();

  if (XAlign == TextAlignmentX::WBTA_CENTERX) {
    p.x = GetCenterWidth(Container.x1, Container.x2, String, Transform);
  }
  if (XAlign == TextAlignmentX::WBTA_RIGHT) p.x = Container.x2 - Width;
  if (YAlign == TextAlignmentY::WBTA_CENTERY) {
    p.y = GetCenterHeight(Container.y1, Container.y2);
  }
  if (YAlign == TextAlignmentY::WBTA_BOTTOM) p.y = Container.y2 - Height;

  return p;
}

}  // namespace gui
