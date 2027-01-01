module;

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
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
  if (value.find("skin(") == 0) {
    if (!skin) return false;
    const size_t i = value.find(')');
    if (i != std::string_view::npos) {
      *result = skin->GetElementID(value.substr(5, i - 5));
      if (*result == 0xffffffff) {
        Log_Warn("[gui] Skin element not found: {:s}", value.substr(5, i - 5));
        return false;
      }
      return true;
    }
  }
  return false;
}

void PositionApplicator(PositionDescriptor& pos, PositionType type,
                        std::string_view value) {
  if (type == PositionType::WB_WIDTH || type == PositionType::WB_HEIGHT) {
    if (value == "none") {
      pos.ClearMetrics(type);
      return;
    }
    if (value == "auto") {
      pos.ClearMetrics(type);
      pos.SetAutoSize(type);
      return;
    }
  } else if (value == "auto") {
    pos.ClearMetrics(type);
    return;
  }

  const bool px = value.find("px") != std::string_view::npos;
  const bool pc = value.find('%') != std::string_view::npos;

  float pxv = 0;
  float pcv = 0;

  if (!pc && !px) {
    Log_Warn("[guiitem] Item style error: missing 'px' or '%' in '{:s}' value",
             value);
    return;
  }

  std::string v(Trim(value));
  if (px && !pc) {
    int consumed = -1;
    if (std::sscanf(v.c_str(), "%fpx%n", &pxv, &consumed) != 1 ||
        consumed != static_cast<int>(v.size()) || !std::isfinite(pxv)) {
      Log_Warn("[guiitem] Item style error: invalid value '{:s}' (px)", v);
      return;
    }
    pos.ClearMetrics(type);
    pos.SetMetric(type, MetricType::WB_PIXELS, pxv);
    return;
  }

  if (pc && !px) {
    int consumed = -1;
    if (std::sscanf(v.c_str(), "%f%%%n", &pcv, &consumed) != 1 ||
        consumed != static_cast<int>(v.size()) || !std::isfinite(pcv)) {
      Log_Warn("[guiitem] Item style error: invalid value '{:s}' (%)", v);
      return;
    }
    pos.ClearMetrics(type);
    pos.SetMetric(type, MetricType::WB_RELATIVE, pcv / 100.0f);
    return;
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
    return;
  }

  pos.ClearMetrics(type);
  pos.SetMetric(type, MetricType::WB_PIXELS, pxv);
  pos.SetMetric(type, MetricType::WB_RELATIVE, pcv / 100.0f);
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

bool InterpretPositionString(CssPropertyBatch& props, std::string_view prop,
                             std::string_view value,
                             const std::vector<std::string>& pseudo) {
  if (HasNonNormalStatePseudo(pseudo) || HasUnknownPseudo(pseudo)) {
    return false;
  }

  if (prop == "left") {
    PositionApplicator(props.position_descriptor_, PositionType::WB_MARGIN_LEFT,
                       value);
    return true;
  }
  if (prop == "right") {
    PositionApplicator(props.position_descriptor_,
                       PositionType::WB_MARGIN_RIGHT, value);
    return true;
  }
  if (prop == "top") {
    PositionApplicator(props.position_descriptor_, PositionType::WB_MARGIN_TOP,
                       value);
    return true;
  }
  if (prop == "bottom") {
    PositionApplicator(props.position_descriptor_,
                       PositionType::WB_MARGIN_BOTTOM, value);
    return true;
  }
  if (prop == "width") {
    PositionApplicator(props.position_descriptor_, PositionType::WB_WIDTH,
                       value);
    return true;
  }
  if (prop == "height") {
    PositionApplicator(props.position_descriptor_, PositionType::WB_HEIGHT,
                       value);
    return true;
  }
  if (prop == "padding-left") {
    PositionApplicator(props.position_descriptor_,
                       PositionType::WB_PADDING_LEFT, value);
    return true;
  }
  if (prop == "padding-right") {
    PositionApplicator(props.position_descriptor_,
                       PositionType::WB_PADDING_RIGHT, value);
    return true;
  }
  if (prop == "padding-top") {
    PositionApplicator(props.position_descriptor_, PositionType::WB_PADDING_TOP,
                       value);
    return true;
  }
  if (prop == "padding-bottom") {
    PositionApplicator(props.position_descriptor_,
                       PositionType::WB_PADDING_BOTTOM, value);
    return true;
  }
  if (prop == "margin") {
    PositionApplicator(props.position_descriptor_, PositionType::WB_MARGIN_LEFT,
                       value);
    PositionApplicator(props.position_descriptor_,
                       PositionType::WB_MARGIN_RIGHT, value);
    PositionApplicator(props.position_descriptor_, PositionType::WB_MARGIN_TOP,
                       value);
    PositionApplicator(props.position_descriptor_,
                       PositionType::WB_MARGIN_BOTTOM, value);
    return true;
  }
  if (prop == "padding") {
    PositionApplicator(props.position_descriptor_,
                       PositionType::WB_PADDING_LEFT, value);
    PositionApplicator(props.position_descriptor_,
                       PositionType::WB_PADDING_RIGHT, value);
    PositionApplicator(props.position_descriptor_, PositionType::WB_PADDING_TOP,
                       value);
    PositionApplicator(props.position_descriptor_,
                       PositionType::WB_PADDING_BOTTOM, value);
    return true;
  }

  int32_t dw = 0;
  if (prop == "border") {
    if (ScanPXValue(value, &dw, prop))
      props.border_sizes_ = Rect(dw, dw, dw, dw);
    return true;
  }
  if (prop == "border-left") {
    if (ScanPXValue(value, &dw, prop)) props.border_sizes_.x1 = dw;
    return true;
  }
  if (prop == "border-top") {
    if (ScanPXValue(value, &dw, prop)) props.border_sizes_.y1 = dw;
    return true;
  }
  if (prop == "border-right") {
    if (ScanPXValue(value, &dw, prop)) props.border_sizes_.x2 = dw;
    return true;
  }
  if (prop == "border-bottom") {
    if (ScanPXValue(value, &dw, prop)) props.border_sizes_.y2 = dw;
    return true;
  }

  return false;
}

bool InterpretDisplayString(CssPropertyBatch& props, Skin* skin,
                            std::string_view prop, std::string_view value,
                            const std::vector<std::string>& pseudo) {
  if (prop == "background") {
    auto attribs = ExplodeValueWithoutSplittingParameters(value);

    for (const auto& attrib : attribs) {
      uint32_t dw = 0;
      if (std::sscanf(attrib.c_str(), "#%x", &dw) == 1) {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDCOLOR, dw | 0xff000000, pseudo);
      }
      if (attrib == "none") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDCOLOR, 0, pseudo);
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDIMAGE, 0xffffffff, pseudo);
      }
      if (attrib == "left") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_X,
                              static_cast<int32_t>(Alignment::LEFT), pseudo);
      }
      if (attrib == "center") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_X,
                              static_cast<int32_t>(Alignment::CENTER), pseudo);
      }
      if (attrib == "right") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_X,
                              static_cast<int32_t>(Alignment::RIGHT), pseudo);
      }
      if (attrib == "top") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_Y,
                              static_cast<int32_t>(Alignment::TOP), pseudo);
      }
      if (attrib == "middle") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_Y,
                              static_cast<int32_t>(Alignment::MIDDLE), pseudo);
      }
      if (attrib == "bottom") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_Y,
                              static_cast<int32_t>(Alignment::BOTTOM), pseudo);
      }
      if (attrib.find("rgba(") == 0) {
        Color col;
        if (!ParseRGBA(attrib, &col)) {
          Log_Warn("[gui] CSS rgba() description invalid, skipping: {:s}",
                   attrib);
          continue;
        }
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDCOLOR, col.argb(), pseudo);
      }
      SkinElementId id = 0;
      if (ScanSkinValue(skin, attrib, &id, prop)) {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDIMAGE, id, pseudo);
      }
    }
    return true;
  }

  if (prop == "background-color") {
    auto attribs = ExplodeValueWithoutSplittingParameters(value);

    for (const auto& attrib : attribs) {
      uint32_t dw = 0;
      if (std::sscanf(attrib.c_str(), "#%x", &dw) == 1) {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDCOLOR, dw | 0xff000000, pseudo);
      }
      if (attrib == "none") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDCOLOR, 0, pseudo);
      }
      if (attrib.find("rgba(") == 0) {
        Color col;
        if (!ParseRGBA(attrib, &col)) {
          Log_Warn("[gui] CSS rgba() description invalid, skipping: {:s}",
                   attrib);
          continue;
        }
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDCOLOR, col.argb(), pseudo);
      }
    }
    return true;
  }

  if (prop == "foreground-color") {
    auto attribs = ExplodeValueWithoutSplittingParameters(value);

    for (const auto& attrib : attribs) {
      uint32_t dw = 0;
      if (std::sscanf(attrib.c_str(), "#%x", &dw) == 1) {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_FOREGROUNDCOLOR, dw | 0xff000000, pseudo);
      }
      if (attrib == "none") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_FOREGROUNDCOLOR, 0, pseudo);
      }
      if (attrib.find("rgba(") == 0) {
        Color col;
        if (!ParseRGBA(attrib, &col)) {
          Log_Warn("[gui] CSS rgba() description invalid, skipping: {:s}",
                   attrib);
          continue;
        }
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_FOREGROUNDCOLOR, col.argb(), pseudo);
      }
    }
    return true;
  }

  if (prop == "background-position") {
    auto attribs = SplitByWhitespace(value);

    for (const auto& attrib : attribs) {
      if (attrib == "left") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_X,
                              static_cast<int32_t>(Alignment::LEFT), pseudo);
      }
      if (attrib == "center") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_X,
                              static_cast<int32_t>(Alignment::CENTER), pseudo);
      }
      if (attrib == "right") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_X,
                              static_cast<int32_t>(Alignment::RIGHT), pseudo);
      }
      if (attrib == "top") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_Y,
                              static_cast<int32_t>(Alignment::TOP), pseudo);
      }
      if (attrib == "middle") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_Y,
                              static_cast<int32_t>(Alignment::MIDDLE), pseudo);
      }
      if (attrib == "bottom") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDALIGNMENT_Y,
                              static_cast<int32_t>(Alignment::BOTTOM), pseudo);
      }
    }
    return true;
  }

  if (prop == "background-image") {
    auto attribs = ExplodeValueWithoutSplittingParameters(value);

    for (const auto& attrib : attribs) {
      if (attrib == "none") {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDIMAGE, 0xffffffff, pseudo);
      }
      SkinElementId id = 0;
      if (ScanSkinValue(skin, attrib, &id, prop)) {
        VisualStyleApplicator(props.display_descriptor_,
                              WB_ITEM_BACKGROUNDIMAGE, id, pseudo);
      }
    }
    return true;
  }

  if (prop == "border-color") {
    auto attribs = ExplodeValueWithoutSplittingParameters(value);

    for (const auto& attrib : attribs) {
      uint32_t dw = 0;
      if (std::sscanf(attrib.c_str(), "#%x", &dw) == 1) {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_BORDERCOLOR,
                              dw | 0xff000000, pseudo);
      } else if (attrib == "none") {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_BORDERCOLOR, 0,
                              pseudo);
      } else if (attrib.find("rgba(") == 0) {
        Color col;
        if (!ParseRGBA(attrib, &col)) {
          Log_Warn("[gui] CSS rgba() description invalid, skipping: {:s}",
                   attrib);
          continue;
        }
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_BORDERCOLOR,
                              col.argb(), pseudo);
      } else {
        Log_Warn("[gui] CSS border-color invalid, skipping: {:s}", attrib);
      }
    }
    return true;
  }

  if (prop == "opacity") {
    float dw = 0;
    std::string v(value);
    if (std::sscanf(v.c_str(), "%f", &dw) != 1 || std::isnan(dw)) {
      Log_Warn("[gui] CSS opacity invalid, skipping: {:s}", value);
      return true;
    }

    const uint32_t o =
        static_cast<uint32_t>(std::clamp(dw * 255.0f, 0.0f, 255.0f));
    VisualStyleApplicator(props.display_descriptor_, WB_ITEM_OPACITY,
                          static_cast<int32_t>(o * 0x01010101u), pseudo);
    return true;
  }

  if (prop.starts_with("scrollbar-")) {
    SkinElementId id = 0;

    if (prop == "scrollbar-up") {
      if (ScanSkinValue(skin, value, &id, prop)) {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_SCROLL_UP, id,
                              pseudo);
      }
      return true;
    }
    if (prop == "scrollbar-down") {
      if (ScanSkinValue(skin, value, &id, prop)) {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_SCROLL_DOWN,
                              id, pseudo);
      }
      return true;
    }
    if (prop == "scrollbar-left") {
      if (ScanSkinValue(skin, value, &id, prop)) {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_SCROLL_LEFT,
                              id, pseudo);
      }
      return true;
    }
    if (prop == "scrollbar-right") {
      if (ScanSkinValue(skin, value, &id, prop)) {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_SCROLL_RIGHT,
                              id, pseudo);
      }
      return true;
    }
    if (prop == "scrollbar-background-horizontal") {
      if (ScanSkinValue(skin, value, &id, prop)) {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_SCROLL_HBAR,
                              id, pseudo);
      }
      return true;
    }
    if (prop == "scrollbar-background-vertical") {
      if (ScanSkinValue(skin, value, &id, prop)) {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_SCROLL_VBAR,
                              id, pseudo);
      }
      return true;
    }
    if (prop == "scrollbar-thumb-horizontal") {
      if (ScanSkinValue(skin, value, &id, prop)) {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_SCROLL_HTHUMB,
                              id, pseudo);
      }
      return true;
    }
    if (prop == "scrollbar-thumb-vertical") {
      if (ScanSkinValue(skin, value, &id, prop)) {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_SCROLL_VTHUMB,
                              id, pseudo);
      }
      return true;
    }
  }

  if (InterpretFontString(props, prop, value, pseudo)) return true;

  return false;
}

bool InterpretFontString(CssPropertyBatch& props, std::string_view prop,
                         std::string_view value,
                         const std::vector<std::string>& pseudo) {
  if (prop == "font-color") {
    uint32_t dw = 0;
    std::string v(value);
    if (std::sscanf(v.c_str(), "#%x", &dw) == 1) {
      VisualStyleApplicator(props.display_descriptor_, WB_ITEM_FONTCOLOR,
                            dw | 0xff000000, pseudo);
      return true;
    }

    Color col;
    if (ParseRGBA(value, &col)) {
      VisualStyleApplicator(props.display_descriptor_, WB_ITEM_FONTCOLOR,
                            col.argb(), pseudo);
    }
    return true;
  }

  if (prop == "text-transform") {
    if (value == "none") {
      VisualStyleApplicator(props.display_descriptor_, WB_ITEM_TEXTTRANSFORM,
                            static_cast<int32_t>(TextTransform::WBTT_NONE),
                            pseudo);
    }
    if (value == "capitalize") {
      VisualStyleApplicator(
          props.display_descriptor_, WB_ITEM_TEXTTRANSFORM,
          static_cast<int32_t>(TextTransform::WBTT_CAPITALIZE), pseudo);
    }
    if (value == "uppercase") {
      VisualStyleApplicator(props.display_descriptor_, WB_ITEM_TEXTTRANSFORM,
                            static_cast<int32_t>(TextTransform::WBTT_UPPERCASE),
                            pseudo);
    }
    if (value == "lowercase") {
      VisualStyleApplicator(props.display_descriptor_, WB_ITEM_TEXTTRANSFORM,
                            static_cast<int32_t>(TextTransform::WBTT_LOWERCASE),
                            pseudo);
    }
    return true;
  }

  if (prop == "font") {
    auto attribs = ExplodeValueWithoutSplittingParameters(value);

    for (const auto& attrib : attribs) {
      uint32_t dw = 0;
      if (std::sscanf(attrib.c_str(), "#%x", &dw) == 1) {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_FONTCOLOR,
                              dw | 0xff000000, pseudo);
        continue;
      }

      Color col;
      if (ParseRGBA(attrib, &col)) {
        VisualStyleApplicator(props.display_descriptor_, WB_ITEM_FONTCOLOR,
                              col.argb(), pseudo);
        continue;
      }

      FontStyleApplicator(props, pseudo, attrib);
    }
    return true;
  }

  if (prop == "font-family") {
    FontStyleApplicator(props, pseudo, value);
    return true;
  }

  if (prop == "text-align") {
    if (HasNonNormalStatePseudo(pseudo) || HasUnknownPseudo(pseudo)) {
      return false;
    }
    if (value == "left") props.text_align_x_ = TextAlignmentX::WBTA_LEFT;
    if (value == "center") props.text_align_x_ = TextAlignmentX::WBTA_CENTERX;
    if (value == "right") props.text_align_x_ = TextAlignmentX::WBTA_RIGHT;
    return true;
  }

  if (prop == "vertical-align") {
    if (HasNonNormalStatePseudo(pseudo) || HasUnknownPseudo(pseudo)) {
      return false;
    }
    if (value == "top") props.text_align_y_ = TextAlignmentY::WBTA_TOP;
    if (value == "middle") props.text_align_y_ = TextAlignmentY::WBTA_CENTERY;
    if (value == "bottom") props.text_align_y_ = TextAlignmentY::WBTA_BOTTOM;
    return true;
  }

  return false;
}

}  // namespace gui
