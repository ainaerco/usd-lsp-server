#include "syntax.hpp"
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>

static std::string readFile(const std::string& path)
{
    std::ifstream f(path);
    if(!f)
        return {};
    std::ostringstream os;
    os << f.rdbuf();
    return os.str();
}

TEST(Syntax, ValidUsda_ParseFixture)
{
    std::string text = readFile("fixtures/simple.usda");
    ASSERT_FALSE(text.empty()) << "fixtures/simple.usda should be readable";
    UsdParseResult result = parseUsda(text);
    EXPECT_TRUE(result.valid()) << "valid USDA should parse successfully";
    EXPECT_EQ(result.rootType(), "module") << "root node type should be module";
}

TEST(Syntax, ValidUsda_RootHasPrimChildren)
{
    std::string text = readFile("fixtures/simple.usda");
    ASSERT_FALSE(text.empty());
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    EXPECT_GT(result.rootChildCount(), 0u) << "root should have at least one child";
    EXPECT_TRUE(result.hasRootDescendantOfType("prim_definition"))
        << "tree should contain a prim_definition node (def \"Root\" ...)";
}

TEST(Syntax, InvalidInput_NoCrash_ReturnsTree)
{
    std::string text = "def \"unclosed {";
    UsdParseResult result = parseUsda(text);
    EXPECT_TRUE(result.valid())
        << "tree-sitter returns a tree even for invalid input (possibly with ERROR nodes)";
    if(result.valid())
        EXPECT_TRUE(result.hasErrorNode()) << "invalid input should produce ERROR node(s)";
}

TEST(Syntax, EmptyInput_NoCrash_DefinedBehavior)
{
    UsdParseResult result = parseUsda("");
    EXPECT_TRUE(result.valid()) << "empty input should still produce a valid tree";
    if(result.valid())
    {
        EXPECT_EQ(result.rootType(), "module");
        EXPECT_EQ(result.rootChildCount(), 0u);
    }
}
