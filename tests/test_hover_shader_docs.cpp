#include "adapter.hpp"
#include "document.hpp"
#include "navigation.hpp"
#include "text_utils.hpp"
#include <algorithm>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>

static std::string readFile(const std::string& path)
{
    std::ifstream f(path);
    if(!f)
        return {};
    std::ostringstream out;
    out << f.rdbuf();
    return out.str();
}

TEST(HoverShaderDocs, ShaderPrim_UsdTransform2d_IncludesSdrInfoWhenAvailable)
{
    std::optional<std::vector<std::string>> names = listShaderNodeNames();
    if(!names.has_value())
        GTEST_SKIP()
            << "SDR registry not available (stub adapter); skipping shader hover docs test";
    auto it = std::find(names->begin(), names->end(), "UsdTransform2d");
    if(it == names->end())
        GTEST_SKIP() << "UsdTransform2d shader not present in SDR registry; skipping";

    std::string text = readFile("fixtures/shader.usda");
    if(text.empty())
        GTEST_SKIP() << "fixtures/shader.usda not found (run from build/tests)";

    Document doc(text, "fixtures/shader.usda");
    doc.getParseResult();

    std::size_t pos = text.find("def Shader");
    ASSERT_NE(pos, std::string::npos);
    auto [line, col] = offsetToPoint(text, pos + 4); // position somewhere on the prim line

    std::optional<HoverInfo> hover = getHover(doc, line, col);
    ASSERT_TRUE(hover.has_value()) << "hover on Shader prim should return value";
    EXPECT_FALSE(hover->contents.empty());
    EXPECT_NE(hover->contents.find("UsdTransform2d"), std::string::npos)
        << "hover should mention the shader info:id identifier";
    EXPECT_NE(hover->contents.find("**Inputs**"), std::string::npos)
        << "hover should list shader inputs from SDR";
    EXPECT_NE(hover->contents.find("**Outputs**"), std::string::npos)
        << "hover should list shader outputs from SDR";
    EXPECT_NE(hover->contents.find("translation"), std::string::npos)
        << "hover should include UsdTransform2d input 'translation'";
    EXPECT_NE(hover->contents.find("result"), std::string::npos)
        << "hover should include UsdTransform2d output 'result'";
}

TEST(HoverShaderDocs, ShaderPrim_InvalidId_ShowsFallbackMessage)
{
    std::string text = R"usda(
def "Root"
{
    def Shader "Bad"
    {
        token info:id = "NotARealShaderId"
    }
}
)usda";

    Document doc(text, "scene.usda");
    doc.getParseResult();

    std::size_t pos = text.find("def Shader");
    ASSERT_NE(pos, std::string::npos);
    auto [line, col] = offsetToPoint(text, pos + 4);

    std::optional<HoverInfo> hover = getHover(doc, line, col);
    ASSERT_TRUE(hover.has_value())
        << "hover on Shader prim should return value even for invalid id";
    EXPECT_NE(hover->contents.find("NotARealShaderId"), std::string::npos)
        << "hover should mention the authored info:id when no Sdr docs are found";
    EXPECT_NE(hover->contents.find("no Sdr documentation found"), std::string::npos)
        << "hover should include a clear fallback message when Sdr lookup fails";
}
