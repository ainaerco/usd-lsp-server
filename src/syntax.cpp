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
