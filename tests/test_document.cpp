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
