#pragma once

#include "symbol.hpp"
#include "text_utils.hpp"
#include <vector>

/** LSP Color (red, green, blue, alpha in [0, 1]). */
struct LspColor
{
    double red = 0;
    double green = 0;
    double blue = 0;
    double alpha = 1;
};

/** Color location for documentColor: range in document + normalized color. */
struct ColorInfo
{
    TextRange range;
    LspColor color;
};

/** Presentation option for colorPresentation: label + edit to apply. */
struct ColorPresentation
{
    std::string label;
    TextEdit textEdit;
};

/** Collect all color3f/color4f default values in the document (no time samples, no arrays). */
std::vector<ColorInfo> getDocumentColors(const DocumentSymbols& symbols, const std::string& text);

/**
 * Return presentation(s) for a chosen color so the client can replace the range.
 * Returns one USDA-format option: (r, g, b) when alpha is 1, else (r, g, b, a).
 */
std::vector<ColorPresentation> getColorPresentations(const LspColor& color, const TextRange& range);
