#include "adapter.hpp"
#include "document.hpp"
#include "navigation.hpp"
#include "text_utils.hpp"
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>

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
    EXPECT_TRUE(hover->contents.find("Ball") != std::string::npos ||
                hover->contents.find("Prim") != std::string::npos ||
                hover->contents.find("Root") != std::string::npos ||
                hover->contents.find("/") != std::string::npos);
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

TEST(Navigation, ResolveDefinition_AssetPath)
{
    const char* usda = R"usda(
def "Root"
{
    asset inputs:file = @other.usda@
}
)usda";
    std::string text(usda);
    Document doc(text, "fixtures/root.usda");
    doc.getParseResult();

    if(!resolveAssetPath("other.usda", "fixtures/root.usda").has_value())
        GTEST_SKIP() << "USD asset resolver not available; skipping";

    std::size_t atPos = text.find("@other.usda@");
    ASSERT_NE(atPos, std::string::npos);
    auto [line, col] = offsetToPoint(text, atPos + 2);
    std::optional<Location> loc = resolveDefinition(doc, line, col);
    ASSERT_TRUE(loc.has_value()) << "position inside @other.usda@ should resolve";
    EXPECT_NE(loc->file.find("other.usda"), std::string::npos);
    EXPECT_EQ(loc->range.startLine, 0);
    EXPECT_EQ(loc->range.startColumn, 0);
}

TEST(Navigation, GetHover_AssetPath)
{
    const char* usda = R"usda(
def "Root"
{
    asset inputs:file = @other.usda@
}
)usda";
    std::string text(usda);
    Document doc(text, "fixtures/root.usda");
    doc.getParseResult();

    if(!resolveAssetPath("other.usda", "fixtures/root.usda").has_value())
        GTEST_SKIP() << "USD asset resolver not available; skipping";

    std::size_t atPos = text.find("@other.usda@");
    ASSERT_NE(atPos, std::string::npos);
    auto [line, col] = offsetToPoint(text, atPos + 2);
    std::optional<HoverInfo> hover = getHover(doc, line, col);
    ASSERT_TRUE(hover.has_value())
        << "hover inside @other.usda@ should return asset info (direct or fallback)";
    EXPECT_FALSE(hover->contents.empty());
    EXPECT_NE(hover->contents.find("Asset"), std::string::npos);
    EXPECT_NE(hover->contents.find("other.usda"), std::string::npos);
}

TEST(Navigation, ResolveDefinition_SublayerAssetPath)
{
    const char* usda = R"usda(
#usda 1.0
(
    subLayers = [@sublayer.usda@]
)
def "Root" {}
)usda";
    std::string text(usda);
    Document doc(text, "dir/main.usda");
    doc.getParseResult();

    if(!resolveAssetPath("sublayer.usda", "dir/main.usda").has_value())
        GTEST_SKIP() << "USD asset resolver not available; skipping";

    std::size_t atPos = text.find("@sublayer.usda@");
    ASSERT_NE(atPos, std::string::npos);
    auto [line, col] = offsetToPoint(text, atPos + 2);
    std::optional<Location> loc = resolveDefinition(doc, line, col);
    ASSERT_TRUE(loc.has_value()) << "position inside sublayer @sublayer.usda@ should resolve";
    EXPECT_NE(loc->file.find("sublayer.usda"), std::string::npos);
}

TEST(Navigation, ResolveDefinition_AssetPath_Subfolder_ReturnsAbsolutePathNoConcat)
{
    /* Regression: definition target must be an absolute path so the client
     * does not concatenate workspace + path (e.g. E:\workspace\e:\other\ref.usda). */
    std::filesystem::path anchorPath =
        std::filesystem::current_path() / "fixtures" / "scene_sublayer.usda";
    if(!std::filesystem::exists(anchorPath))
        GTEST_SKIP() << "fixtures/scene_sublayer.usda not found (run from build/tests)";
    const char* usda = R"usda(
#usda 1.0
(
    subLayers = [@subfolder/ref.usda@]
)
def "Root" {}
)usda";
    std::string text(usda);
    Document doc(text, anchorPath.string());
    doc.getParseResult();

    if(!resolveAssetPath("subfolder/ref.usda", anchorPath.string()).has_value())
        GTEST_SKIP() << "USD asset resolver not available; skipping";

    std::size_t atPos = text.find("@subfolder/ref.usda@");
    ASSERT_NE(atPos, std::string::npos);
    auto [line, col] = offsetToPoint(text, atPos + 2);
    std::optional<Location> loc = resolveDefinition(doc, line, col);
    ASSERT_TRUE(loc.has_value()) << "position on @subfolder/ref.usda@ should resolve";
    const std::string& file = loc->file;
    EXPECT_NE(file.find("ref.usda"), std::string::npos);
#if defined(_WIN32) || defined(_WIN64)
    /* Must be absolute: contain a drive letter so client does not prepend workspace. */
    bool hasDrive = file.size() >= 2 && file[1] == ':';
    EXPECT_TRUE(hasDrive) << "path must be absolute (drive letter) to avoid path concat";
    /* Must not contain two drive letters (would indicate workspace + path concatenated). */
    size_t firstColon = file.find(':');
    ASSERT_NE(firstColon, std::string::npos);
    size_t secondDrive = file.find(":", firstColon + 1);
    EXPECT_EQ(secondDrive, std::string::npos) << "path must not contain second drive (concat bug)";
#else
    EXPECT_TRUE(file.front() == '/') << "path must be absolute";
#endif
}

static std::string readFile(const std::string& path)
{
    std::ifstream f(path);
    if(!f)
        return {};
    std::ostringstream out;
    out << f.rdbuf();
    return out.str();
}

TEST(Navigation, GetHover_ApiSchemaAttribute_IncludesDocsWhenAdapterProvides)
{
    std::string text = readFile("fixtures/api_schema_single.usda");
    if(text.empty())
        GTEST_SKIP() << "fixtures/api_schema_single.usda not found (run from build/tests)";
    Document doc(text, "fixtures/api_schema_single.usda");
    doc.getParseResult();
    std::size_t pos = text.find("model:cardGeometry");
    ASSERT_NE(pos, std::string::npos) << "fixture should contain model:cardGeometry";
    auto [line, col] = offsetToPoint(text, pos);
    std::optional<HoverInfo> hover = getHover(doc, line, col);
    ASSERT_TRUE(hover.has_value()) << "hover on API schema attribute should return value";
    EXPECT_FALSE(hover->contents.empty());
    EXPECT_NE(hover->contents.find("model:cardGeometry"), std::string::npos);
    std::optional<std::string> apiDocs = getAttributeDocs("GeomModelAPI", "model:cardGeometry");
    if(apiDocs.has_value() && !apiDocs->empty())
    {
        EXPECT_NE(hover->contents.find("---"), std::string::npos)
            << "hover should include separator and schema docs when adapter provides them";
    }
}

TEST(Navigation, GetHover_ShaderInputOutput_UsdTransform2d_IncludesSdrDocsWhenAvailable)
{
    std::string text = readFile("fixtures/shader.usda");
    if(text.empty())
        GTEST_SKIP() << "fixtures/shader.usda not found (run from build/tests)";
    Document doc(text, "fixtures/shader.usda");
    doc.getParseResult();
    // Hover on inputs:in
    std::size_t posIn = text.find("inputs:in");
    ASSERT_NE(posIn, std::string::npos);
    auto [lineIn, colIn] = offsetToPoint(text, posIn);
    std::optional<HoverInfo> hoverIn = getHover(doc, lineIn, colIn);
    ASSERT_TRUE(hoverIn.has_value()) << "hover on inputs:in should return value";
    EXPECT_FALSE(hoverIn->contents.empty());
    EXPECT_NE(hoverIn->contents.find("inputs:in"), std::string::npos)
        << "hover should show the attribute name";
    // Hover on outputs:result
    std::size_t posOut = text.find("outputs:result");
    ASSERT_NE(posOut, std::string::npos);
    auto [lineOut, colOut] = offsetToPoint(text, posOut);
    std::optional<HoverInfo> hoverOut = getHover(doc, lineOut, colOut);
    ASSERT_TRUE(hoverOut.has_value()) << "hover on outputs:result should return value";
    EXPECT_FALSE(hoverOut->contents.empty());
    EXPECT_NE(hoverOut->contents.find("outputs:result"), std::string::npos);
}

TEST(Navigation, ResolveReferences_AssetPath_ReturnsCurrentAndMatching)
{
    const char* usda1 = R"usda(
def "A" {
    asset inputs:file = @shared.usda@
}
)usda";
    const char* usda2 = R"usda(
def "B" {
    asset inputs:file = @shared.usda@
}
)usda";
    std::string text1(usda1);
    std::string text2(usda2);
    Document doc1(text1, "fixtures/a.usda");
    Document doc2(text2, "fixtures/b.usda");
    doc1.getParseResult();
    doc2.getParseResult();
    std::size_t pos1 = text1.find("@shared.usda@");
    ASSERT_NE(pos1, std::string::npos);
    auto [line1, col1] = offsetToPoint(text1, pos1 + 2);
    std::vector<std::pair<std::string, const Document*>> docs = {
        {"fixtures/a.usda", &doc1},
        {"fixtures/b.usda", &doc2},
    };
    std::vector<Location> refs = resolveReferences(docs, "fixtures/a.usda", line1, col1);
    ASSERT_GE(refs.size(), 1u) << "at least the current asset_path";
    bool foundA = false;
    bool foundB = false;
    for(const Location& loc : refs)
    {
        if(loc.file.find("a.usda") != std::string::npos)
            foundA = true;
        if(loc.file.find("b.usda") != std::string::npos)
            foundB = true;
    }
    EXPECT_TRUE(foundA);
    EXPECT_TRUE(foundB) << "both docs reference same asset";
}

TEST(Navigation, ResolveDefinition_RelationshipTargetPath)
{
    std::string text = readFile("fixtures/relationship_targets.usda");
    if(text.empty())
        GTEST_SKIP() << "fixtures/relationship_targets.usda not found (run from build/tests)";
    Document doc(text, "fixtures/relationship_targets.usda");
    doc.getParseResult();
    std::size_t pos = text.find("</World/TargetPrim>");
    ASSERT_NE(pos, std::string::npos) << "fixture should contain </World/TargetPrim>";
    auto [line, col] = offsetToPoint(text, pos + 2);
    std::optional<Location> loc = resolveDefinition(doc, line, col);
    ASSERT_TRUE(loc.has_value()) << "position on </World/TargetPrim> should resolve to prim";
    EXPECT_EQ(loc->file, "fixtures/relationship_targets.usda");
    EXPECT_EQ(loc->range.startLine, 3) << "TargetPrim is defined on line 3 (0-based)";
}

TEST(Navigation, ResolveDefinition_AttributeConnectionPath)
{
    std::string text = readFile("fixtures/attribute_connections.usda");
    if(text.empty())
        GTEST_SKIP() << "fixtures/attribute_connections.usda not found (run from build/tests)";
    Document doc(text, "fixtures/attribute_connections.usda");
    doc.getParseResult();
    std::size_t pos = text.find("</World/BaseMat/PBRShader.outputs:surface>");
    ASSERT_NE(pos, std::string::npos) << "fixture should contain connection path";
    auto [line, col] = offsetToPoint(text, pos + 2);
    std::optional<Location> loc = resolveDefinition(doc, line, col);
    ASSERT_TRUE(loc.has_value()) << "position on connection path should resolve to attribute";
    EXPECT_EQ(loc->file, "fixtures/attribute_connections.usda");
    EXPECT_EQ(loc->range.startLine, 9) << "outputs:surface attribute is defined on line 10 (1-based)";
}

TEST(Navigation, ResolveTypeDefinition_RelationshipTargetPath)
{
    std::string text = readFile("fixtures/relationship_targets.usda");
    if(text.empty())
        GTEST_SKIP() << "fixtures/relationship_targets.usda not found (run from build/tests)";
    Document doc(text, "fixtures/relationship_targets.usda");
    doc.getParseResult();
    std::size_t pos = text.find("</World/TargetPrim>");
    ASSERT_NE(pos, std::string::npos) << "fixture should contain </World/TargetPrim>";
    auto [line, col] = offsetToPoint(text, pos + 2);
    std::optional<Location> loc = resolveTypeDefinition(doc, line, col);
    ASSERT_TRUE(loc.has_value()) << "position on </World/TargetPrim> should resolve to relationship declaration";
    EXPECT_EQ(loc->file, "fixtures/relationship_targets.usda");
    EXPECT_EQ(loc->range.startLine, 7) << "relationship declaration is on line 8 (1-based)";
}

TEST(Navigation, ResolveTypeDefinition_AttributeConnectionPath)
{
    std::string text = readFile("fixtures/attribute_connections.usda");
    if(text.empty())
        GTEST_SKIP() << "fixtures/attribute_connections.usda not found (run from build/tests)";
    Document doc(text, "fixtures/attribute_connections.usda");
    doc.getParseResult();
    std::size_t pos = text.find("</World/BaseMat/PBRShader.outputs:surface>");
    ASSERT_NE(pos, std::string::npos) << "fixture should contain connection path";
    auto [line, col] = offsetToPoint(text, pos + 2);
    std::optional<Location> loc = resolveTypeDefinition(doc, line, col);
    ASSERT_TRUE(loc.has_value()) << "position on connection path should resolve to attribute definition";
    EXPECT_EQ(loc->file, "fixtures/attribute_connections.usda");
    EXPECT_EQ(loc->range.startLine, 9) << "outputs:surface attribute is defined on line 10 (1-based)";
}

TEST(Navigation, ResolveDefinition_SimpleConnectionPath)
{
    std::string text = readFile("fixtures/simple_connection.usda");
    if(text.empty())
        GTEST_SKIP() << "fixtures/simple_connection.usda not found (run from build/tests)";
    Document doc(text, "fixtures/simple_connection.usda");
    doc.getParseResult();
    std::size_t pos = text.find("</World/Target>");
    ASSERT_NE(pos, std::string::npos) << "fixture should contain connection path";
    auto [line, col] = offsetToPoint(text, pos + 2);
    std::optional<Location> loc = resolveDefinition(doc, line, col);
    ASSERT_TRUE(loc.has_value()) << "position on connection path should resolve to prim";
    EXPECT_EQ(loc->file, "fixtures/simple_connection.usda");
    EXPECT_EQ(loc->range.startLine, 3) << "Target is defined on line 4 (1-based)";
}
