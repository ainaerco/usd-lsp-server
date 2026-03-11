#include <gtest/gtest.h>
#include "document.hpp"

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
