#include "adapter.hpp"
#include <gtest/gtest.h>

TEST(AdapterStub, ResolveAssetPath_WithAnchor_ResolvesRelative)
{
    std::optional<std::string> resolved = resolveAssetPath("rel.usda", "/some/dir/file.usda");
    ASSERT_TRUE(resolved.has_value());
    EXPECT_NE(resolved->find("rel.usda"), std::string::npos);
    EXPECT_NE(resolved->find("some"), std::string::npos);
    EXPECT_NE(resolved->find("dir"), std::string::npos);
}

TEST(AdapterStub, ResolveAssetPath_EmptyPath_ReturnsNullopt)
{
    EXPECT_FALSE(resolveAssetPath("", "/any/anchor.usda").has_value());
}

TEST(AdapterStub, GetAssetInfo_WithAnchor_ReturnsResolvedString)
{
    const char* anchor = "/some/dir/file.usda";
    std::optional<std::string> resolved = resolveAssetPath("rel.usda", anchor);
    std::optional<std::string> info = getAssetInfo("rel.usda", anchor);
    ASSERT_TRUE(resolved.has_value());
    ASSERT_TRUE(info.has_value());
    // Stub builds asset info from resolved path only; must match resolveAssetPath
    EXPECT_EQ(*info, "Resolved: " + *resolved)
        << "getAssetInfo must return Resolved: <resolveAssetPath result>";
}

TEST(AdapterStub, GetAssetInfo_EmptyPath_ReturnsNullopt)
{
    EXPECT_FALSE(getAssetInfo("", "/any/anchor.usda").has_value());
}

TEST(AdapterStub, GetSchemaDocs_ReturnsNullopt)
{
    EXPECT_FALSE(getSchemaDocs("Sphere").has_value());
}

TEST(AdapterStub, GetAttributeDocs_ReturnsNullopt)
{
    EXPECT_FALSE(getAttributeDocs("Sphere", "radius").has_value());
}

TEST(AdapterStub, ListShaderNodeNames_ReturnsNullopt)
{
    EXPECT_FALSE(listShaderNodeNames().has_value());
}

TEST(AdapterStub, GetShaderPropertyDocs_ReturnsNullopt)
{
    EXPECT_FALSE(getShaderAttributeDocs("UsdPreviewSurface", "roughness").has_value());
}

TEST(AdapterStub, IsValidAppliedAPISchema_ReturnsNullopt)
{
    EXPECT_FALSE(isValidAppliedAPISchema("GeomModelAPI").has_value());
    EXPECT_FALSE(isValidAppliedAPISchema("UnknownAPI").has_value());
}
