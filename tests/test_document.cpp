#include "document.hpp"
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>

TEST(Document, DefaultConstruction)
{
    Document doc;
    EXPECT_TRUE(doc.text().empty());
    EXPECT_TRUE(doc.path().empty());
}

TEST(Document, Constructor)
{
    Document doc("def \"Root\" {}", "/scene.usda");
    EXPECT_EQ(doc.text(), "def \"Root\" {}");
    EXPECT_EQ(doc.path(), "/scene.usda");
}

TEST(Document, CreateFromPath)
{
    Document doc = Document::createFromPath("/workspace/asset.usda");
    EXPECT_TRUE(doc.text().empty());
    EXPECT_EQ(doc.path(), "/workspace/asset.usda");
}

TEST(Document, Setters)
{
    Document doc;
    doc.setText("over \"Cam\" {}");
    doc.setPath("cam.usda");
    EXPECT_EQ(doc.text(), "over \"Cam\" {}");
    EXPECT_EQ(doc.path(), "cam.usda");
}

TEST(Document, GetParseResult_LazyParse)
{
    Document doc("def \"Root\" { }", "/x.usda");
    const UsdParseResult& result = doc.getParseResult();
    EXPECT_TRUE(result.valid());
    EXPECT_EQ(result.rootType(), "module");
    EXPECT_TRUE(result.hasRootDescendantOfType("prim_definition"));
}

TEST(Document, ApplyEdits_IncrementalParse)
{
    std::ifstream f("fixtures/simple.usda");
    ASSERT_TRUE(f) << "fixtures/simple.usda should be readable";
    std::ostringstream os;
    os << f.rdbuf();
    std::string text = os.str();
    ASSERT_FALSE(text.empty());

    Document doc(text, "/scene.usda");
    const UsdParseResult& before = doc.getParseResult();
    ASSERT_TRUE(before.valid());
    EXPECT_TRUE(before.hasRootDescendantOfType("prim_definition"));

    /* Edit: change "Root" to "World" (line 1, columns 5-9 -> "World") */
    TextEdit edit;
    edit.startLine = 1;
    edit.startColumn = 5;
    edit.endLine = 1;
    edit.endColumn = 9;
    edit.newText = "World";
    doc.applyEdits({edit});

    EXPECT_TRUE(doc.text().find("def \"World\"") != std::string::npos);
    const UsdParseResult& after = doc.getParseResult();
    EXPECT_TRUE(after.valid());
    EXPECT_EQ(after.rootType(), "module");
    EXPECT_TRUE(after.hasRootDescendantOfType("prim_definition"));
}

static std::string readFile(const std::string& path)
{
    std::ifstream f(path);
    if(!f)
        return {};
    std::ostringstream os;
    os << f.rdbuf();
    return os.str();
}

TEST(Document, GetSymbols_FromFixture)
{
    std::string text = readFile("fixtures/simple.usda");
    ASSERT_FALSE(text.empty());
    Document doc(text, "fixtures/simple.usda");
    DocumentSymbols syms = doc.getSymbols();
    EXPECT_GE(syms.prims.size(), 2u) << "expect at least /Root and /Root/Ball";
    EXPECT_GE(syms.properties.size(), 1u) << "expect at least float radius";
    bool hasRoot = false;
    bool hasBall = false;
    for(const PrimSymbol& p : syms.prims)
    {
        if(p.primPath() == "/Root")
            hasRoot = true;
        if(p.primPath() == "/Root/Ball")
            hasBall = true;
    }
    EXPECT_TRUE(hasRoot) << "should have prim /Root";
    EXPECT_TRUE(hasBall) << "should have prim /Root/Ball";
    bool hasRadius = false;
    for(const PropertySymbol& prop : syms.properties)
    {
        if(prop.propertyName() == "radius" && prop.primPath() == "/Root/Ball")
            hasRadius = true;
    }
    EXPECT_TRUE(hasRadius) << "should have property radius on /Root/Ball";
}

TEST(Document, GetSymbols_FromFixtureWithRelationship)
{
    std::string text = readFile("fixtures/with_relationship.usda");
    ASSERT_FALSE(text.empty());
    Document doc(text, "fixtures/with_relationship.usda");
    DocumentSymbols syms = doc.getSymbols();
    EXPECT_GE(syms.relationships.size(), 1u) << "expect at least one relationship";
    bool hasBinding = false;
    for(const RelationshipSymbol& r : syms.relationships)
    {
        if(r.name() == "material:binding" && r.primPath() == "/World/Table")
            hasBinding = true;
    }
    EXPECT_TRUE(hasBinding) << "should have rel material:binding on /World/Table";
}
