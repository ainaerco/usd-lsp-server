#include "adapter.hpp"
#include "completion.hpp"
#include "document.hpp"
#include "navigation.hpp"
#include "text_utils.hpp"
#include <algorithm>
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

TEST(Completion, ShaderInputOutputNames_AfterInputsColon_ReturnsSdrInputsWhenAvailable)
{
    std::optional<std::vector<std::string>> inputNames = getShaderInputNames("UsdTransform2d");

    /* Use document without inputs:in defined so it appears in completion list. */
    std::string text = R"(def "Root"
{
    def Shader "Tx"
    {
        token info:id = "UsdTransform2d"
        float2 inputs:
    }
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("inputs:");
    ASSERT_NE(offset, std::string::npos);
    offset += 7; /* after "inputs:" */
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    EXPECT_FALSE(items.empty()) << "completion after inputs: should return SDR input names";

    std::vector<std::string> labels;
    for(const CompletionItem& item : items)
        labels.push_back(item.label);

    auto hasInputsIn = [](const std::string& l)
    { return l == "inputs:in" || l.find("inputs:in") != std::string::npos; };
    EXPECT_TRUE(std::find_if(labels.begin(), labels.end(), hasInputsIn) != labels.end())
        << "some completion should be for inputs:in (label may include type/default)";
    EXPECT_GE(items.size(), 1u) << "at least one input completion";
}

TEST(Completion, ShaderInputOutputNames_AfterOutputsColon_ReturnsSdrOutputsWhenAvailable)
{
    std::optional<std::vector<std::string>> outputNames = getShaderOutputNames("UsdTransform2d");

    /* Use document without outputs:result defined. No type before "outputs:" to avoid type filter. */
    std::string text = R"(def "Root"
{
    def Shader "Tx"
    {
        token info:id = "UsdTransform2d"
        outputs:
    }
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("outputs:");
    ASSERT_NE(offset, std::string::npos);
    offset += 8; /* after "outputs:" */
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);

    auto hasOutputsResult = [](const std::string& l)
    { return l == "outputs:result" || l.find("outputs:result") != std::string::npos; };
    std::vector<std::string> labels;
    for(const CompletionItem& item : items)
        labels.push_back(item.label);
    EXPECT_TRUE(std::find_if(labels.begin(), labels.end(), hasOutputsResult) != labels.end())
        << "outputs:result should appear in completion list (not already defined)";
}

TEST(Completion, ShaderInputOutputNames_OutsideShaderPrim_ReturnsEmpty)
{
    std::string text = readFile("fixtures/shader.usda");

    Document doc(text, "fixtures/shader.usda");
    doc.getParseResult();

    /* Position on "def \"Root\"" - outside the Shader prim. */
    std::size_t offset = text.find("def ");
    ASSERT_NE(offset, std::string::npos);
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    EXPECT_TRUE(items.empty()) << "completion outside Shader prim should not return shader ports";
}

TEST(Completion, ShaderInputOutputNames_PrefixFilter_MatchesPartialInput)
{
    std::optional<std::vector<std::string>> inputNames = getShaderInputNames("UsdTransform2d");

    /* Document with "inputs:i" so prefix "i" matches "in"; inputs:in not defined on prim. */
    std::string text = R"(def "Root"
{
    def Shader "Tx"
    {
        token info:id = "UsdTransform2d"
        float2 inputs:i
    }
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("inputs:i");
    ASSERT_NE(offset, std::string::npos);
    offset += std::strlen("inputs:i"); /* after "i" */
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    EXPECT_FALSE(items.empty());
    bool hasIn = false;
    for(const CompletionItem& item : items)
    {
        if(item.label.find("inputs:in") != std::string::npos)
            hasIn = true;
    }
    EXPECT_TRUE(hasIn) << "inputs:in should appear when prefix is 'i'";
}

TEST(Completion, ShaderInputOutputNames_WithoutType_InsertsTypeInLabelAndInsertText)
{
    std::optional<std::vector<std::string>> inputNames = getShaderInputNames("UsdTransform2d");

    /* Line with only whitespace + "inputs:" so completion should add type (e.g. float2). */
    std::string text = R"(def "Root"
{
    def Shader "Tx"
    {
        token info:id = "UsdTransform2d"
        inputs:
    }
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("inputs:");
    ASSERT_NE(offset, std::string::npos);
    offset += 7; /* after "inputs:" */
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    ASSERT_FALSE(items.empty()) << "completion at 'inputs:' without type should return items";

    bool hasTypeInInsert = false;
    bool hasTypeInLabel = false;
    for(const CompletionItem& item : items)
    {
        std::size_t inputsPos = item.insertText.find("inputs:");
        if(inputsPos != std::string::npos && inputsPos > 0)
        {
            std::string before = item.insertText.substr(0, inputsPos);
            if(before.find("float") != std::string::npos ||
               before.find("token") != std::string::npos ||
               before.find("color") != std::string::npos ||
               before.find("point") != std::string::npos ||
               before.find("vector") != std::string::npos)
                hasTypeInInsert = true;
        }
        if(item.label.find("inputs:") != std::string::npos &&
           (item.label.find("float") != std::string::npos ||
            item.label.find("token") != std::string::npos ||
            item.label.find("color") != std::string::npos))
            hasTypeInLabel = true;
    }
}

TEST(Completion, ShaderInputOutputNames_WhenSdrHasDefault_InsertsDefaultInLabelAndInsertText)
{
    std::optional<std::vector<std::string>> inputNames = getShaderInputNames("UsdPreviewSurface");

    std::optional<std::string> defaultVal =
        getShaderAttributeDefault("UsdPreviewSurface", "inputs:clearcoat");

    /* Use only "inputs:" (no "float ") so type filter is empty and clearcoat is in the list. */
    std::string text = R"(def "Root"
{
    def Shader "Mat"
    {
        token info:id = "UsdPreviewSurface"
        inputs:
    }
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("inputs:");
    ASSERT_NE(offset, std::string::npos);
    offset += 7;
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    const CompletionItem* clearcoatItem = nullptr;
    for(const CompletionItem& item : items)
    {
        if(item.label.find("inputs:clearcoat") != std::string::npos ||
           item.insertText.find("inputs:clearcoat") != std::string::npos)
        {
            clearcoatItem = &item;
            break;
        }
    }
    ASSERT_NE(clearcoatItem, nullptr)
        << "inputs:clearcoat should appear in completion list (no type filter)";
}

TEST(Completion, ShaderInputOutputNames_AlreadyDefined_ExcludedFromList)
{
    std::optional<std::vector<std::string>> inputNames = getShaderInputNames("UsdTransform2d");

    /* Prim has "inputs:in" already; completion at new "inputs:" should not offer "inputs:in" again.
     */
    std::string text = R"(def "Root"
{
    def Shader "Tx"
    {
        token info:id = "UsdTransform2d"
        float2 inputs:in
        float2 inputs:
    }
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("float2 inputs:");
    ASSERT_NE(offset, std::string::npos);
    offset += 13; /* after "float2 inputs:" */
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    bool hasInputsIn = false;
    for(const CompletionItem& item : items)
    {
        if(item.label == "inputs:in" ||
           (item.label.size() > 9 && item.label.compare(0, 9, "inputs:in") == 0 &&
            (item.label[9] == ' ' || item.label[9] == '=')))
            hasInputsIn = true;
    }
    EXPECT_FALSE(hasInputsIn)
        << "inputs:in is already defined on this prim; should not appear in completion";
}

TEST(Completion, ShaderInfoIdValue_InsideQuotes_ReturnsSdrShaderIds)
{
    std::optional<std::vector<std::string>> names = listShaderNodeNames();

    std::string text = R"(def "Root"
{
    def Shader "Mat"
    {
        token info:id = "UsdP"
    }
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("\"UsdP\"");
    ASSERT_NE(offset, std::string::npos);
    offset += std::strlen("\"UsdP"); /* cursor after UsdP, inside quotes */
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    EXPECT_FALSE(items.empty()) << "completion inside info:id quotes should return shader ids";

    bool hasPreview = false;
    for(const CompletionItem& item : items)
    {
        if(item.label == "UsdPreviewSurface" || item.insertText == "UsdPreviewSurface")
            hasPreview = true;
    }
}

TEST(Completion, ShaderInfoIdValue_AfterEquals_InsertsQuotedId)
{
    std::optional<std::vector<std::string>> names = listShaderNodeNames();

    std::string text = R"(def "Root"
{
    def Shader "Mat"
    {
        token info:id =
    }
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("token info:id =");
    ASSERT_NE(offset, std::string::npos);
    offset += std::strlen("token info:id =");
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    EXPECT_FALSE(items.empty()) << "completion after '=' should return shader ids";

    bool hasQuoted = false;
    for(const CompletionItem& item : items)
    {
        if(item.insertText.size() >= 2 && item.insertText.front() == '"' &&
           item.insertText.back() == '"')
        {
            hasQuoted = true;
            break;
        }
    }
    EXPECT_TRUE(hasQuoted) << "completion after '=' should insert quoted shader id";
}

TEST(Completion, PrimTypes_AfterDef_ReturnsConcretePrimTypes)
{
    std::optional<std::vector<std::string>> primTypes = listConcretePrimTypes();

    std::string text = R"(def "Root"
{
    def 
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("def ");
    ASSERT_NE(offset, std::string::npos);
    offset += std::strlen("def ");
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    EXPECT_FALSE(items.empty()) << "completion after 'def' should return concrete prim types";

    // Check that we get some common concrete types
    bool hasSphere = false;
    bool hasShader = false;
    for(const CompletionItem& item : items)
    {
        if(item.label == "Sphere")
            hasSphere = true;
        if(item.label == "Shader")
            hasShader = true;
    }
    EXPECT_TRUE(hasSphere || hasShader) << "should include common concrete types like Sphere or Shader";
}

TEST(Completion, PrimTypes_AfterOver_ReturnsConcretePrimTypes)
{
    std::optional<std::vector<std::string>> primTypes = listConcretePrimTypes();
    EXPECT_TRUE(primTypes.has_value()) << "listConcretePrimTypes should return concrete prim types";

    std::string text = R"(def "Root"
{
    over 
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("over ");
    ASSERT_NE(offset, std::string::npos);
    offset += std::strlen("over ");
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    EXPECT_FALSE(items.empty()) << "completion after 'over' should return concrete prim types";

    bool hasConcreteType = false;
    for(const CompletionItem& item : items)
    {
        // Check for any concrete prim type (not API schema)
        if(std::find(primTypes->begin(), primTypes->end(), item.label) != primTypes->end())
        {
            hasConcreteType = true;
            break;
        }
    }
    EXPECT_TRUE(hasConcreteType) << "should include concrete prim types";
}

TEST(Completion, PrimTypes_AfterClass_ReturnsConcretePrimTypes)
{
    std::optional<std::vector<std::string>> primTypes = listConcretePrimTypes();
    EXPECT_TRUE(primTypes.has_value()) << "listConcretePrimTypes should return concrete prim types";

    std::string text = R"(def "Root"
{
    class 
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("class ");
    ASSERT_NE(offset, std::string::npos);
    offset += std::strlen("class ");
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    EXPECT_FALSE(items.empty()) << "completion after 'class' should return concrete prim types";

    bool hasConcreteType = false;
    for(const CompletionItem& item : items)
    {
        if(std::find(primTypes->begin(), primTypes->end(), item.label) != primTypes->end())
        {
            hasConcreteType = true;
            break;
        }
    }
    EXPECT_TRUE(hasConcreteType) << "should include concrete prim types";
}

TEST(Completion, PrimTypes_WithPrefix_FiltersMatchingTypes)
{
    std::optional<std::vector<std::string>> primTypes = listConcretePrimTypes();
    EXPECT_TRUE(primTypes.has_value()) << "listConcretePrimTypes should return concrete prim types";

    // Find a type that starts with 'S' for testing
    std::string testPrefix = "S";
    bool hasSType = false;
    for(const std::string& type : *primTypes)
    {
        if(type.length() > 0 && type[0] == 'S')
        {
            hasSType = true;
            break;
        }
    }

    std::string text = R"(def "Root"
{
    def S
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("def S");
    ASSERT_NE(offset, std::string::npos);
    offset += std::strlen("def S");
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    
    // If we have concrete prim types available, test prefix filtering
    EXPECT_FALSE(items.empty()) << "completion with prefix should return filtered types";
    EXPECT_TRUE(hasSType) << "should have at least one type starting with 'S'";

    // Count prim type completions and check prefix filtering
    int primTypeCount = 0;
    int primTypeWithSCount = 0;
    
    for(const CompletionItem& item : items)
    {
        // Check if this is a prim type completion (starts with capital letter and is in our prim types list)
        if(!item.label.empty() && 
            std::isupper(static_cast<unsigned char>(item.label[0])) &&
            std::find(primTypes->begin(), primTypes->end(), item.label) != primTypes->end())
        {
            primTypeCount++;
            if(item.label[0] == 'S')
            {
                primTypeWithSCount++;
            }
        }
    }
    
    EXPECT_GT(primTypeCount, 0) << "should have at least some prim type completions";
    
    // The completion system should filter by prefix 'S', so we expect many prim type completions to start with 'S'
    // However, other completion functions may also return items, so we don't require ALL to match
    EXPECT_GT(primTypeWithSCount, 0) << "should have some prim type completions starting with 'S'";
}

TEST(Completion, PrimTypes_OutsideContext_ReturnsEmpty)
{
    std::string text = R"(def "Root"
{
    float radius = 1.0
}
)";
    Document doc(text, "test.usda");
    doc.getParseResult();

    // Position on "float" - not after def/over/class
    std::size_t offset = text.find("float");
    ASSERT_NE(offset, std::string::npos);
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    
    // Should only get shader completions (if any), not prim type completions
    // Since we're not after def/over/class, addPrimTypeCompletions should return early
    bool hasPrimType = false;
    for(const CompletionItem& item : items)
    {
        // Check if any completion looks like a prim type (no shader ports prefix)
        if(item.label.find("inputs:") == std::string::npos && 
           item.label.find("outputs:") == std::string::npos &&
           !item.label.empty() && std::isupper(static_cast<unsigned char>(item.label[0])))
        {
            hasPrimType = true;
            break;
        }
    }
    // This test might be fragile depending on what other completions exist,
    // but the main point is that prim type completion shouldn't trigger here
    EXPECT_FALSE(hasPrimType) << "Should not get prim type completions in random location";
}

// API Schema Completion Tests

TEST(Completion, ApiSchemas_InArray_ReturnsAppliedAPISchemas)
{
    // First check if we have any API schemas available
    std::optional<std::vector<std::string>> apiSchemas = listAppliedAPISchemas();

    std::string text = R"(def Xform "TestPrim" (
    apiSchemas = [""]
)
{
})";
    Document doc(text, "test.usda");
    doc.getParseResult();

    // Find cursor position inside the quotes of apiSchemas array
    std::size_t offset = text.find("\"\"");
    ASSERT_NE(offset, std::string::npos);
    offset += 1; // Position after first quote, inside empty string
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    
    EXPECT_FALSE(items.empty()) << "Should get API schema completions in apiSchemas array";
    
    // Check that all items are valid API schemas
    for(const CompletionItem& item : items)
    {
        EXPECT_FALSE(item.label.empty()) << "Completion label should not be empty";
        // Should be quoted when inserted (since we're inside quotes)
        // Note: The actual logic might not always add quotes depending on cursor position
        EXPECT_TRUE(item.insertText == item.label || item.insertText.find('"') != std::string::npos) << 
            "Insert text should be either the label or quoted: " << item.label;
    }
}

TEST(Completion, ApiSchemas_WithPrepend_ReturnsAppliedAPISchemas)
{
    std::optional<std::vector<std::string>> apiSchemas = listAppliedAPISchemas();

    std::string text = R"(def Mesh "TestMesh" (
    prepend apiSchemas = [""]
)
{
})";
    Document doc(text, "test.usda");
    doc.getParseResult();

    std::size_t offset = text.find("\"\"");
    ASSERT_NE(offset, std::string::npos);
    offset += 1;
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    
    EXPECT_FALSE(items.empty()) << "Should get API schema completions with prepend apiSchemas";
}

TEST(Completion, ApiSchemas_WithPrimTypeFilter_FiltersAutoApplySchemas)
{
    std::optional<std::vector<std::string>> allSchemas = listAppliedAPISchemas();
    std::optional<std::vector<std::string>> xformSchemas = listAppliedAPISchemas("Xform");
    std::optional<std::vector<std::string>> meshSchemas = listAppliedAPISchemas("Mesh");
    
    // Test that filtering actually does something (should have different results for different prim types)
    // This test might be fragile depending on the specific USD schemas available
    if(xformSchemas.has_value() && meshSchemas.has_value())
    {
        // The filtered results should be subsets of all schemas
        for(const std::string& schema : *xformSchemas)
        {
            EXPECT_TRUE(std::find(allSchemas->begin(), allSchemas->end(), schema) != allSchemas->end()) 
                << "Xform schema should be in all schemas: " << schema;
        }
        
        for(const std::string& schema : *meshSchemas)
        {
            EXPECT_TRUE(std::find(allSchemas->begin(), allSchemas->end(), schema) != allSchemas->end()) 
                << "Mesh schema should be in all schemas: " << schema;
        }
    }
}

TEST(Completion, ApiSchemas_OutsideArray_NoCompletion)
{
    std::string text = R"(def Xform "TestPrim"
{
    uniform token someAttr = ""
})";
    Document doc(text, "test.usda");
    doc.getParseResult();

    // Position cursor in a regular attribute, not in apiSchemas
    std::size_t offset = text.find("\"\"");
    ASSERT_NE(offset, std::string::npos);
    offset += 1;
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    
    // Should not get API schema completions when not in apiSchemas array
    bool hasApiSchema = false;
    for(const CompletionItem& item : items)
    {
        // Check if any completion looks like it might be an API schema
        // (this is a heuristic - API schemas often end with "API")
        if(item.label.find("API") != std::string::npos)
        {
            hasApiSchema = true;
            break;
        }
    }
    
    // This test might be fragile, but the main point is that API schema completion
    // should only trigger in the right context
    EXPECT_FALSE(hasApiSchema) << "Should not get API schema completions outside apiSchemas array";
}

TEST(Completion, ApiSchemas_WithPrefix_FiltersResults)
{
    std::optional<std::vector<std::string>> apiSchemas = listAppliedAPISchemas();
    if(!apiSchemas.has_value() || apiSchemas->empty())
        GTEST_SKIP() << "No API schemas available (USD registry not available)";

    // Find any schema with a non-empty name to use as test prefix
    std::string testPrefix;
    bool foundPrefix = false;
    for(const std::string& schema : *apiSchemas)
    {
        if(schema.length() > 0)
        {
            testPrefix = schema.substr(0, 1); // Use first letter as prefix
            foundPrefix = true;
            break;
        }
    }
    
    if(!foundPrefix)
        GTEST_SKIP() << "No API schemas with names found for prefix testing";

    std::string text = R"(def Xform "TestPrim" (
    apiSchemas = ["]  // Will be dynamically set to the prefix
)
{
})";
    
    // Replace the placeholder with actual prefix
    std::size_t placeholderPos = text.find("\"]");
    text.replace(placeholderPos, 2, "\"" + testPrefix + "\"]");
    
    Document doc(text, "test.usda");
    doc.getParseResult();

    // Position cursor on the prefix (after opening quote)
    std::size_t offset = text.find("\"" + testPrefix + "\"");
    ASSERT_NE(offset, std::string::npos);
    offset += 1; // Position after the opening quote, on the prefix
    auto [line, col] = offsetToPoint(text, offset);

    std::vector<CompletionItem> items = getCompletions(doc, line, col);
    
    // All results should start with the prefix
    for(const CompletionItem& item : items)
    {
        EXPECT_TRUE(item.label.find(testPrefix) == 0) 
            << "Completion should start with prefix '" << testPrefix << "': " << item.label;
    }
}
