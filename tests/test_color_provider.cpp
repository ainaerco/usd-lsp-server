#include "color_provider.hpp"
#include "document.hpp"
#include <cmath>
#include <gtest/gtest.h>

TEST(ColorProvider, DocumentColors_Color3fAndColor4f)
{
    const char* usda = R"usda(
#usda 1.0
def "Root"
{
    color3f inputs:diffuseColor = (1, 0, 0)
    color4f inputs:opacity = (0, 1, 0.5, 0.8)
}
)usda";
    Document doc(usda, "scene.usda");
    doc.getParseResult();
    DocumentSymbols symbols = doc.getSymbols();
    std::vector<ColorInfo> colors = getDocumentColors(symbols, doc.text());
    ASSERT_EQ(colors.size(), 2u);

    EXPECT_EQ(colors[0].color.red, 1.0);
    EXPECT_EQ(colors[0].color.green, 0.0);
    EXPECT_EQ(colors[0].color.blue, 0.0);
    EXPECT_EQ(colors[0].color.alpha, 1.0);
    EXPECT_EQ(colors[0].range.startLine, 4);

    EXPECT_EQ(colors[1].color.red, 0.0);
    EXPECT_EQ(colors[1].color.green, 1.0);
    EXPECT_EQ(colors[1].color.blue, 0.5);
    EXPECT_EQ(colors[1].color.alpha, 0.8);
    EXPECT_EQ(colors[1].range.startLine, 5);
}

TEST(ColorProvider, DocumentColors_NoColorAttributes)
{
    const char* usda = R"usda(
def "Root"
{
    float radius = 1.0
    token name = "foo"
}
)usda";
    Document doc(usda, "scene.usda");
    doc.getParseResult();
    DocumentSymbols symbols = doc.getSymbols();
    std::vector<ColorInfo> colors = getDocumentColors(symbols, doc.text());
    EXPECT_TRUE(colors.empty());
}

TEST(ColorProvider, DocumentColors_InvalidTupleSkipped)
{
    const char* usda = R"usda(
def "Root"
{
    color3f bad = (1, 2, 3, 4, 5)
    color3f good = (0.5, 0.5, 0.5)
}
)usda";
    Document doc(usda, "scene.usda");
    doc.getParseResult();
    DocumentSymbols symbols = doc.getSymbols();
    std::vector<ColorInfo> colors = getDocumentColors(symbols, doc.text());
    ASSERT_EQ(colors.size(), 1u);
    EXPECT_DOUBLE_EQ(colors[0].color.red, 0.5);
    EXPECT_DOUBLE_EQ(colors[0].color.green, 0.5);
    EXPECT_DOUBLE_EQ(colors[0].color.blue, 0.5);
    EXPECT_DOUBLE_EQ(colors[0].color.alpha, 1.0);
}

TEST(ColorProvider, ColorPresentation_ThreeComponents)
{
    LspColor color;
    color.red = 1.0;
    color.green = 0.5;
    color.blue = 0.0;
    color.alpha = 1.0;
    TextRange range;
    range.startLine = 2;
    range.startColumn = 25;
    range.endLine = 2;
    range.endColumn = 36;
    std::vector<ColorPresentation> pres = getColorPresentations(color, range);
    ASSERT_EQ(pres.size(), 1u);
    EXPECT_TRUE(pres[0].label.find("1") != std::string::npos);
    EXPECT_TRUE(pres[0].label.find("0.5") != std::string::npos);
    EXPECT_TRUE(pres[0].label.find("0") != std::string::npos);
    EXPECT_EQ(pres[0].textEdit.startLine, 2);
    EXPECT_EQ(pres[0].textEdit.startColumn, 25);
    EXPECT_EQ(pres[0].textEdit.endLine, 2);
    EXPECT_EQ(pres[0].textEdit.endColumn, 36);
    EXPECT_EQ(pres[0].textEdit.newText, pres[0].label);
}

TEST(ColorProvider, ColorPresentation_FourComponents)
{
    LspColor color;
    color.red = 0.0;
    color.green = 1.0;
    color.blue = 0.5;
    color.alpha = 0.75;
    TextRange range;
    range.startLine = 0;
    range.startColumn = 0;
    range.endLine = 0;
    range.endColumn = 20;
    std::vector<ColorPresentation> pres = getColorPresentations(color, range);
    ASSERT_EQ(pres.size(), 1u);
    EXPECT_TRUE(pres[0].label.find("0.75") != std::string::npos);
    EXPECT_EQ(pres[0].textEdit.newText, pres[0].label);
}
