module;

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "src/base/color.h"

export module whiteboard:style_parser;

import :gui_item;
import :skin;

export namespace gui {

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
