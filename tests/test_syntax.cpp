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

TEST(Syntax, GetTokens_ReturnsNonEmpty)
{
    std::string text = readFile("fixtures/simple.usda");
    ASSERT_FALSE(text.empty());
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    std::vector<UsdToken> tokens = getTokens(result);
    EXPECT_FALSE(tokens.empty()) << "valid USDA should yield at least one token";
}

TEST(Syntax, GetTokens_ContainsKeywordAndString)
{
    std::string text = readFile("fixtures/simple.usda");
    ASSERT_FALSE(text.empty());
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    std::vector<UsdToken> tokens = getTokens(result);
    bool hasKeyword = false;
    bool hasString = false;
    for(const UsdToken& t : tokens)
    {
        if(t.type == "keyword")
            hasKeyword = true;
        if(t.type == "string")
            hasString = true;
    }
    EXPECT_TRUE(hasKeyword) << "tokens should include keyword (e.g. def)";
    EXPECT_TRUE(hasString) << "tokens should include string (e.g. \"Root\")";
}

TEST(Syntax, GetDiagnostics_ValidInput_NoErrors)
{
    std::string text = readFile("fixtures/simple.usda");
    ASSERT_FALSE(text.empty());
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    std::vector<UsdDiagnostic> diags = getDiagnostics(result, text);
    EXPECT_TRUE(diags.empty()) << "valid USDA should produce no parse-error diagnostics";
}

TEST(Syntax, GetDiagnostics_InvalidInput_HasError)
{
    std::string text = "def \"unclosed {";
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    ASSERT_TRUE(result.hasErrorNode());
    std::vector<UsdDiagnostic> diags = getDiagnostics(result, text);
    EXPECT_FALSE(diags.empty()) << "invalid input should produce at least one diagnostic";
    EXPECT_GE(diags[0].severity, 1);
    EXPECT_FALSE(diags[0].message.empty());
}

TEST(Syntax, ExtractSymbols_FromFixture)
{
    std::string text = readFile("fixtures/simple.usda");
    ASSERT_FALSE(text.empty());
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    DocumentSymbols syms = extractSymbols(result, text, "fixtures/simple.usda");
    EXPECT_GE(syms.prims.size(), 2u);
    EXPECT_GE(syms.properties.size(), 1u);
    bool hasRoot = false;
    for(const PrimSymbol& p : syms.prims)
    {
        if(p.primPath() == "/Root")
            hasRoot = true;
    }
    EXPECT_TRUE(hasRoot);
}

TEST(Syntax, ExtractSymbols_ApiSchemaSingle_ParsesAppliedSchemas)
{
    std::string text = readFile("fixtures/api_schema_single.usda");
    ASSERT_FALSE(text.empty())
        << "fixtures/api_schema_single.usda not found (run from build/tests)";
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    DocumentSymbols syms = extractSymbols(result, text, "fixtures/api_schema_single.usda");
    const PrimSymbol* scope = nullptr;
    for(const PrimSymbol& p : syms.prims)
    {
        if(p.primPath() == "/Scope")
        {
            scope = &p;
            break;
        }
    }
    ASSERT_NE(scope, nullptr) << "prim /Scope should be extracted";
    ASSERT_EQ(scope->appliedAPISchemas().size(), 1u) << "apiSchemas = [GeomModelAPI] should parse";
    EXPECT_EQ(scope->appliedAPISchemas()[0], "GeomModelAPI");
}

TEST(Syntax, ExtractSymbols_ApiSchemaMulti_ParsesMultipleSchemas)
{
    std::string text = readFile("fixtures/api_schema_multi.usda");
    ASSERT_FALSE(text.empty()) << "fixtures/api_schema_multi.usda not found (run from build/tests)";
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    DocumentSymbols syms = extractSymbols(result, text, "fixtures/api_schema_multi.usda");
    const PrimSymbol* world = nullptr;
    for(const PrimSymbol& p : syms.prims)
    {
        if(p.primPath() == "/World")
        {
            world = &p;
            break;
        }
    }
    ASSERT_NE(world, nullptr);
    ASSERT_EQ(world->appliedAPISchemas().size(), 2u);
    EXPECT_EQ(world->appliedAPISchemas()[0], "ModelAPI");
    EXPECT_EQ(world->appliedAPISchemas()[1], "GeomModelAPI");
}

TEST(Syntax, GetNodeAtOffset_ReturnsExpected)
{
    std::string text = "def \"Root\" {}";
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    std::size_t offsetDef = text.find("def");
    ASSERT_NE(offsetDef, std::string::npos);
    NodeAtOffset node = getNodeAtOffset(result, text, offsetDef);
    EXPECT_TRUE(node.valid());
    EXPECT_TRUE(node.nodeType == "identifier" || node.nodeType == "def")
        << "node type is " << node.nodeType;
    EXPECT_EQ(node.range.startLine, 0);
}

/** Token types in LSP semantic token legend (must match lsp.cpp g_semanticTokenTypes). */
static const char* const kSemanticTokenTypes[] =
    {"keyword", "comment", "string", "variable", "type", "number", "property"};

TEST(Syntax, GetTokens_TypesInLegend)
{
    std::string text = readFile("fixtures/simple.usda");
    if(text.empty())
        text = readFile("fixtures/with_relationship.usda");
    ASSERT_FALSE(text.empty()) << "need a fixture with tokens";
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    std::vector<UsdToken> tokens = getTokens(result);
    for(const UsdToken& t : tokens)
    {
        bool inLegend = false;
        for(const char* legendType : kSemanticTokenTypes)
        {
            if(t.type == legendType)
            {
                inLegend = true;
                break;
            }
        }
        EXPECT_TRUE(inLegend) << "token type \"" << t.type
                              << "\" must be in LSP semantic token legend";
    }
}

TEST(Syntax, GetAssetPathNodes_FindsAssetPathInAttribute)
{
    std::string text = R"usda(
def "Root"
{
    asset inputs:file = @other.usda@
}
)usda";
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    std::vector<std::pair<TextRange, std::string>> nodes = getAssetPathNodes(result, text);
    EXPECT_GE(nodes.size(), 1u) << "should find at least one asset_path node";
    if(!nodes.empty())
        EXPECT_EQ(nodes[0].second, "other.usda");
}

TEST(Syntax, GetTokens_SingleLineRanges)
{
    std::string text = readFile("fixtures/simple.usda");
    ASSERT_FALSE(text.empty());
    UsdParseResult result = parseUsda(text);
    ASSERT_TRUE(result.valid());
    std::vector<UsdToken> tokens = getTokens(result);
    for(const UsdToken& t : tokens)
    {
        EXPECT_EQ(t.range.startLine, t.range.endLine)
            << "LSP semantic tokens are single-line; token type " << t.type
            << " must not span lines";
    }
}
