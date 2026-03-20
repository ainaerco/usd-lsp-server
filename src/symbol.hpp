#pragma once

#include <optional>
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
    /** Applied API schema names from apiSchemas metadata (e.g. ["ModelAPI",
     * "CollectionAPI:expansionRule"]). */
    const std::vector<std::string>& appliedAPISchemas() const;
    /** Source range for the i-th applied API schema entry (for diagnostics). nullopt if index out
     * of range. */
    std::optional<TextRange> appliedAPISchemaRange(std::size_t index) const;
    /** Range of the type name token in source (e.g. "Bla" in `def Bla "Root" {}`). */
    std::optional<TextRange> typeNameRange() const;
    /** Shader ID from info:id attribute (Shader prims only). Set during symbol extraction. */
    std::optional<std::string> shaderId() const;

    void setPrimPath(std::string primPath);
    void setFile(std::string file);
    void setRange(TextRange range);
    void setSpecifier(std::string specifier);
    void setTypeName(std::string typeName);
    void setAppliedAPISchemas(std::vector<std::string> appliedAPISchemas);
    void setAppliedAPISchemaRanges(std::vector<TextRange> ranges);
    void setTypeNameRange(std::optional<TextRange> typeNameRange);
    void setShaderId(std::optional<std::string> shaderId);

private:
    std::string m_primPath;
    std::string m_file;
    TextRange m_range;
    std::string m_specifier;
    std::string m_typeName;
    std::optional<TextRange> m_typeNameRange;
    std::vector<std::string> m_appliedAPISchemas;
    std::vector<TextRange> m_appliedAPISchemaRanges;
    std::optional<std::string> m_shaderId;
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
    /** Range of the type token only (e.g. "float" in "float radius = 1"); empty if not set. */
    std::optional<TextRange> typeRange() const;
    /** Literal default/assigned value (e.g. "perspective" for token projection = "perspective");
     * empty if not set. */
    std::optional<std::string> defaultValue() const;
    /** Range of the value token (for diagnostics). */
    std::optional<TextRange> valueRange() const;

    void setPrimPath(std::string primPath);
    void setPropertyName(std::string propertyName);
    void setPropertyType(std::string propertyType);
    void setFile(std::string file);
    void setRange(TextRange range);
    void setTypeRange(std::optional<TextRange> typeRange);
    void setDefaultValue(std::optional<std::string> defaultValue);
    void setValueRange(std::optional<TextRange> valueRange);

private:
    std::string m_primPath;
    std::string m_propertyName;
    std::string m_propertyType;
    std::string m_file;
    TextRange m_range;
    std::optional<TextRange> m_typeRange;
    std::optional<std::string> m_defaultValue;
    std::optional<TextRange> m_valueRange;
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
    RelationshipSymbol(std::string primPath,
                       std::string name,
                       std::vector<std::string> targets,
                       std::vector<TextRange> targetRanges,
                       std::string file,
                       TextRange range);

    const std::string& primPath() const;
    const std::string& name() const;
    const std::vector<std::string>& targets() const;
    const std::vector<TextRange>& targetRanges() const;
    const std::string& file() const;
    const TextRange& range() const;

    void setPrimPath(std::string primPath);
    void setName(std::string name);
    void setTargets(std::vector<std::string> targets);
    void setTargetRanges(std::vector<TextRange> targetRanges);
    void setFile(std::string file);
    void setRange(TextRange range);

private:
    std::string m_primPath;
    std::string m_name;
    std::vector<std::string> m_targets;
    std::vector<TextRange> m_targetRanges;
    std::string m_file;
    TextRange m_range;
};

class ConnectionSymbol
{
public:
    ConnectionSymbol() = default;
    ConnectionSymbol(std::string primPath,
                     std::string attrName,
                     std::string connectionPath,
                     TextRange pathRange,
                     std::string file,
                     TextRange range);

    const std::string& primPath() const;
    const std::string& attrName() const;
    const std::string& connectionPath() const;
    const TextRange& pathRange() const;
    const std::string& file() const;
    const TextRange& range() const;

    void setPrimPath(std::string primPath);
    void setAttrName(std::string attrName);
    void setConnectionPath(std::string connectionPath);
    void setPathRange(TextRange pathRange);
    void setFile(std::string file);
    void setRange(TextRange range);

private:
    std::string m_primPath;
    std::string m_attrName;
    std::string m_connectionPath;
    TextRange m_pathRange;
    std::string m_file;
    TextRange m_range;
};

struct DocumentSymbols
{
    std::vector<PrimSymbol> prims;
    std::vector<PropertySymbol> properties;
    std::vector<RelationshipSymbol> relationships;
    std::vector<ConnectionSymbol> connections;
};
