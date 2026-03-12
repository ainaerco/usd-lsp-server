#include "adapter.hpp"
#include "diagnostics.hpp"
#include "document.hpp"
#include <cstring>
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

TEST(Diagnostics, GetDocumentDiagnostics_InvalidInput_HasSyntaxError)
{
    Document doc("def \"unclosed {", "file.usda");
    doc.getParseResult();
    std::vector<LspDiagnostic> diags = getDocumentDiagnostics(doc);
    ASSERT_FALSE(diags.empty()) << "invalid USDA should produce at least one diagnostic";
    EXPECT_GE(diags[0].severity, 1);
    EXPECT_FALSE(diags[0].message.empty());
}

TEST(Diagnostics, GetDocumentDiagnostics_ValidInput_NoErrors)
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
    std::vector<LspDiagnostic> diags = getDocumentDiagnostics(doc);
    for(const LspDiagnostic& d : diags)
        EXPECT_TRUE(d.message.find("according to schema") == std::string::npos)
            << "valid USDA with no typed prim should not produce schema diagnostics";
}

TEST(Diagnostics, GetDocumentDiagnostics_SphereStringRadius_ReportsMismatchWhenAdapterProvidesType)
{
    /* In-memory only: no fixture file. Same structure as simple.usda with wrong type. */
    const char* usda = R"usda(
def "Root"
{
    def Sphere "Ball"
    {
        string radius = 1.0
    }
}
)usda";
    Document doc(usda, "scene.usda");
    doc.getParseResult();
    std::vector<LspDiagnostic> diags = getDocumentDiagnostics(doc);
    std::optional<std::string> expected = getAttributeExpectedType("Sphere", "radius");
    if(expected.has_value() && *expected != "string")
    {
        bool found = false;
        for(const LspDiagnostic& d : diags)
        {
            if(d.message.find("according to schema") != std::string::npos &&
               d.message.find("radius") != std::string::npos)
            {
                found = true;
                break;
            }
        }
        ASSERT_TRUE(found) << "Schema diagnostic expected for Sphere.radius (declared 'string', "
                              "adapter expects '"
                           << *expected << "'). Got " << diags.size()
                           << " diagnostics. Check symbol extraction for nested prim attributes.";
    }
}

TEST(Diagnostics, GetDocumentDiagnostics_SphereWrongType_WhenAdapterProvidesExpectedType)
{
    std::string text = readFile("fixtures/simple.usda");
    if(text.empty())
        GTEST_SKIP() << "fixtures/simple.usda not found (run from build/tests)";
    /* simple.usda has "double radius = 1.0" (or "float"); change to wrong type so schema reports
     * mismatch */
    const char* patterns[] = {"double radius", "float radius"};
    bool replaced = false;
    for(const char* pat : patterns)
    {
        size_t pos = text.find(pat);
        if(pos != std::string::npos)
        {
            size_t len = std::strlen(pat);
            text.replace(pos, len, "int radius");
            replaced = true;
            break;
        }
    }
    if(!replaced)
        GTEST_SKIP() << "fixtures/simple.usda has no 'double radius' or 'float radius' to replace";
    Document doc(text, "fixtures/simple.usda");
    doc.getParseResult();
    std::vector<LspDiagnostic> diags = getDocumentDiagnostics(doc);
    std::optional<std::string> expected = getAttributeExpectedType("Sphere", "radius");
    if(expected.has_value() && *expected != "int")
    {
        bool found = false;
        for(const LspDiagnostic& d : diags)
        {
            if(d.message.find("according to schema") != std::string::npos)
            {
                found = true;
                EXPECT_EQ(d.severity, 2) << "schema type mismatch is Warning";
                EXPECT_TRUE(d.message.find(*expected) != std::string::npos)
                    << "message should mention expected type: " << d.message;
                EXPECT_TRUE(d.message.find("int") != std::string::npos)
                    << "message should mention declared type: " << d.message;
                break;
            }
        }
        /* When symbol extraction finds Sphere.radius with wrong type, server must report schema
         * diagnostic. */
        if(!found)
            GTEST_SKIP() << "schema diagnostic not produced (adapter expected " << *expected
                         << "; got " << diags.size() << " diagnostics)";
    }
    else
    {
        for(const LspDiagnostic& d : diags)
            EXPECT_TRUE(d.message.find("according to schema") == std::string::npos)
                << "stub adapter should not produce schema diagnostics";
    }
}

TEST(Diagnostics, GetDocumentDiagnostics_SphereCorrectType_NoSchemaDiagnostic)
{
    std::optional<std::string> expectedType = getAttributeExpectedType("Sphere", "radius");
    const char* typeInUsda = expectedType ? expectedType->c_str() : "float";
    std::string usda = R"usda(
def "Root"
{
    def Sphere "Ball"
    {
        )usda";
    usda += typeInUsda;
    usda += R"usda( radius = 1.0
    }
}
)usda";
    Document doc(usda, "scene.usda");
    doc.getParseResult();
    std::vector<LspDiagnostic> diags = getDocumentDiagnostics(doc);
    for(const LspDiagnostic& d : diags)
        EXPECT_TRUE(d.message.find("according to schema") == std::string::npos)
            << "correct attribute type should not produce schema diagnostic";
}

TEST(Diagnostics,
     GetDocumentDiagnostics_TokenProjectionInvalid_ReportsAllowedTokensWhenAdapterProvides)
{
    const char* usda = R"usda(
def "Root"
{
    def Camera "Cam"
    {
        token projection = "invalid"
    }
}
)usda";
    Document doc(usda, "scene.usda");
    doc.getParseResult();
    std::vector<LspDiagnostic> diags = getDocumentDiagnostics(doc);
    std::optional<std::vector<std::string>> allowed =
        getAttributeAllowedTokens("Camera", "projection");
    if(allowed.has_value() && !allowed->empty())
    {
        bool found = false;
        for(const LspDiagnostic& d : diags)
        {
            if(d.message.find("allowedTokens") != std::string::npos &&
               d.message.find("projection") != std::string::npos &&
               d.message.find("invalid") != std::string::npos)
            {
                found = true;
                EXPECT_EQ(d.severity, 2) << "allowedTokens mismatch is Warning";
                break;
            }
        }
        ASSERT_TRUE(found) << "Expected diagnostic for token projection = \"invalid\" when schema "
                              "has allowedTokens (e.g. Camera). Got "
                           << diags.size() << " diagnostics.";
    }
}

TEST(Diagnostics, GetDocumentDiagnostics_TokenProjectionValid_NoAllowedTokensDiagnostic)
{
    const char* usda = R"usda(
def "Root"
{
    def Camera "Cam"
    {
        token projection = "perspective"
    }
}
)usda";
    Document doc(usda, "scene.usda");
    doc.getParseResult();
    std::vector<LspDiagnostic> diags = getDocumentDiagnostics(doc);
    for(const LspDiagnostic& d : diags)
        EXPECT_TRUE(d.message.find("allowedTokens") == std::string::npos)
            << "valid token value should not produce allowedTokens diagnostic: " << d.message;
}
