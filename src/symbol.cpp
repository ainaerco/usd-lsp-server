#include "symbol.hpp"

PrimSymbol::PrimSymbol(std::string primPath, std::string file, TextRange range)
    : m_primPath(std::move(primPath)), m_file(std::move(file)), m_range(range)
{
}

PrimSymbol::PrimSymbol(std::string primPath,
                       std::string file,
                       TextRange range,
                       std::string specifier,
                       std::string typeName)
    : m_primPath(std::move(primPath)), m_file(std::move(file)), m_range(range),
      m_specifier(std::move(specifier)), m_typeName(std::move(typeName))
{
}

const std::string& PrimSymbol::primPath() const
{
    return m_primPath;
}

const std::string& PrimSymbol::file() const
{
    return m_file;
}

const TextRange& PrimSymbol::range() const
{
    return m_range;
}

const std::string& PrimSymbol::specifier() const
{
    return m_specifier;
}

const std::string& PrimSymbol::typeName() const
{
    return m_typeName;
}

std::optional<TextRange> PrimSymbol::typeNameRange() const
{
    return m_typeNameRange;
}

void PrimSymbol::setPrimPath(std::string primPath)
{
    m_primPath = std::move(primPath);
}

void PrimSymbol::setFile(std::string file)
{
    m_file = std::move(file);
}

void PrimSymbol::setRange(TextRange range)
{
    m_range = range;
}

void PrimSymbol::setSpecifier(std::string specifier)
{
    m_specifier = std::move(specifier);
}

void PrimSymbol::setTypeName(std::string typeName)
{
    m_typeName = std::move(typeName);
}

const std::vector<std::string>& PrimSymbol::appliedAPISchemas() const
{
    return m_appliedAPISchemas;
}

void PrimSymbol::setAppliedAPISchemas(std::vector<std::string> appliedAPISchemas)
{
    m_appliedAPISchemas = std::move(appliedAPISchemas);
}

std::optional<TextRange> PrimSymbol::appliedAPISchemaRange(std::size_t index) const
{
    if(index >= m_appliedAPISchemaRanges.size())
        return std::nullopt;
    return m_appliedAPISchemaRanges[index];
}

void PrimSymbol::setAppliedAPISchemaRanges(std::vector<TextRange> ranges)
{
    m_appliedAPISchemaRanges = std::move(ranges);
}

void PrimSymbol::setTypeNameRange(std::optional<TextRange> typeNameRange)
{
    m_typeNameRange = typeNameRange;
}

std::optional<std::string> PrimSymbol::shaderId() const
{
    return m_shaderId;
}

void PrimSymbol::setShaderId(std::optional<std::string> shaderId)
{
    m_shaderId = std::move(shaderId);
}

PropertySymbol::PropertySymbol(std::string primPath,
                               std::string propertyName,
                               std::string propertyType,
                               std::string file,
                               TextRange range)
    : m_primPath(std::move(primPath)), m_propertyName(std::move(propertyName)),
      m_propertyType(std::move(propertyType)), m_file(std::move(file)), m_range(range)
{
}

const std::string& PropertySymbol::primPath() const
{
    return m_primPath;
}

const std::string& PropertySymbol::propertyName() const
{
    return m_propertyName;
}

const std::string& PropertySymbol::propertyType() const
{
    return m_propertyType;
}

const std::string& PropertySymbol::file() const
{
    return m_file;
}

const TextRange& PropertySymbol::range() const
{
    return m_range;
}

std::optional<TextRange> PropertySymbol::typeRange() const
{
    return m_typeRange;
}

void PropertySymbol::setPrimPath(std::string primPath)
{
    m_primPath = std::move(primPath);
}

void PropertySymbol::setPropertyName(std::string propertyName)
{
    m_propertyName = std::move(propertyName);
}

void PropertySymbol::setPropertyType(std::string propertyType)
{
    m_propertyType = std::move(propertyType);
}

void PropertySymbol::setFile(std::string file)
{
    m_file = std::move(file);
}

void PropertySymbol::setRange(TextRange range)
{
    m_range = range;
}

void PropertySymbol::setTypeRange(std::optional<TextRange> typeRange)
{
    m_typeRange = typeRange;
}

std::optional<std::string> PropertySymbol::defaultValue() const
{
    return m_defaultValue;
}

std::optional<TextRange> PropertySymbol::valueRange() const
{
    return m_valueRange;
}

void PropertySymbol::setDefaultValue(std::optional<std::string> defaultValue)
{
    m_defaultValue = std::move(defaultValue);
}

void PropertySymbol::setValueRange(std::optional<TextRange> valueRange)
{
    m_valueRange = valueRange;
}

RelationshipSymbol::RelationshipSymbol(std::string primPath,
                                       std::string name,
                                       std::vector<std::string> targets,
                                       std::string file,
                                       TextRange range)
    : m_primPath(std::move(primPath)), m_name(std::move(name)), m_targets(std::move(targets)),
      m_file(std::move(file)), m_range(range)
{
}

RelationshipSymbol::RelationshipSymbol(std::string primPath,
                                       std::string name,
                                       std::vector<std::string> targets,
                                       std::vector<TextRange> targetRanges,
                                       std::string file,
                                       TextRange range)
    : m_primPath(std::move(primPath)), m_name(std::move(name)), m_targets(std::move(targets)),
      m_targetRanges(std::move(targetRanges)), m_file(std::move(file)), m_range(range)
{
}

const std::string& RelationshipSymbol::primPath() const
{
    return m_primPath;
}

const std::string& RelationshipSymbol::name() const
{
    return m_name;
}

const std::vector<std::string>& RelationshipSymbol::targets() const
{
    return m_targets;
}

const std::string& RelationshipSymbol::file() const
{
    return m_file;
}

const TextRange& RelationshipSymbol::range() const
{
    return m_range;
}

void RelationshipSymbol::setPrimPath(std::string primPath)
{
    m_primPath = std::move(primPath);
}

void RelationshipSymbol::setName(std::string name)
{
    m_name = std::move(name);
}

void RelationshipSymbol::setTargets(std::vector<std::string> targets)
{
    m_targets = std::move(targets);
}

void RelationshipSymbol::setFile(std::string file)
{
    m_file = std::move(file);
}

void RelationshipSymbol::setRange(TextRange range)
{
    m_range = range;
}

const std::vector<TextRange>& RelationshipSymbol::targetRanges() const
{
    return m_targetRanges;
}

void RelationshipSymbol::setTargetRanges(std::vector<TextRange> targetRanges)
{
    m_targetRanges = std::move(targetRanges);
}

ConnectionSymbol::ConnectionSymbol(std::string primPath,
                                     std::string attrName,
                                     std::string connectionPath,
                                     TextRange pathRange,
                                     std::string file,
                                     TextRange range)
    : m_primPath(std::move(primPath)), m_attrName(std::move(attrName)),
      m_connectionPath(std::move(connectionPath)), m_pathRange(pathRange),
      m_file(std::move(file)), m_range(range)
{
}

const std::string& ConnectionSymbol::primPath() const
{
    return m_primPath;
}

const std::string& ConnectionSymbol::attrName() const
{
    return m_attrName;
}

const std::string& ConnectionSymbol::connectionPath() const
{
    return m_connectionPath;
}

const TextRange& ConnectionSymbol::pathRange() const
{
    return m_pathRange;
}

const std::string& ConnectionSymbol::file() const
{
    return m_file;
}

const TextRange& ConnectionSymbol::range() const
{
    return m_range;
}

void ConnectionSymbol::setPrimPath(std::string primPath)
{
    m_primPath = std::move(primPath);
}

void ConnectionSymbol::setAttrName(std::string attrName)
{
    m_attrName = std::move(attrName);
}

void ConnectionSymbol::setConnectionPath(std::string connectionPath)
{
    m_connectionPath = std::move(connectionPath);
}

void ConnectionSymbol::setPathRange(TextRange pathRange)
{
    m_pathRange = pathRange;
}

void ConnectionSymbol::setFile(std::string file)
{
    m_file = std::move(file);
}

void ConnectionSymbol::setRange(TextRange range)
{
    m_range = range;
}
