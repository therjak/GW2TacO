module;

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/base/color.h"
#include "src/base/logger.h"
#include "src/base/string_format.h"

module whiteboard;

import :font;
import :gui_item;
import :skin;
import :style_parser;
import math;

namespace gui {

using math::Rect;

namespace {

bool ParsePositionMetricOp(PositionType type, std::string_view value,
                           SetPositionMetricOp* out) {
  out->type = type;
  out->auto_size = false;
  out->has_pixels = false;
  out->has_relative = false;
  out->pixels = 0.0f;
  out->relative = 0.0f;

  if (type == PositionType::WB_WIDTH || type == PositionType::WB_HEIGHT) {
    if (value == "none") return true;
    if (value == "auto") {
      out->auto_size = true;
      return true;
    }
  } else if (value == "auto") {
    return true;
  }

  const bool px = value.find("px") != std::string_view::npos;
  const bool pc = value.find('%') != std::string_view::npos;
  if (!pc && !px) {
    Log_Warn("[guiitem] Item style error: missing 'px' or '%' in '{:s}' value",
             value);
    return false;
  }

  float pxv = 0.0f;
  float pcv = 0.0f;
  std::string v(Trim(value));
  if (px && !pc) {
    int consumed = -1;
    if (std::sscanf(v.c_str(), "%fpx%n", &pxv, &consumed) != 1 ||
        consumed != static_cast<int>(v.size()) || !std::isfinite(pxv)) {
      Log_Warn("[guiitem] Item style error: invalid value '{:s}' (px)", v);
      return false;
    }
    out->has_pixels = true;
    out->pixels = pxv;
    return true;
  }

  if (pc && !px) {
    int consumed = -1;
    if (std::sscanf(v.c_str(), "%f%%%n", &pcv, &consumed) != 1 ||
        consumed != static_cast<int>(v.size()) || !std::isfinite(pcv)) {
      Log_Warn("[guiitem] Item style error: invalid value '{:s}' (%)", v);
      return false;
    }
    out->has_relative = true;
    out->relative = pcv / 100.0f;
    return true;
  }

  int consumed = -1;
  const bool px_first =
      std::sscanf(v.c_str(), "%fpx%f%%%n", &pxv, &pcv, &consumed) == 2 &&
      consumed == static_cast<int>(v.size());
  bool pc_first = false;
  if (!px_first) {
    consumed = -1;
    pc_first =
        std::sscanf(v.c_str(), "%f%%%fpx%n", &pcv, &pxv, &consumed) == 2 &&
        consumed == static_cast<int>(v.size());
  }
  if ((!px_first && !pc_first) || !std::isfinite(pxv) || !std::isfinite(pcv)) {
    Log_Warn("[guiitem] Item style error: invalid value '{:s}' (px, %)", v);
    return false;
  }

  out->has_pixels = true;
  out->pixels = pxv;
  out->has_relative = true;
  out->relative = pcv / 100.0f;
  return true;
}

bool ExtractSkinName(std::string_view value, std::string* skin_name) {
  if (!value.starts_with("skin(")) return false;
  const size_t close = value.find(')');
  if (close == std::string_view::npos) return false;
  *skin_name = std::string(value.substr(5, close - 5));
  return true;
}

void AppendColorOps(std::string_view value, ItemVisualComponent component,
                    bool warn_unknown, std::vector<ParsedStyleOp>* ops) {
  auto attribs = ExplodeValueWithoutSplittingParameters(value);
  for (const auto& attrib : attribs) {
    uint32_t dw = 0;
    if (std::sscanf(attrib.c_str(), "#%x", &dw) == 1) {
      ops->push_back(SetVisualValueOp{component, static_cast<int32_t>(dw | 0xff000000)});
    } else if (attrib == "none") {
      ops->push_back(SetVisualValueOp{component, 0});
    } else if (attrib.find("rgba(") == 0) {
      Color col;
      if (!ParseRGBA(attrib, &col)) {
        Log_Warn("[gui] CSS rgba() description invalid, skipping: {:s}",
                 attrib);
        continue;
      }
      ops->push_back(SetVisualValueOp{component, static_cast<int32_t>(col.argb())});
    } else if (warn_unknown) {
      Log_Warn("[gui] CSS border-color invalid, skipping: {:s}", attrib);
    }
  }
}

void AppendPositionMetric(PositionType type, std::string_view value,
                          std::vector<ParsedStyleOp>* ops) {
  SetPositionMetricOp op;
  if (ParsePositionMetricOp(type, value, &op)) {
    ops->push_back(op);
  }
}

}  // namespace

bool IsStatePseudo(std::string_view p) {
  return p == "active" || p == "hover" || p == "disabled" ||
         p == "disabled-active" || p == "normal";
}

bool IsSubElementPseudo(std::string_view p) {
  return p == "title" || p == "close" || p == "info" || p == "separator";
}

bool HasNonNormalStatePseudo(const std::vector<std::string>& pseudo) {
  for (size_t x = 1; x < pseudo.size(); ++x) {
    const auto p = Trim(pseudo[x]);
    if (p == "active" || p == "hover" || p == "disabled" ||
        p == "disabled-active") {
      return true;
    }
  }
  return false;
}

bool HasUnknownPseudo(const std::vector<std::string>& pseudo) {
  for (size_t x = 1; x < pseudo.size(); ++x) {
    const auto p = Trim(pseudo[x]);
    if (!p.empty() && !IsStatePseudo(p) && !IsSubElementPseudo(p)) {
      return true;
    }
  }
  return false;
}

std::vector<std::string> ExplodeValueWithoutSplittingParameters(
    std::string_view str) {
  std::vector<std::string> out;
  size_t x = 0;
  int32_t bracket_cnt = 0;

  while (x < str.size()) {
    while (x < str.size() && std::isspace(static_cast<unsigned char>(str[x]))) {
      ++x;
    }
    if (x >= str.size()) break;

    const size_t prev = x;
    while (x < str.size() &&
           (bracket_cnt > 0 ||
            !std::isspace(static_cast<unsigned char>(str[x])))) {
      if (str[x] == '(') {
        ++bracket_cnt;
      } else if (str[x] == ')' && bracket_cnt > 0) {
        --bracket_cnt;
      }
      ++x;
    }

    out.emplace_back(str.substr(prev, x - prev));
  }

  return out;
}

bool ParseRGBA(std::string_view description, Color* output) {
  auto params = Split(description, ",");
  if (params.size() < 3 || params.size() > 4) return false;

  int32_t result = 0;
  int32_t c[3];
  result += std::sscanf(params[0].c_str(), "rgba(%d", &c[0]);
  result += std::sscanf(params[1].c_str(), "%d", &c[1]);
  result += std::sscanf(params[2].c_str(), "%d", &c[2]);

  if (result < 3) return false;

  float a = 1;
  if (params.size() == 4) {
    if (std::sscanf(params[3].c_str(), "%f", &a) != 1) return false;
  }

  uint8_t colors[3];
  for (int32_t y = 0; y < 3; y++) {
    colors[y] = std::max(0, std::min(255, c[y]));
  }
  const uint8_t alpha =
      static_cast<int32_t>(std::max(0.f, std::min(1.f, a)) * 255.f);

  if (output) *output = Color(colors[0], colors[1], colors[2], alpha);
  return true;
}

bool ScanPXValue(std::string_view value, int32_t* result,
                 std::string_view prop_name) {
  *result = 0;
  std::string v(Trim(value));
  int consumed = -1;
  if (std::sscanf(v.c_str(), "%dpx%n", result, &consumed) != 1 ||
      consumed != static_cast<int>(v.size())) {
    *result = 0;
    Log_Warn("[guiitem] Item style error: invalid {:s} value '{:s}' (px)",
             prop_name, value);
    return false;
  }
  return true;
}

bool ScanSkinValue(Skin* skin, std::string_view value, SkinElementId* result,
                   std::string_view prop_name) {
  (void)prop_name;
  std::string skin_name;
  if (ExtractSkinName(value, &skin_name)) {
    if (!skin) return false;
    *result = skin->GetElementID(skin_name);
    if (*result == 0xffffffff) {
      Log_Warn("[gui] Skin element not found: {:s}", skin_name);
      return false;
    }
    return true;
  }
  return false;
}

void PositionApplicator(PositionDescriptor& pos, PositionType type,
                        std::string_view value) {
  SetPositionMetricOp op;
  if (!ParsePositionMetricOp(type, value, &op)) return;
  pos.ClearMetrics(op.type);
  if (op.auto_size) pos.SetAutoSize(op.type);
  if (op.has_pixels) pos.SetMetric(op.type, MetricType::WB_PIXELS, op.pixels);
  if (op.has_relative) {
    pos.SetMetric(op.type, MetricType::WB_RELATIVE, op.relative);
  }
}

void VisualStyleApplicator(DisplayProperties& desc,
                           ItemVisualComponent target_component, int32_t value,
                           const std::vector<std::string>& pseudo) {
  if (HasUnknownPseudo(pseudo)) return;

  int32_t state_count = 0;
  for (size_t x = 1; x < pseudo.size(); x++) {
    const auto p = Trim(pseudo[x]);
    if (IsStatePseudo(p)) {
      state_count++;
    }
  }

  if (!state_count) {
    desc.SetValue(WB_STATE_NORMAL, target_component, value);
    desc.SetValue(WB_STATE_ACTIVE, target_component, value);
    desc.SetValue(WB_STATE_HOVER, target_component, value);
    desc.SetValue(WB_STATE_DISABLED, target_component, value);
    desc.SetValue(WB_STATE_DISABLED_ACTIVE, target_component, value);
  } else {
    for (size_t x = 1; x < pseudo.size(); x++) {
      const auto p = Trim(pseudo[x]);
      if (p == "active") {
        desc.SetValue(WB_STATE_ACTIVE, target_component, value);
        continue;
      }
      if (p == "hover") {
        desc.SetValue(WB_STATE_HOVER, target_component, value);
        continue;
      }
      if (p == "disabled") {
        desc.SetValue(WB_STATE_DISABLED, target_component, value);
        continue;
      }
      if (p == "disabled-active") {
        desc.SetValue(WB_STATE_DISABLED_ACTIVE, target_component, value);
        continue;
      }
      if (p == "normal") {
        desc.SetValue(WB_STATE_NORMAL, target_component, value);
        continue;
      }
    }
  }
}

void FontStyleApplicator(CssPropertyBatch& desc,
                         const std::vector<std::string>& pseudo,
                         std::string_view name) {
  if (HasUnknownPseudo(pseudo)) return;

  int32_t state_count = 0;
  for (size_t y = 1; y < pseudo.size(); y++) {
    if (IsStatePseudo(Trim(pseudo[y]))) {
      ++state_count;
    }
  }

  if (state_count == 0) {
    desc.fonts_.clear();
    desc.fonts_[WB_STATE_NORMAL] = name;
  } else {
    for (size_t y = 1; y < pseudo.size(); y++) {
      const auto p = Trim(pseudo[y]);
      if (p == "active") {
        desc.fonts_[WB_STATE_ACTIVE] = name;
        continue;
      }
      if (p == "hover") {
        desc.fonts_[WB_STATE_HOVER] = name;
        continue;
      }
      if (p == "disabled") {
        desc.fonts_[WB_STATE_DISABLED] = name;
        continue;
      }
      if (p == "disabled-active") {
        desc.fonts_[WB_STATE_DISABLED_ACTIVE] = name;
        continue;
      }
      if (p == "normal") {
        desc.fonts_[WB_STATE_NORMAL] = name;
        continue;
      }
    }
  }
}

ParsedDeclaration ParseStyleDeclaration(std::string_view prop,
                                        std::string_view value) {
  ParsedDeclaration decl;
  decl.name = std::string(prop);
  decl.value = std::string(value);

  // Position / box model properties.
  auto parse_pos = [&](PositionType type) {
    decl.kind = ParsedDeclKind::kPosition;
    decl.rejects_state_pseudo = true;
    AppendPositionMetric(type, value, &decl.ops);
    return decl;
  };
  if (prop == "left") return parse_pos(PositionType::WB_MARGIN_LEFT);
  if (prop == "right") return parse_pos(PositionType::WB_MARGIN_RIGHT);
  if (prop == "top") return parse_pos(PositionType::WB_MARGIN_TOP);
  if (prop == "bottom") return parse_pos(PositionType::WB_MARGIN_BOTTOM);
  if (prop == "width") return parse_pos(PositionType::WB_WIDTH);
  if (prop == "height") return parse_pos(PositionType::WB_HEIGHT);
  if (prop == "padding-left") return parse_pos(PositionType::WB_PADDING_LEFT);
  if (prop == "padding-right") return parse_pos(PositionType::WB_PADDING_RIGHT);
  if (prop == "padding-top") return parse_pos(PositionType::WB_PADDING_TOP);
  if (prop == "padding-bottom") {
    return parse_pos(PositionType::WB_PADDING_BOTTOM);
  }
  if (prop == "margin") {
    decl.kind = ParsedDeclKind::kPosition;
    decl.rejects_state_pseudo = true;
    AppendPositionMetric(PositionType::WB_MARGIN_LEFT, value, &decl.ops);
    AppendPositionMetric(PositionType::WB_MARGIN_RIGHT, value, &decl.ops);
    AppendPositionMetric(PositionType::WB_MARGIN_TOP, value, &decl.ops);
    AppendPositionMetric(PositionType::WB_MARGIN_BOTTOM, value, &decl.ops);
    return decl;
  }
  if (prop == "padding") {
    decl.kind = ParsedDeclKind::kPosition;
    decl.rejects_state_pseudo = true;
    AppendPositionMetric(PositionType::WB_PADDING_LEFT, value, &decl.ops);
    AppendPositionMetric(PositionType::WB_PADDING_RIGHT, value, &decl.ops);
    AppendPositionMetric(PositionType::WB_PADDING_TOP, value, &decl.ops);
    AppendPositionMetric(PositionType::WB_PADDING_BOTTOM, value, &decl.ops);
    return decl;
  }

  auto parse_border = [&](uint8_t side) {
    decl.kind = ParsedDeclKind::kPosition;
    decl.rejects_state_pseudo = true;
    int32_t dw = 0;
    if (ScanPXValue(value, &dw, prop)) {
      decl.ops.push_back(SetBorderSideOp{side, dw});
    }
    return decl;
  };
  if (prop == "border") return parse_border(0);
  if (prop == "border-left") return parse_border(1);
  if (prop == "border-top") return parse_border(2);
  if (prop == "border-right") return parse_border(3);
  if (prop == "border-bottom") return parse_border(4);

  // Display properties.
  if (prop == "background") {
    decl.kind = ParsedDeclKind::kDisplay;
    auto attribs = ExplodeValueWithoutSplittingParameters(value);
    for (const auto& attrib : attribs) {
      uint32_t dw = 0;
      if (std::sscanf(attrib.c_str(), "#%x", &dw) == 1) {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDCOLOR, static_cast<int32_t>(dw | 0xff000000)});
      }
      if (attrib == "none") {
        decl.ops.push_back(SetVisualValueOp{WB_ITEM_BACKGROUNDCOLOR, 0});
        decl.ops.push_back(
            SetVisualValueOp{WB_ITEM_BACKGROUNDIMAGE, static_cast<int32_t>(0xffffffff)});
      }
      if (attrib == "left") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_X, static_cast<int32_t>(Alignment::LEFT)});
      }
      if (attrib == "center") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_X, static_cast<int32_t>(Alignment::CENTER)});
      }
      if (attrib == "right") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_X, static_cast<int32_t>(Alignment::RIGHT)});
      }
      if (attrib == "top") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_Y, static_cast<int32_t>(Alignment::TOP)});
      }
      if (attrib == "middle") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_Y, static_cast<int32_t>(Alignment::MIDDLE)});
      }
      if (attrib == "bottom") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_Y, static_cast<int32_t>(Alignment::BOTTOM)});
      }
      if (attrib.find("rgba(") == 0) {
        Color col;
        if (!ParseRGBA(attrib, &col)) {
          Log_Warn("[gui] CSS rgba() description invalid, skipping: {:s}",
                   attrib);
          continue;
        }
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDCOLOR, static_cast<int32_t>(col.argb())});
      }
      std::string skin_name;
      if (ExtractSkinName(attrib, &skin_name)) {
        decl.ops.push_back(
            SetSkinVisualOp{WB_ITEM_BACKGROUNDIMAGE, std::move(skin_name)});
      }
    }
    return decl;
  }

  if (prop == "background-color") {
    decl.kind = ParsedDeclKind::kDisplay;
    AppendColorOps(value, WB_ITEM_BACKGROUNDCOLOR, false, &decl.ops);
    return decl;
  }
  if (prop == "foreground-color") {
    decl.kind = ParsedDeclKind::kDisplay;
    AppendColorOps(value, WB_ITEM_FOREGROUNDCOLOR, false, &decl.ops);
    return decl;
  }
  if (prop == "border-color") {
    decl.kind = ParsedDeclKind::kDisplay;
    AppendColorOps(value, WB_ITEM_BORDERCOLOR, true, &decl.ops);
    return decl;
  }

  if (prop == "background-position") {
    decl.kind = ParsedDeclKind::kDisplay;
    auto attribs = SplitByWhitespace(value);
    for (const auto& attrib : attribs) {
      if (attrib == "left") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_X, static_cast<int32_t>(Alignment::LEFT)});
      }
      if (attrib == "center") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_X, static_cast<int32_t>(Alignment::CENTER)});
      }
      if (attrib == "right") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_X, static_cast<int32_t>(Alignment::RIGHT)});
      }
      if (attrib == "top") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_Y, static_cast<int32_t>(Alignment::TOP)});
      }
      if (attrib == "middle") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_Y, static_cast<int32_t>(Alignment::MIDDLE)});
      }
      if (attrib == "bottom") {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_BACKGROUNDALIGNMENT_Y, static_cast<int32_t>(Alignment::BOTTOM)});
      }
    }
    return decl;
  }

  if (prop == "background-image") {
    decl.kind = ParsedDeclKind::kDisplay;
    auto attribs = ExplodeValueWithoutSplittingParameters(value);
    for (const auto& attrib : attribs) {
      if (attrib == "none") {
        decl.ops.push_back(
            SetVisualValueOp{WB_ITEM_BACKGROUNDIMAGE, static_cast<int32_t>(0xffffffff)});
      }
      std::string skin_name;
      if (ExtractSkinName(attrib, &skin_name)) {
        decl.ops.push_back(
            SetSkinVisualOp{WB_ITEM_BACKGROUNDIMAGE, std::move(skin_name)});
      }
    }
    return decl;
  }

  if (prop == "opacity") {
    decl.kind = ParsedDeclKind::kDisplay;
    float dw = 0;
    std::string v(value);
    if (std::sscanf(v.c_str(), "%f", &dw) != 1 || std::isnan(dw)) {
      Log_Warn("[gui] CSS opacity invalid, skipping: {:s}", value);
      return decl;
    }
    const uint32_t o =
        static_cast<uint32_t>(std::clamp(dw * 255.0f, 0.0f, 255.0f));
    decl.ops.push_back(
        SetVisualValueOp{WB_ITEM_OPACITY, static_cast<int32_t>(o * 0x01010101u)});
    return decl;
  }

  if (prop.starts_with("scrollbar-")) {
    auto parse_scroll_skin = [&](ItemVisualComponent comp) {
      decl.kind = ParsedDeclKind::kDisplay;
      std::string skin_name;
      if (ExtractSkinName(value, &skin_name)) {
        decl.ops.push_back(SetSkinVisualOp{comp, std::move(skin_name)});
      }
      return decl;
    };
    if (prop == "scrollbar-up") return parse_scroll_skin(WB_ITEM_SCROLL_UP);
    if (prop == "scrollbar-down") return parse_scroll_skin(WB_ITEM_SCROLL_DOWN);
    if (prop == "scrollbar-left") return parse_scroll_skin(WB_ITEM_SCROLL_LEFT);
    if (prop == "scrollbar-right") {
      return parse_scroll_skin(WB_ITEM_SCROLL_RIGHT);
    }
    if (prop == "scrollbar-background-horizontal") {
      return parse_scroll_skin(WB_ITEM_SCROLL_HBAR);
    }
    if (prop == "scrollbar-background-vertical") {
      return parse_scroll_skin(WB_ITEM_SCROLL_VBAR);
    }
    if (prop == "scrollbar-thumb-horizontal") {
      return parse_scroll_skin(WB_ITEM_SCROLL_HTHUMB);
    }
    if (prop == "scrollbar-thumb-vertical") {
      return parse_scroll_skin(WB_ITEM_SCROLL_VTHUMB);
    }
  }

  // Font / text properties.
  if (prop == "font-color") {
    decl.kind = ParsedDeclKind::kFont;
    uint32_t dw = 0;
    std::string v(value);
    if (std::sscanf(v.c_str(), "#%x", &dw) == 1) {
      decl.ops.push_back(SetVisualValueOp{
          WB_ITEM_FONTCOLOR, static_cast<int32_t>(dw | 0xff000000)});
      return decl;
    }
    Color col;
    if (ParseRGBA(value, &col)) {
      decl.ops.push_back(
          SetVisualValueOp{WB_ITEM_FONTCOLOR, static_cast<int32_t>(col.argb())});
    }
    return decl;
  }

  if (prop == "text-transform") {
    decl.kind = ParsedDeclKind::kFont;
    if (value == "none") {
      decl.ops.push_back(SetVisualValueOp{
          WB_ITEM_TEXTTRANSFORM, static_cast<int32_t>(TextTransform::WBTT_NONE)});
    }
    if (value == "capitalize") {
      decl.ops.push_back(SetVisualValueOp{
          WB_ITEM_TEXTTRANSFORM,
          static_cast<int32_t>(TextTransform::WBTT_CAPITALIZE)});
    }
    if (value == "uppercase") {
      decl.ops.push_back(SetVisualValueOp{
          WB_ITEM_TEXTTRANSFORM,
          static_cast<int32_t>(TextTransform::WBTT_UPPERCASE)});
    }
    if (value == "lowercase") {
      decl.ops.push_back(SetVisualValueOp{
          WB_ITEM_TEXTTRANSFORM,
          static_cast<int32_t>(TextTransform::WBTT_LOWERCASE)});
    }
    return decl;
  }

  if (prop == "font") {
    decl.kind = ParsedDeclKind::kFont;
    auto attribs = ExplodeValueWithoutSplittingParameters(value);
    for (const auto& attrib : attribs) {
      uint32_t dw = 0;
      if (std::sscanf(attrib.c_str(), "#%x", &dw) == 1) {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_FONTCOLOR, static_cast<int32_t>(dw | 0xff000000)});
        continue;
      }
      Color col;
      if (ParseRGBA(attrib, &col)) {
        decl.ops.push_back(SetVisualValueOp{
            WB_ITEM_FONTCOLOR, static_cast<int32_t>(col.argb())});
        continue;
      }
      decl.ops.push_back(SetFontFamilyOp{attrib});
    }
    return decl;
  }

  if (prop == "font-family") {
    decl.kind = ParsedDeclKind::kFont;
    decl.ops.push_back(SetFontFamilyOp{std::string(value)});
    return decl;
  }

  if (prop == "text-align") {
    decl.kind = ParsedDeclKind::kFont;
    decl.rejects_state_pseudo = true;
    if (value == "left") {
      decl.ops.push_back(SetTextAlignXOp{TextAlignmentX::WBTA_LEFT});
    }
    if (value == "center") {
      decl.ops.push_back(SetTextAlignXOp{TextAlignmentX::WBTA_CENTERX});
    }
    if (value == "right") {
      decl.ops.push_back(SetTextAlignXOp{TextAlignmentX::WBTA_RIGHT});
    }
    return decl;
  }

  if (prop == "vertical-align") {
    decl.kind = ParsedDeclKind::kFont;
    decl.rejects_state_pseudo = true;
    if (value == "top") {
      decl.ops.push_back(SetTextAlignYOp{TextAlignmentY::WBTA_TOP});
    }
    if (value == "middle") {
      decl.ops.push_back(SetTextAlignYOp{TextAlignmentY::WBTA_CENTERY});
    }
    if (value == "bottom") {
      decl.ops.push_back(SetTextAlignYOp{TextAlignmentY::WBTA_BOTTOM});
    }
    return decl;
  }

  return decl;
}

bool ApplyParsedDeclaration(CssPropertyBatch& props, Skin* skin,
                            const ParsedDeclaration& decl,
                            const std::vector<std::string>& pseudo) {
  if (decl.kind == ParsedDeclKind::kUnparsed) return false;
  if (decl.rejects_state_pseudo &&
      (HasNonNormalStatePseudo(pseudo) || HasUnknownPseudo(pseudo))) {
    return false;
  }

  for (const ParsedStyleOp& op : decl.ops) {
    if (const auto* pos = std::get_if<SetPositionMetricOp>(&op)) {
      props.position_descriptor_.ClearMetrics(pos->type);
      if (pos->auto_size) props.position_descriptor_.SetAutoSize(pos->type);
      if (pos->has_pixels) {
        props.position_descriptor_.SetMetric(pos->type, MetricType::WB_PIXELS,
                                             pos->pixels);
      }
      if (pos->has_relative) {
        props.position_descriptor_.SetMetric(pos->type, MetricType::WB_RELATIVE,
                                             pos->relative);
      }
    } else if (const auto* border = std::get_if<SetBorderSideOp>(&op)) {
      switch (border->side) {
        case 0:
          props.border_sizes_ =
              Rect(border->pixels, border->pixels, border->pixels, border->pixels);
          break;
        case 1:
          props.border_sizes_.x1 = border->pixels;
          break;
        case 2:
          props.border_sizes_.y1 = border->pixels;
          break;
        case 3:
          props.border_sizes_.x2 = border->pixels;
          break;
        case 4:
          props.border_sizes_.y2 = border->pixels;
          break;
        default:
          break;
      }
    } else if (const auto* vis = std::get_if<SetVisualValueOp>(&op)) {
      VisualStyleApplicator(props.display_descriptor_, vis->component,
                            vis->value, pseudo);
    } else if (const auto* skin_op = std::get_if<SetSkinVisualOp>(&op)) {
      if (skin) {
        const SkinElementId id = skin->GetElementID(skin_op->skin_name);
        if (id == 0xffffffff) {
          Log_Warn("[gui] Skin element not found: {:s}", skin_op->skin_name);
        } else {
          VisualStyleApplicator(props.display_descriptor_, skin_op->component,
                                id, pseudo);
        }
      }
    } else if (const auto* font = std::get_if<SetFontFamilyOp>(&op)) {
      FontStyleApplicator(props, pseudo, font->font_name);
    } else if (const auto* ax = std::get_if<SetTextAlignXOp>(&op)) {
      props.text_align_x_ = ax->align;
    } else if (const auto* ay = std::get_if<SetTextAlignYOp>(&op)) {
      props.text_align_y_ = ay->align;
    }
  }
  return true;
}

bool InterpretPositionString(CssPropertyBatch& props, std::string_view prop,
                             std::string_view value,
                             const std::vector<std::string>& pseudo) {
  const ParsedDeclaration decl = ParseStyleDeclaration(prop, value);
  if (decl.kind != ParsedDeclKind::kPosition) return false;
  return ApplyParsedDeclaration(props, nullptr, decl, pseudo);
}

bool InterpretDisplayString(CssPropertyBatch& props, Skin* skin,
                            std::string_view prop, std::string_view value,
                            const std::vector<std::string>& pseudo) {
  const ParsedDeclaration decl = ParseStyleDeclaration(prop, value);
  if (decl.kind != ParsedDeclKind::kDisplay &&
      decl.kind != ParsedDeclKind::kFont) {
    return false;
  }
  return ApplyParsedDeclaration(props, skin, decl, pseudo);
}

bool InterpretFontString(CssPropertyBatch& props, std::string_view prop,
                         std::string_view value,
                         const std::vector<std::string>& pseudo) {
  const ParsedDeclaration decl = ParseStyleDeclaration(prop, value);
  if (decl.kind != ParsedDeclKind::kFont) return false;
  return ApplyParsedDeclaration(props, nullptr, decl, pseudo);
}

}  // namespace gui
