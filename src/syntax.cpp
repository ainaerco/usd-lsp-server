#include "syntax.hpp"
#include <cstring>
#include <tree_sitter/api.h>

extern "C" const TSLanguage* tree_sitter_usd(void);

namespace
{
bool nodeHasErrorRecursive(TSNode node)
{
    const char* type = ts_node_type(node);
    if(type && std::strcmp(type, "ERROR") == 0)
        return true;
    const uint32_t n = ts_node_child_count(node);
    for(uint32_t i = 0; i < n; ++i)
    {
        if(nodeHasErrorRecursive(ts_node_child(node, i)))
            return true;
    }
    return false;
}

bool nodeHasDescendantOfType(TSNode node, const char* typeName)
{
    const char* type = ts_node_type(node);
    if(type && std::strcmp(type, typeName) == 0)
        return true;
    const uint32_t n = ts_node_child_count(node);
    for(uint32_t i = 0; i < n; ++i)
    {
        if(nodeHasDescendantOfType(ts_node_child(node, i), typeName))
            return true;
    }
    return false;
}

const char* nodeTypeToTokenType(const char* nodeType)
{
    if(!nodeType)
        return nullptr;
    if(std::strcmp(nodeType, "prim_type") == 0)
        return "keyword";
    if(std::strcmp(nodeType, "comment") == 0)
        return "comment";
    if(std::strcmp(nodeType, "string") == 0)
        return "string";
    if(std::strcmp(nodeType, "identifier") == 0)
        return "variable";
    if(std::strcmp(nodeType, "qualified_identifier") == 0)
        return "variable";
    if(std::strcmp(nodeType, "attribute_type") == 0)
        return "type";
    if(std::strcmp(nodeType, "_identifier") == 0)
        return "type";
    if(std::strcmp(nodeType, "integer") == 0)
        return "number";
    if(std::strcmp(nodeType, "float") == 0)
        return "number";
    if(std::strcmp(nodeType, "bool") == 0)
        return "keyword";
    if(std::strcmp(nodeType, "None") == 0)
        return "keyword";
    if(std::strcmp(nodeType, "relationship_type") == 0)
        return "keyword";
    if(std::strcmp(nodeType, "custom") == 0 || std::strcmp(nodeType, "uniform") == 0)
        return "keyword";
    if(std::strcmp(nodeType, "attribute_property") == 0)
        return "property";
    if(std::strcmp(nodeType, "prim_path") == 0)
        return "string";
    if(std::strcmp(nodeType, "asset_path") == 0)
        return "string";
    return nullptr;
}

void collectTokensRecursive(TSNode node, std::vector<UsdToken>& out)
{
    const char* type = ts_node_type(node);
    if(!type || ts_node_is_error(node) || ts_node_is_missing(node))
        return;
    const char* tokenType = nodeTypeToTokenType(type);
    if(tokenType)
    {
        TSPoint start = ts_node_start_point(node);
        TSPoint end = ts_node_end_point(node);
        UsdToken tok;
        tok.range.startLine = static_cast<int>(start.row);
        tok.range.startColumn = static_cast<int>(start.column);
        tok.range.endLine = static_cast<int>(end.row);
        tok.range.endColumn = static_cast<int>(end.column);
        tok.type = tokenType;
        out.push_back(std::move(tok));
    }
    const uint32_t n = ts_node_child_count(node);
    for(uint32_t i = 0; i < n; ++i)
        collectTokensRecursive(ts_node_child(node, i), out);
}

void collectDiagnosticsRecursive(TSNode node,
                                 const std::string& text,
                                 std::vector<UsdDiagnostic>& out)
{
    if(ts_node_is_error(node) || ts_node_is_missing(node))
    {
        TSPoint start = ts_node_start_point(node);
        TSPoint end = ts_node_end_point(node);
        UsdDiagnostic d;
        d.range.startLine = static_cast<int>(start.row);
        d.range.startColumn = static_cast<int>(start.column);
        d.range.endLine = static_cast<int>(end.row);
        d.range.endColumn = static_cast<int>(end.column);
        d.message = ts_node_is_missing(node) ? "Missing token" : "Syntax error";
        d.severity = 1; /* error */
        out.push_back(std::move(d));
    }
    const uint32_t n = ts_node_child_count(node);
    for(uint32_t i = 0; i < n; ++i)
        collectDiagnosticsRecursive(ts_node_child(node, i), text, out);
}

TextRange nodeToTextRange(TSNode node)
{
    TSPoint start = ts_node_start_point(node);
    TSPoint end = ts_node_end_point(node);
    TextRange r;
    r.startLine = static_cast<int>(start.row);
    r.startColumn = static_cast<int>(start.column);
    r.endLine = static_cast<int>(end.row);
    r.endColumn = static_cast<int>(end.column);
    return r;
}

TSNode findChildByType(TSNode node, const char* typeName)
{
    const uint32_t n = ts_node_child_count(node);
    for(uint32_t i = 0; i < n; ++i)
    {
        TSNode child = ts_node_child(node, i);
        const char* type = ts_node_type(child);
        if(type && std::strcmp(type, typeName) == 0)
            return child;
    }
    return TSNode{};
}

std::string nodeText(TSNode node, const std::string& text)
{
    uint32_t start = ts_node_start_byte(node);
    uint32_t end = ts_node_end_byte(node);
    if(start >= text.size() || end > text.size() || start >= end)
        return {};
    return text.substr(static_cast<std::size_t>(start), static_cast<std::size_t>(end - start));
}

/** Collect string/token elements from an array value node (e.g. apiSchemas = ["ModelAPI", "B"]).
 * Recurses into value/array and pushes string or identifier/qualified_identifier text. */
static void collectArrayStringElementsRecursive(TSNode node,
                                                const std::string& text,
                                                std::vector<std::string>& out)
{
    const char* type = ts_node_type(node);
    if(!type)
        return;
    if(std::strcmp(type, "string") == 0)
    {
        std::string raw = nodeText(node, text);
        if(raw.size() >= 2 && raw.front() == '"' && raw.back() == '"')
            raw = raw.substr(1, raw.size() - 2);
        out.push_back(std::move(raw));
        return;
    }
    if(std::strcmp(type, "identifier") == 0 || std::strcmp(type, "qualified_identifier") == 0)
    {
        out.push_back(nodeText(node, text));
        return;
    }
    const uint32_t n = ts_node_child_count(node);
    for(uint32_t i = 0; i < n; ++i)
        collectArrayStringElementsRecursive(ts_node_child(node, i), text, out);
}

/** Like collectArrayStringElementsRecursive but also fills ranges (same order as out). */
static void collectArrayStringElementsWithRangesRecursive(TSNode node,
                                                          const std::string& text,
                                                          std::vector<std::string>& out,
                                                          std::vector<TextRange>& outRanges)
{
    const char* type = ts_node_type(node);
    if(!type)
        return;
    if(std::strcmp(type, "string") == 0)
    {
        std::string raw = nodeText(node, text);
        if(raw.size() >= 2 && raw.front() == '"' && raw.back() == '"')
            raw = raw.substr(1, raw.size() - 2);
        out.push_back(std::move(raw));
        outRanges.push_back(nodeToTextRange(node));
        return;
    }
    if(std::strcmp(type, "identifier") == 0 || std::strcmp(type, "qualified_identifier") == 0)
    {
        out.push_back(nodeText(node, text));
        outRanges.push_back(nodeToTextRange(node));
        return;
    }
    const uint32_t n = ts_node_child_count(node);
    for(uint32_t i = 0; i < n; ++i)
        collectArrayStringElementsWithRangesRecursive(ts_node_child(node, i), text, out, outRanges);
}

/** From a metadata node ( ), find metadata_assignment apiSchemas = [...] and return the list of
 * schema names and their source ranges. names and ranges are parallel (same size). */
static void getApiSchemaFromMetadata(TSNode metadataNode,
                                     const std::string& text,
                                     std::vector<std::string>& names,
                                     std::vector<TextRange>& ranges)
{
    names.clear();
    ranges.clear();
    const uint32_t n = ts_node_child_count(metadataNode);
    for(uint32_t i = 0; i < n; ++i)
    {
        TSNode child = ts_node_child(metadataNode, i);
        if(std::strcmp(ts_node_type(child), "metadata_assignment") != 0)
            continue;
        TSNode nameNode = findChildByType(child, "identifier");
        if(ts_node_is_null(nameNode))
            continue;
        if(nodeText(nameNode, text) != "apiSchemas")
            continue;
        TSNode listNode = findChildByType(child, "list");
        if(ts_node_is_null(listNode))
            continue;
        collectArrayStringElementsWithRangesRecursive(listNode, text, names, ranges);
        return;
    }
}

/** If the node is an attribute_declaration/attribute_assignment, find the value node (string or
 * identifier after =). Returns true if found. */
bool getAttributeValueNode(TSNode stmt,
                           const std::string& text,
                           std::string* outValue,
                           TextRange* outRange)
{
    TSNode valueNode = findChildByType(stmt, "string");
    if(!ts_node_is_null(valueNode))
    {
        std::string raw = nodeText(valueNode, text);
        if(raw.size() >= 2 && raw.front() == '"' && raw.back() == '"')
            raw = raw.substr(1, raw.size() - 2);
        *outValue = std::move(raw);
        *outRange = nodeToTextRange(valueNode);
        return true;
    }
    /* Unquoted token value: second identifier/qualified_identifier is the value (first is attribute
     * name). */
    const uint32_t n = ts_node_child_count(stmt);
    int identCount = 0;
    for(uint32_t i = 0; i < n; ++i)
    {
        TSNode child = ts_node_child(stmt, i);
        const char* childType = ts_node_type(child);
        if(!childType)
            continue;
        if(std::strcmp(childType, "identifier") == 0 ||
           std::strcmp(childType, "qualified_identifier") == 0)
        {
            ++identCount;
            if(identCount == 2)
            {
                *outValue = nodeText(child, text);
                *outRange = nodeToTextRange(child);
                return true;
            }
        }
    }
    /* Tuple value (e.g. color3f = (1, 0, 0)). */
    TSNode tupleNode = findChildByType(stmt, "tuple");
    if(!ts_node_is_null(tupleNode))
    {
        *outValue = nodeText(tupleNode, text);
        *outRange = nodeToTextRange(tupleNode);
        return true;
    }
    return false;
}

void collectAssetPathNodesRecursive(TSNode node,
                                    const std::string& text,
                                    std::vector<std::pair<TextRange, std::string>>& out)
{
    const char* type = ts_node_type(node);
    if(type && std::strcmp(type, "asset_path") == 0)
    {
        std::string raw = nodeText(node, text);
        if(raw.size() >= 2 && raw.front() == '@' && raw.back() == '@')
            raw = raw.substr(1, raw.size() - 2);
        out.emplace_back(nodeToTextRange(node), std::move(raw));
        return;
    }
    const uint32_t n = ts_node_child_count(node);
    for(uint32_t i = 0; i < n; ++i)
        collectAssetPathNodesRecursive(ts_node_child(node, i), text, out);
}

void extractPrimsAndPropertiesRecursive(TSNode node,
                                        const std::string& text,
                                        const std::string& filePath,
                                        const std::string& parentPath,
                                        DocumentSymbols& out)
{
    const char* type = ts_node_type(node);
    if(!type)
        return;
    if(std::strcmp(type, "prim_definition") == 0)
    {
        std::string specifier;
        std::string typeName;
        TSNode typeNameNode = {};
        std::string name;
        TSNode metadataNode = TSNode{};
        std::vector<TSNode> blockNodes;
        const uint32_t n = ts_node_child_count(node);
        for(uint32_t i = 0; i < n; ++i)
        {
            TSNode child = ts_node_child(node, i);
            const char* childType = ts_node_type(child);
            if(!childType)
                continue;
            if(std::strcmp(childType, "identifier") == 0)
            {
                std::string id = nodeText(child, text);
                if(id == "def" || id == "over" || id == "class")
                    specifier = std::move(id);
                else
                {
                    typeName = std::move(id); /* Schema type (e.g. Sphere) */
                    typeNameNode = child;
                }
            }
            else if(std::strcmp(childType, "prim_type") == 0)
            {
                std::string pt = nodeText(child, text);
                if(specifier.empty())
                    specifier = std::move(pt); /* def / over / class */
            }
            else if(std::strcmp(childType, "string") == 0)
            {
                name = nodeText(child, text);
                if(name.size() >= 2 && name.front() == '"' && name.back() == '"')
                    name = name.substr(1, name.size() - 2);
            }
            else if(std::strcmp(childType, "metadata") == 0)
                metadataNode = child;
            else if(std::strcmp(childType, "block") == 0)
                blockNodes.push_back(child);
        }
        if(name.empty())
            name = "unnamed";
        std::string primPath = parentPath.empty() ? "/" + name : parentPath + "/" + name;
        PrimSymbol prim(primPath, filePath, nodeToTextRange(node), specifier, typeName);
        if(!ts_node_is_null(metadataNode))
        {
            std::vector<std::string> apiSchemas;
            std::vector<TextRange> apiSchemaRanges;
            getApiSchemaFromMetadata(metadataNode, text, apiSchemas, apiSchemaRanges);
            if(!apiSchemas.empty())
            {
                prim.setAppliedAPISchemas(std::move(apiSchemas));
                prim.setAppliedAPISchemaRanges(std::move(apiSchemaRanges));
            }
        }

        if(!ts_node_is_null(typeNameNode))
            prim.setTypeNameRange(nodeToTextRange(typeNameNode));

        std::optional<std::string> shaderId;
        for(TSNode blockNode : blockNodes)
        {
            /* Use child_count so we see repeat/wrapper nodes even if anonymous. */
            const uint32_t blockChildCount = ts_node_child_count(blockNode);
            for(uint32_t j = 0; j < blockChildCount; ++j)
            {
                TSNode stmt = ts_node_child(blockNode, j);
                const char* stmtType = ts_node_type(stmt);
                if(!stmtType)
                    continue;
                if(std::strcmp(stmtType, "attribute_declaration") == 0 ||
                   std::strcmp(stmtType, "attribute_assignment") == 0)
                {
                    TSNode typeNode = findChildByType(stmt, "attribute_type");
                    std::string attrType = nodeText(typeNode, text);
                    TSNode nameNode = findChildByType(stmt, "qualified_identifier");
                    if(ts_node_is_null(nameNode))
                        nameNode = findChildByType(stmt, "identifier");
                    std::string attrName = nodeText(nameNode, text);
                    
                    // Check for attribute_property (.connect or .timeSamples suffix)
                    TSNode propNode = findChildByType(stmt, "attribute_property");
                    if(!ts_node_is_null(propNode))
                    {
                        attrName += "." + nodeText(propNode, text);
                    }
                    
                    if(!attrName.empty())
                    {
                        PropertySymbol prop(primPath,
                                            attrName,
                                            attrType,
                                            filePath,
                                            nodeToTextRange(stmt));
                        if(!ts_node_is_null(typeNode))
                            prop.setTypeRange(nodeToTextRange(typeNode));
                        std::string attrValue;
                        TextRange attrValueRange;
                        if(getAttributeValueNode(stmt, text, &attrValue, &attrValueRange))
                        {
                            prop.setDefaultValue(std::move(attrValue));
                            prop.setValueRange(attrValueRange);
                        }
                        if(attrName == "info:id" && prop.defaultValue().has_value())
                            shaderId = prop.defaultValue();
                        out.properties.push_back(std::move(prop));

                        // Check for attribute connections (.connect suffix)
                        if(attrName.find(".connect") != std::string::npos)
                        {
                            // Search recursively for prim_path node anywhere in the statement
                            std::vector<TSNode> nodesToCheck;
                            nodesToCheck.push_back(stmt);
                            TSNode pathNode = {0};
                            while(!nodesToCheck.empty() && ts_node_is_null(pathNode))
                            {
                                TSNode current = nodesToCheck.back();
                                nodesToCheck.pop_back();
                                
                                // Check if current node is prim_path
                                if(std::strcmp(ts_node_type(current), "prim_path") == 0)
                                {
                                    pathNode = current;
                                    break;
                                }
                                
                                // Add children to search
                                const uint32_t childCount = ts_node_child_count(current);
                                for(uint32_t k = 0; k < childCount; ++k)
                                {
                                    nodesToCheck.push_back(ts_node_child(current, k));
                                }
                            }
                            
                            if(!ts_node_is_null(pathNode))
                            {
                                std::string connectionPath = nodeText(pathNode, text);
                                ConnectionSymbol conn(primPath,
                                                      attrName,
                                                      connectionPath,
                                                      nodeToTextRange(pathNode),
                                                      filePath,
                                                      nodeToTextRange(stmt));
                                out.connections.push_back(std::move(conn));
                            }
                        }
                    }
                }
                else if(std::strcmp(stmtType, "relationship_declaration") == 0)
                {
                    TSNode nameNode = findChildByType(stmt, "qualified_identifier");
                    if(ts_node_is_null(nameNode))
                        nameNode = findChildByType(stmt, "identifier");
                    std::string relName = nodeText(nameNode, text);
                    if(!relName.empty())
                    {
                        RelationshipSymbol rel(primPath,
                                               relName,
                                               {},
                                               filePath,
                                               nodeToTextRange(stmt));
                        out.relationships.push_back(std::move(rel));
                    }
                }
                else if(std::strcmp(stmtType, "relationship_assignment") == 0)
                {
                    TSNode nameNode = findChildByType(stmt, "qualified_identifier");
                    if(ts_node_is_null(nameNode))
                        nameNode = findChildByType(stmt, "identifier");
                    std::string relName = nodeText(nameNode, text);
                    std::vector<std::string> targets;
                    std::vector<TextRange> targetRanges;
                    TSNode pathsNode = findChildByType(stmt, "prim_paths");
                    if(!ts_node_is_null(pathsNode))
                    {
                        const uint32_t pathCount = ts_node_child_count(pathsNode);
                        for(uint32_t k = 0; k < pathCount; ++k)
                        {
                            TSNode pathNode = ts_node_child(pathsNode, k);
                            if(std::strcmp(ts_node_type(pathNode), "prim_path") == 0)
                            {
                                targets.push_back(nodeText(pathNode, text));
                                targetRanges.push_back(nodeToTextRange(pathNode));
                            }
                        }
                    }
                    else
                    {
                        TSNode pathNode = findChildByType(stmt, "prim_path");
                        if(!ts_node_is_null(pathNode))
                        {
                            targets.push_back(nodeText(pathNode, text));
                            targetRanges.push_back(nodeToTextRange(pathNode));
                        }
                    }
                    if(!relName.empty())
                    {
                        RelationshipSymbol rel(primPath,
                                               relName,
                                               std::move(targets),
                                               std::move(targetRanges),
                                               filePath,
                                               nodeToTextRange(stmt));
                        out.relationships.push_back(std::move(rel));
                    }
                }
                else if(std::strcmp(stmtType, "prim_definition") == 0)
                    extractPrimsAndPropertiesRecursive(stmt, text, filePath, primPath, out);
                else
                {
                    /* Block content may be wrapped in a repeat node (e.g. block_repeat1); recurse
                     * into all children (use child_count so we see content even if anonymous). */
                    const uint32_t nn = ts_node_child_count(stmt);
                    for(uint32_t k = 0; k < nn; ++k)
                        extractPrimsAndPropertiesRecursive(ts_node_child(stmt, k),
                                                           text,
                                                           filePath,
                                                           primPath,
                                                           out);
                }
            }
        }
        if(shaderId.has_value())
            prim.setShaderId(shaderId);
        out.prims.push_back(std::move(prim));
        return;
    }

    const uint32_t n = ts_node_child_count(node);
    for(uint32_t i = 0; i < n; ++i)
        extractPrimsAndPropertiesRecursive(ts_node_child(node, i), text, filePath, parentPath, out);
}
} // namespace

struct UsdParseResult::Impl
{
    TSTree* tree = nullptr;

    ~Impl()
    {
        if(tree)
            ts_tree_delete(tree);
    }

    Impl() = default;
    Impl(TSTree* t) : tree(t)
    {
    }

    Impl(Impl&& other) noexcept : tree(other.tree)
    {
        other.tree = nullptr;
    }
    Impl& operator=(Impl&& other) noexcept
    {
        if(tree)
            ts_tree_delete(tree);
        tree = other.tree;
        other.tree = nullptr;
        return *this;
    }
};

UsdParseResult::UsdParseResult() = default;

UsdParseResult::~UsdParseResult()
{
    delete m_impl;
    m_impl = nullptr;
}

UsdParseResult::UsdParseResult(UsdParseResult&& other) noexcept : m_impl(other.m_impl)
{
    other.m_impl = nullptr;
}

UsdParseResult& UsdParseResult::operator=(UsdParseResult&& other) noexcept
{
    if(this != &other)
    {
        delete m_impl;
        m_impl = other.m_impl;
        other.m_impl = nullptr;
    }
    return *this;
}

bool UsdParseResult::valid() const
{
    return m_impl && m_impl->tree;
}

std::string UsdParseResult::rootType() const
{
    if(!m_impl || !m_impl->tree)
        return {};
    TSNode root = ts_tree_root_node(m_impl->tree);
    const char* type = ts_node_type(root);
    return type ? std::string(type) : std::string();
}

std::size_t UsdParseResult::rootChildCount() const
{
    if(!m_impl || !m_impl->tree)
        return 0;
    TSNode root = ts_tree_root_node(m_impl->tree);
    return static_cast<std::size_t>(ts_node_child_count(root));
}

std::string UsdParseResult::rootChildType(std::size_t index) const
{
    if(!m_impl || !m_impl->tree)
        return {};
    TSNode root = ts_tree_root_node(m_impl->tree);
    const uint32_t n = ts_node_child_count(root);
    if(index >= static_cast<std::size_t>(n))
        return {};
    const char* type = ts_node_type(ts_node_child(root, static_cast<uint32_t>(index)));
    return type ? std::string(type) : std::string();
}

bool UsdParseResult::hasErrorNode() const
{
    if(!m_impl || !m_impl->tree)
        return false;
    TSNode root = ts_tree_root_node(m_impl->tree);
    return nodeHasErrorRecursive(root);
}

bool UsdParseResult::rootHasChildOfType(const std::string& typeName) const
{
    const std::size_t n = rootChildCount();
    for(std::size_t i = 0; i < n; ++i)
    {
        if(rootChildType(i) == typeName)
            return true;
    }
    return false;
}

bool UsdParseResult::hasRootDescendantOfType(const std::string& typeName) const
{
    if(!m_impl || !m_impl->tree)
        return false;
    TSNode root = ts_tree_root_node(m_impl->tree);
    return nodeHasDescendantOfType(root, typeName.c_str());
}

UsdParseResult parseUsda(const std::string& text)
{
    UsdParseResult result;
    TSParser* parser = ts_parser_new();
    if(!parser)
        return result;
    if(!ts_parser_set_language(parser, tree_sitter_usd()))
    {
        ts_parser_delete(parser);
        return result;
    }
    TSTree* tree =
        ts_parser_parse_string(parser, nullptr, text.data(), static_cast<uint32_t>(text.size()));
    ts_parser_delete(parser);
    if(!tree)
        return result;
    result.m_impl = new UsdParseResult::Impl(tree);
    return result;
}

void* createUsdaParser()
{
    TSParser* p = ts_parser_new();
    if(!p)
        return nullptr;
    if(!ts_parser_set_language(p, tree_sitter_usd()))
    {
        ts_parser_delete(p);
        return nullptr;
    }
    return p;
}

void deleteUsdaParser(void* parser)
{
    if(parser)
        ts_parser_delete(static_cast<TSParser*>(parser));
}

void incrementalParseUsda(UsdParseResult* result,
                          void* parser,
                          const std::string& newText,
                          const std::vector<AppliedEdit>& edits)
{
    if(!result || !parser)
        return;
    TSParser* p = static_cast<TSParser*>(parser);
    TSTree* oldTree = result->m_impl ? result->m_impl->tree : nullptr;
    if(!oldTree)
    {
        TSTree* tree = ts_parser_parse_string(p,
                                              nullptr,
                                              newText.data(),
                                              static_cast<uint32_t>(newText.size()));
        if(tree)
        {
            if(result->m_impl)
            {
                if(result->m_impl->tree)
                    ts_tree_delete(result->m_impl->tree);
                result->m_impl->tree = tree;
            }
            else
                result->m_impl = new UsdParseResult::Impl(tree);
        }
        return;
    }
    TSTree* copy = ts_tree_copy(oldTree);
    if(!copy)
        return;
    for(const AppliedEdit& ae : edits)
    {
        TSInputEdit edit = {};
        edit.start_byte = ae.startByte;
        edit.old_end_byte = ae.oldEndByte;
        edit.new_end_byte = ae.newEndByte;
        edit.start_point = {ae.startRow, ae.startColumn};
        edit.old_end_point = {ae.oldEndRow, ae.oldEndColumn};
        edit.new_end_point = {ae.newEndRow, ae.newEndColumn};
        ts_tree_edit(copy, &edit);
    }
    TSTree* newTree =
        ts_parser_parse_string(p, copy, newText.data(), static_cast<uint32_t>(newText.size()));
    ts_tree_delete(copy);
    if(!newTree)
        return;
    if(result->m_impl->tree)
        ts_tree_delete(result->m_impl->tree);
    result->m_impl->tree = newTree;
}

std::vector<UsdToken> getTokens(const UsdParseResult& result)
{
    std::vector<UsdToken> tokens;
    if(!result.m_impl || !result.m_impl->tree)
        return tokens;
    TSNode root = ts_tree_root_node(result.m_impl->tree);
    collectTokensRecursive(root, tokens);
    return tokens;
}

std::vector<UsdDiagnostic> getDiagnostics(const UsdParseResult& result, const std::string& text)
{
    std::vector<UsdDiagnostic> diagnostics;
    (void)text; /* optional: could include snippet in message */
    if(!result.m_impl || !result.m_impl->tree)
        return diagnostics;
    TSNode root = ts_tree_root_node(result.m_impl->tree);
    collectDiagnosticsRecursive(root, text, diagnostics);
    return diagnostics;
}

DocumentSymbols extractSymbols(const UsdParseResult& result,
                               const std::string& text,
                               const std::string& filePath)
{
    DocumentSymbols out;
    if(!result.m_impl || !result.m_impl->tree)
        return out;
    TSNode root = ts_tree_root_node(result.m_impl->tree);
    const uint32_t n = ts_node_child_count(root);
    for(uint32_t i = 0; i < n; ++i)
        extractPrimsAndPropertiesRecursive(ts_node_child(root, i), text, filePath, "", out);
    return out;
}

NodeAtOffset getNodeAtOffset(const UsdParseResult& result,
                             const std::string& text,
                             std::size_t byteOffset)
{
    NodeAtOffset no;
    if(!result.m_impl || !result.m_impl->tree)
        return no;
    if(byteOffset > text.size())
        return no;
    TSNode root = ts_tree_root_node(result.m_impl->tree);
    TSNode node = ts_node_descendant_for_byte_range(root,
                                                    static_cast<uint32_t>(byteOffset),
                                                    static_cast<uint32_t>(byteOffset));
    if(ts_node_is_null(node))
        return no;
    const char* type = ts_node_type(node);
    if(type)
        no.nodeType = type;
    TSPoint start = ts_node_start_point(node);
    TSPoint end = ts_node_end_point(node);
    no.range.startLine = static_cast<int>(start.row);
    no.range.startColumn = static_cast<int>(start.column);
    no.range.endLine = static_cast<int>(end.row);
    no.range.endColumn = static_cast<int>(end.column);
    return no;
}

std::vector<std::pair<TextRange, std::string>> getAssetPathNodes(const UsdParseResult& result,
                                                                 const std::string& text)
{
    std::vector<std::pair<TextRange, std::string>> out;
    if(!result.m_impl || !result.m_impl->tree)
        return out;
    TSNode root = ts_tree_root_node(result.m_impl->tree);
    collectAssetPathNodesRecursive(root, text, out);
    return out;
}

void collectColorArrayElementsRecursive(
    TSNode node,
    const std::string& text,
    std::vector<std::vector<std::pair<TextRange, std::string>>>& out)
{
    const char* type = ts_node_type(node);
    if(!type)
        return;
    if(std::strcmp(type, "attribute_assignment") == 0 ||
       std::strcmp(type, "attribute_declaration") == 0)
    {
        TSNode typeNode = findChildByType(node, "attribute_type");
        if(!ts_node_is_null(typeNode))
        {
            std::string attrType = nodeText(typeNode, text);
            if(attrType == "color3f[]" || attrType == "color4f[]")
            {
                TSNode listNode = findChildByType(node, "list");
                if(!ts_node_is_null(listNode))
                {
                    std::vector<std::pair<TextRange, std::string>> elems;
                    const uint32_t n = ts_node_child_count(listNode);
                    for(uint32_t i = 0; i < n; ++i)
                    {
                        TSNode child = ts_node_child(listNode, i);
                        const char* childType = ts_node_type(child);
                        if(childType && std::strcmp(childType, "tuple") == 0)
                        {
                            elems.emplace_back(nodeToTextRange(child), nodeText(child, text));
                        }
                    }
                    if(!elems.empty())
                        out.push_back(std::move(elems));
                }
            }
        }
    }
    const uint32_t n = ts_node_child_count(node);
    for(uint32_t i = 0; i < n; ++i)
        collectColorArrayElementsRecursive(ts_node_child(node, i), text, out);
}

std::vector<std::vector<std::pair<TextRange, std::string>>>
getColorArrayElements(const UsdParseResult& result, const std::string& text)
{
    std::vector<std::vector<std::pair<TextRange, std::string>>> out;
    if(!result.m_impl || !result.m_impl->tree)
        return out;
    TSNode root = ts_tree_root_node(result.m_impl->tree);
    collectColorArrayElementsRecursive(root, text, out);
    return out;
}
