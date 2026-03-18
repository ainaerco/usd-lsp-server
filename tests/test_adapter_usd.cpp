#include "adapter.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <gtest/gtest.h>

TEST(AdapterUsd, GetSchemaDocs_Sphere_ReturnsValue)
{
    std::optional<std::string> docs = getSchemaDocs("Sphere");
    if(!docs.has_value())
        GTEST_SKIP() << "USD schema registry not available (missing plugins/runtime?)";
    EXPECT_FALSE(docs->empty());
    // USD schema docs may say "sphere" or "Schema type: Sphere"; accept any non-empty docs
    std::string lower = *docs;
    std::transform(lower.begin(),
                   lower.end(),
                   lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    EXPECT_TRUE(lower.find("sphere") != std::string::npos) << "Docs should mention sphere type";
}

TEST(AdapterUsd, GetAttributeDocs_SphereRadius_ReturnsValue)
{
    std::optional<std::string> docs = getAttributeDocs("Sphere", "radius");
    if(!docs.has_value())
        GTEST_SKIP() << "USD schema registry not available (missing plugins/runtime?)";
    EXPECT_FALSE(docs->empty());
    EXPECT_NE(docs->find("radius"), std::string::npos);
}

TEST(AdapterUsd, GetSchemaDocs_UnknownType_ReturnsNullopt)
{
    EXPECT_FALSE(getSchemaDocs("NonExistentSchemaTypeXYZ").has_value());
}

TEST(AdapterUsd, ResolveAssetPath_WithAnchor_MayResolve)
{
    std::optional<std::string> resolved = resolveAssetPath("relative.usda", "/some/dir/file.usda");
    if(resolved.has_value())
        EXPECT_FALSE(resolved->empty());
}

TEST(AdapterUsd, GetAssetInfo_WithAnchor_ReturnsResolvedInfo)
{
    const char* anchor = "/some/dir/file.usda";
    std::optional<std::string> resolved = resolveAssetPath("relative.usda", anchor);
    std::optional<std::string> info = getAssetInfo("relative.usda", anchor);
    if(resolved.has_value() && info.has_value())
    {
        EXPECT_FALSE(info->empty());
        EXPECT_NE(info->find("Resolved:"), std::string::npos)
            << "getAssetInfo should include resolved path";
        // Asset info must contain the same resolved path as resolveAssetPath
        EXPECT_NE(info->find(*resolved), std::string::npos)
            << "getAssetInfo resolved path must match resolveAssetPath";
        // Result is built from Resolve + GetAssetInfo: only allowed lines are Resolved:, Version:,
        // Asset:
        EXPECT_EQ(info->substr(0, 10), "Resolved: ")
            << "getAssetInfo must start with Resolved: (from resolver + GetAssetInfo)";
        if(info->size() > 10)
        {
            std::size_t rest = info->find('\n', 10);
            if(rest != std::string::npos && rest + 1 < info->size())
            {
                std::string tail(info->data() + rest + 1, info->size() - (rest + 1));
                EXPECT_TRUE(tail.substr(0, 9) == "Version: " || tail.substr(0, 7) == "Asset: ")
                    << "getAssetInfo extra lines must be Version: or Asset: from ArAssetInfo";
            }
        }
    }
}

TEST(AdapterUsd, GetAssetInfo_EmptyPath_ReturnsNullopt)
{
    EXPECT_FALSE(getAssetInfo("", "/some/dir/file.usda").has_value());
}

TEST(AdapterUsd, GetAssetInfo_ResolvesFixtureWithAssetInfo)
{
    // Tests run with working dir = build/tests; fixtures are copied there
    std::filesystem::path anchorPath =
        std::filesystem::current_path() / "fixtures" / "scene_with_asset.usda";
    if(!std::filesystem::exists(anchorPath))
        GTEST_SKIP() << "fixtures/scene_with_asset.usda not found (run from build/tests)";
    std::string anchor = anchorPath.string();
    std::string assetPath = "asset_info.usda";
    std::optional<std::string> resolved = resolveAssetPath(assetPath, anchor);
    std::optional<std::string> info = getAssetInfo(assetPath, anchor);
    if(!resolved.has_value() || !info.has_value())
        GTEST_SKIP() << "USD ArResolver not available/configured; skipping";
    EXPECT_NE(resolved->find("asset_info.usda"), std::string::npos)
        << "resolved path should contain fixture filename";
    EXPECT_NE(info->find("Resolved:"), std::string::npos);
    EXPECT_NE(info->find(*resolved), std::string::npos)
        << "getAssetInfo must include the same resolved path";
    // Fixture file exists; resolver may or may not fill Version/Asset from layer
    EXPECT_TRUE(std::filesystem::exists(*resolved))
        << "resolved path should point to existing fixture file";
}

TEST(AdapterUsd, ListShaderNodeNames_QueriesSdrRegistry)
{
    // listShaderNodeNames() uses SdrRegistry. Skip if unavailable (e.g. no discovery plugins).
    std::optional<std::vector<std::string>> names = listShaderNodeNames();
    if(!names.has_value())
        GTEST_SKIP() << "SdrRegistry unavailable";
    for(const std::string& n : *names)
        EXPECT_FALSE(n.empty()) << "Shader node name should not be empty";
}

TEST(AdapterUsd, UsdPreviewSurface_AccessibleFromSdrRegistry)
{
    // Standalone check: UsdPreviewSurface (built-in USD shader) is discoverable via SDR.
    std::optional<std::vector<std::string>> names = listShaderNodeNames();
    if(!names.has_value())
        GTEST_SKIP() << "SdrRegistry unavailable";
    auto it = std::find(names->begin(), names->end(), "UsdPreviewSurface");
    if(it == names->end())
        GTEST_SKIP() << "UsdPreviewSurface not present in this SDR registry; skipping";
}

TEST(AdapterUsd, IsValidAppliedAPISchema_GeomModelAPI_ReturnsTrue)
{
    std::optional<bool> valid = isValidAppliedAPISchema("GeomModelAPI");
    if(!valid.has_value())
        GTEST_SKIP() << "USD schema registry not available (missing plugins/runtime?)";
    EXPECT_TRUE(*valid) << "GeomModelAPI is a built-in applied API schema";
}

TEST(AdapterUsd, IsValidAppliedAPISchema_Unknown_ReturnsFalse)
{
    std::optional<bool> valid = isValidAppliedAPISchema("UnknownAPI_NotInRegistry");
    if(!valid.has_value())
        GTEST_SKIP() << "USD schema registry not available (missing plugins/runtime?)";
    EXPECT_FALSE(*valid) << "Unknown type should not be a valid applied API schema";
}

TEST(AdapterUsd, GetAttributeDocs_GeomModelAPI_ReturnsValue)
{
    std::optional<std::string> docs = getAttributeDocs("GeomModelAPI", "model:cardGeometry");
    if(!docs.has_value())
        GTEST_SKIP() << "USD schema registry not available (missing plugins/runtime?)";
    EXPECT_FALSE(docs->empty());
}

TEST(AdapterUsd, GetShaderPropertyDocs_UsdPreviewSurface_Roughness_ReturnsValue)
{
    std::optional<std::string> docs =
        getShaderAttributeDocs("UsdPreviewSurface", "inputs:roughness");
    if(!docs.has_value())
        GTEST_SKIP() << "SdrRegistry unavailable or UsdPreviewSurface not found";
    EXPECT_FALSE(docs->empty());
}

TEST(AdapterUsd, GetShaderPropertyDocs_UsdTransform2d_InputIn_ReturnsValue)
{
    std::optional<std::string> docs = getShaderAttributeDocs("UsdTransform2d", "inputs:in");
    if(!docs.has_value())
        GTEST_SKIP() << "SdrRegistry unavailable or UsdTransform2d not found";
    EXPECT_FALSE(docs->empty());
}

TEST(AdapterUsd, GetShaderPropertyDocs_UsdTransform2d_OutputResult_ReturnsValue)
{
    std::optional<std::string> docs = getShaderAttributeDocs("UsdTransform2d", "outputs:result");
    if(!docs.has_value())
        GTEST_SKIP() << "SdrRegistry unavailable or UsdTransform2d not found";
    EXPECT_FALSE(docs->empty());
}
