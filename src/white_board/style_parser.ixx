module;

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/base/color.h"

export module whiteboard:style_parser;

import :font;
import :gui_item;
import :skin;

export namespace gui {

enum class ParsedDeclKind : uint8_t {
  kUnparsed = 0,
  kPosition,
  kDisplay,
  kFont,
};

struct SetPositionMetricOp {
  PositionType type = PositionType::WB_MARGIN_LEFT;
  bool auto_size = false;
  bool has_pixels = false;
  bool has_relative = false;
  float pixels = 0.0f;
  float relative = 0.0f;
};

struct SetBorderSideOp {
  // 0 = all, 1 = left, 2 = top, 3 = right, 4 = bottom
  uint8_t side = 0;
  int32_t pixels = 0;
};

struct SetVisualValueOp {
  ItemVisualComponent component = WB_ITEM_BACKGROUNDCOLOR;
  int32_t value = 0;
};

struct SetSkinVisualOp {
  ItemVisualComponent component = WB_ITEM_BACKGROUNDIMAGE;
  std::string skin_name;
};

struct SetFontFamilyOp {
  std::string font_name;
};

struct SetTextAlignXOp {
  TextAlignmentX align = TextAlignmentX::WBTA_CENTERX;
};

struct SetTextAlignYOp {
  TextAlignmentY align = TextAlignmentY::WBTA_CENTERY;
};

using ParsedStyleOp =
    std::variant<SetPositionMetricOp, SetBorderSideOp, SetVisualValueOp,
                 SetSkinVisualOp, SetFontFamilyOp, SetTextAlignXOp,
                 SetTextAlignYOp>;

struct ParsedDeclaration {
  std::string name;
  std::string value;
  ParsedDeclKind kind = ParsedDeclKind::kUnparsed;
  bool rejects_state_pseudo = false;
  std::vector<ParsedStyleOp> ops;
};

bool IsStatePseudo(std::string_view p);
bool IsSubElementPseudo(std::string_view p);
bool HasNonNormalStatePseudo(const std::vector<std::string>& pseudo);
bool HasUnknownPseudo(const std::vector<std::string>& pseudo);

std::vector<std::string> ExplodeValueWithoutSplittingParameters(
    std::string_view str);
bool ParseRGBA(std::string_view description, Color* output);
bool ScanPXValue(std::string_view value, int32_t* result,
                 std::string_view prop_name);
bool ScanSkinValue(Skin* skin, std::string_view value, SkinElementId* result,
                   std::string_view prop_name);

void PositionApplicator(PositionDescriptor& pos, PositionType type,
                        std::string_view value);
void VisualStyleApplicator(DisplayProperties& desc,
                           ItemVisualComponent target_component, int32_t value,
                           const std::vector<std::string>& pseudo);
void FontStyleApplicator(CssPropertyBatch& desc,
                         const std::vector<std::string>& pseudo,
                         std::string_view name);

ParsedDeclaration ParseStyleDeclaration(std::string_view prop,
                                        std::string_view value);
bool ApplyParsedDeclaration(CssPropertyBatch& props, Skin* skin,
                            const ParsedDeclaration& decl,
                            const std::vector<std::string>& pseudo);

bool InterpretPositionString(CssPropertyBatch& props, std::string_view prop,
                             std::string_view value,
                             const std::vector<std::string>& pseudo);
bool InterpretDisplayString(CssPropertyBatch& props, Skin* skin,
                            std::string_view prop, std::string_view value,
                            const std::vector<std::string>& pseudo);
bool InterpretFontString(CssPropertyBatch& props, std::string_view prop,
                         std::string_view value,
                         const std::vector<std::string>& pseudo);

}  // namespace gui
