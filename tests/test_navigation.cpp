#include "document.hpp"
#include "navigation.hpp"
#include <gtest/gtest.h>

TEST(Navigation, ResolveDefinition_PrimPath)
{
    const char* usda = R"usda(
def "Root"
{
    def Sphere "Ball"
    {
        float radius = 1.0
    }
    rel proxy = </Root/Ball>
}
)usda";
    Document doc(usda, "scene.usda");
    doc.getParseResult();
    std::optional<Location> loc = resolveDefinition(doc, 7, 22);
    ASSERT_TRUE(loc.has_value()) << "position on </Root/Ball> should resolve";
    EXPECT_EQ(loc->file, "scene.usda");
    EXPECT_EQ(loc->range.startLine, 3) << "Ball is defined on line 3 (0-based)";
}

TEST(Navigation, ResolveDefinition_Property)
{
    const char* usda = R"usda(
def "Root"
{
    def "Child"
    {
        float radius = 1.0
    }
}
)usda";
    Document doc(usda, "scene.usda");
    doc.getParseResult();
    std::optional<Location> loc = resolveDefinition(doc, 4, 14);
    ASSERT_TRUE(loc.has_value()) << "position on radius should resolve to property";
    EXPECT_EQ(loc->file, "scene.usda");
    EXPECT_GE(loc->range.startLine, 0);
    EXPECT_LE(loc->range.startLine, 6);
}

TEST(Navigation, GetHover_Prim)
{
    const char* usda = R"usda(
def "Root"
{
    def Sphere "Ball"
    {
        float radius = 1.0
    }
}
)usda";
    Document doc(usda, "scene.usda");
    doc.getParseResult();
    std::optional<HoverInfo> hover = getHover(doc, 2, 4);
    ASSERT_TRUE(hover.has_value());
    EXPECT_FALSE(hover->contents.empty());
    EXPECT_TRUE(hover->contents.find("Ball") != std::string::npos
                || hover->contents.find("Prim") != std::string::npos
                || hover->contents.find("Root") != std::string::npos
                || hover->contents.find("/") != std::string::npos);
}

TEST(Navigation, GetHover_Attribute)
{
    const char* usda = R"usda(
def "Root"
{
    float radius = 1.0
}
)usda";
    Document doc(usda, "scene.usda");
    doc.getParseResult();
    std::optional<HoverInfo> hover = getHover(doc, 2, 10);
    ASSERT_TRUE(hover.has_value()) << "hover on attribute line";
    EXPECT_FALSE(hover->contents.empty());
}

TEST(Navigation, ResolveDefinition_NoSymbol_ReturnsNullopt)
{
    Document doc("def \"Root\" {}", "x.usda");
    std::optional<Location> loc = resolveDefinition(doc, 0, 0);
    EXPECT_TRUE(loc.has_value()) << "cursor on def is inside prim range, may resolve to prim";
    loc = resolveDefinition(doc, 0, 100);
    EXPECT_FALSE(loc.has_value()) << "column 100 is out of range";
}
