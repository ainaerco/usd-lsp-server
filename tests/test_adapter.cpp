#include "adapter.hpp"
#include <gtest/gtest.h>

TEST(AdapterStub, ResolveAssetPath_ReturnsNullopt)
{
    EXPECT_FALSE(resolveAssetPath("@some/asset.usd@").has_value());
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
