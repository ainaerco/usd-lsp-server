#include "symbol.hpp"
#include <gtest/gtest.h>

TEST(PrimSymbol, DefaultConstruction)
{
    PrimSymbol sym;
    EXPECT_TRUE(sym.primPath().empty());
    EXPECT_TRUE(sym.file().empty());
    EXPECT_EQ(sym.range().startLine, 0);
}

TEST(PrimSymbol, Constructor)
{
    TextRange range{1, 0, 5, 10};
    PrimSymbol sym("/World/Char", "scene.usda", range);
    EXPECT_EQ(sym.primPath(), "/World/Char");
    EXPECT_EQ(sym.file(), "scene.usda");
    EXPECT_EQ(sym.range().startLine, 1);
    EXPECT_EQ(sym.range().endColumn, 10);
}

TEST(PrimSymbol, Setters)
{
    PrimSymbol sym;
    sym.setPrimPath("/Looks/Wood");
    sym.setFile("looks.usda");
    sym.setRange({2, 4, 2, 20});
    EXPECT_EQ(sym.primPath(), "/Looks/Wood");
    EXPECT_EQ(sym.file(), "looks.usda");
    EXPECT_EQ(sym.range().startColumn, 4);
    EXPECT_EQ(sym.range().endColumn, 20);
}

TEST(PrimSymbol, AppliedAPISchemas_DefaultEmpty)
{
    PrimSymbol sym;
    EXPECT_TRUE(sym.appliedAPISchemas().empty());
}

TEST(PrimSymbol, AppliedAPISchemas_Setter)
{
    PrimSymbol sym;
    sym.setAppliedAPISchemas({"GeomModelAPI", "ModelAPI"});
    ASSERT_EQ(sym.appliedAPISchemas().size(), 2u);
    EXPECT_EQ(sym.appliedAPISchemas()[0], "GeomModelAPI");
    EXPECT_EQ(sym.appliedAPISchemas()[1], "ModelAPI");
}
