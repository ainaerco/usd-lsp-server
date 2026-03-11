#pragma once

#include <string>
#include <vector>

struct TextRange
{
    int startLine = 0;
    int startColumn = 0;
    int endLine = 0;
    int endColumn = 0;
};

class PrimSymbol
{
public:
    PrimSymbol() = default;
    PrimSymbol(std::string primPath, std::string file, TextRange range);
    PrimSymbol(std::string primPath,
               std::string file,
               TextRange range,
               std::string specifier,
               std::string typeName);

    const std::string& primPath() const;
    const std::string& file() const;
    const TextRange& range() const;
    const std::string& specifier() const;
    const std::string& typeName() const;

    void setPrimPath(std::string primPath);
    void setFile(std::string file);
    void setRange(TextRange range);
    void setSpecifier(std::string specifier);
    void setTypeName(std::string typeName);

private:
    std::string m_primPath;
    std::string m_file;
    TextRange m_range;
    std::string m_specifier;
    std::string m_typeName;
};

class PropertySymbol
{
public:
    PropertySymbol() = default;
    PropertySymbol(std::string primPath,
                   std::string propertyName,
                   std::string propertyType,
                   std::string file,
                   TextRange range);

    const std::string& primPath() const;
    const std::string& propertyName() const;
    const std::string& propertyType() const;
    const std::string& file() const;
    const TextRange& range() const;

    void setPrimPath(std::string primPath);
    void setPropertyName(std::string propertyName);
    void setPropertyType(std::string propertyType);
    void setFile(std::string file);
    void setRange(TextRange range);

private:
    std::string m_primPath;
    std::string m_propertyName;
    std::string m_propertyType;
    std::string m_file;
    TextRange m_range;
};

class RelationshipSymbol
{
public:
    RelationshipSymbol() = default;
    RelationshipSymbol(std::string primPath,
                       std::string name,
                       std::vector<std::string> targets,
                       std::string file,
                       TextRange range);

    const std::string& primPath() const;
    const std::string& name() const;
    const std::vector<std::string>& targets() const;
    const std::string& file() const;
    const TextRange& range() const;

    void setPrimPath(std::string primPath);
    void setName(std::string name);
    void setTargets(std::vector<std::string> targets);
    void setFile(std::string file);
    void setRange(TextRange range);

private:
    std::string m_primPath;
    std::string m_name;
    std::vector<std::string> m_targets;
    std::string m_file;
    TextRange m_range;
};

struct DocumentSymbols
{
    std::vector<PrimSymbol> prims;
    std::vector<PropertySymbol> properties;
    std::vector<RelationshipSymbol> relationships;
};
