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
