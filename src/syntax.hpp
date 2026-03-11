#pragma once

#include <cstddef>
#include <string>

/**
 * Result of parsing USDA text with tree-sitter-usd.
 * Holds the syntax tree internally; query root and children without exposing C API.
 */
class UsdParseResult
{
public:
    UsdParseResult();
    ~UsdParseResult();
    UsdParseResult(UsdParseResult&& other) noexcept;
    UsdParseResult& operator=(UsdParseResult&& other) noexcept;
    UsdParseResult(const UsdParseResult&) = delete;
    UsdParseResult& operator=(const UsdParseResult&) = delete;

    /** True if a tree was produced (even if it contains ERROR nodes). */
    bool valid() const;

    /** Root node type (e.g. "module") or empty if not valid. */
    std::string rootType() const;

    /** Number of direct children of the root. */
    std::size_t rootChildCount() const;

    /** Type name of the root's child at index, or empty if out of range. */
    std::string rootChildType(std::size_t index) const;

    /** True if the root or any descendant is an ERROR node. */
    bool hasErrorNode() const;

    /** Returns true if any direct child of root has the given type. */
    bool rootHasChildOfType(const std::string& typeName) const;

    /** Returns true if any descendant of root (including root) has the given type. */
    bool hasRootDescendantOfType(const std::string& typeName) const;

private:
    struct Impl;
    Impl* m_impl = nullptr;

    friend UsdParseResult parseUsda(const std::string& text);
};

/** Parse USDA source text; returns a result holding the syntax tree (or invalid on failure). */
UsdParseResult parseUsda(const std::string& text);
