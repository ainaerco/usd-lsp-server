#include "adapter.hpp"
#include <gtest/gtest.h>

TEST(AdapterUsd, GetSchemaDocs_Sphere_ReturnsValue)
{
    std::optional<std::string> docs = getSchemaDocs("Sphere");
    ASSERT_TRUE(docs.has_value()) << "Built-in UsdGeomSphere schema should be found";
    EXPECT_FALSE(docs->empty());
    EXPECT_NE(docs->find("Sphere"), std::string::npos);
}

TEST(AdapterUsd, GetAttributeDocs_SphereRadius_ReturnsValue)
{
    std::optional<std::string> docs = getAttributeDocs("Sphere", "radius");
    ASSERT_TRUE(docs.has_value()) << "Sphere.radius should be defined";
    EXPECT_FALSE(docs->empty());
    EXPECT_NE(docs->find("radius"), std::string::npos);
}

TEST(AdapterUsd, GetSchemaDocs_UnknownType_ReturnsNullopt)
{
    EXPECT_FALSE(getSchemaDocs("NonExistentSchemaTypeXYZ").has_value());
}

TEST(AdapterUsd, ResolveAssetPath_RelativePath_MayResolve)
{
    // Resolver may or may not resolve relative paths depending on context
    std::optional<std::string> resolved = resolveAssetPath("relative.usda");
    // Either nullopt or a non-empty path is acceptable
    if(resolved.has_value())
        EXPECT_FALSE(resolved->empty());
}

TEST(AdapterUsd, ListShaderNodeNames_QueriesSdrRegistry)
{
    // listShaderNodeNames() uses SdrRegistry (UsdShade). Real adapter always returns a vector
    // (possibly empty if no discovery plugins); stub returns nullopt.
    std::optional<std::vector<std::string>> names = listShaderNodeNames();
    ASSERT_TRUE(names.has_value()) << "Real adapter should return SdrRegistry shader names";
    for(const std::string& n : *names)
        EXPECT_FALSE(n.empty()) << "Shader node name should not be empty";
}
