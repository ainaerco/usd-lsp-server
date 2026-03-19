// Only this file may include OpenUSD/USD headers. No other source in the project may do so.
#include "adapter.hpp"

#include <cassert>
#include <pxr/base/gf/vec2f.h>
#include <pxr/base/gf/vec3f.h>
#include <pxr/base/gf/vec4f.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/stringUtils.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/ar/ar.h>
#include <pxr/usd/ar/assetInfo.h>
#include <pxr/usd/ar/resolvedPath.h>
#include <pxr/usd/ar/resolver.h>
#include <pxr/usd/ar/resolverContextBinder.h>
#include <pxr/usd/sdf/attributeSpec.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/relationshipSpec.h>
#include <pxr/usd/sdr/registry.h>
#include <pxr/usd/sdr/shaderNode.h>
#include <pxr/usd/sdr/shaderProperty.h>
#include <pxr/usd/usd/primDefinition.h>
#include <pxr/usd/usd/schemaBase.h>
#include <pxr/usd/usd/schemaRegistry.h>

#include <filesystem>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>

PXR_NAMESPACE_USING_DIRECTIVE

/** Find prim definition with concrete -> API fallback pattern used by multiple functions. */
static const UsdPrimDefinition* findPrimDefinition(const std::string& primTypeName)
{
    if(primTypeName.empty())
        return nullptr;
    const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
    const TfToken primToken(primTypeName);
    const UsdPrimDefinition* primDef = reg.FindConcretePrimDefinition(primToken);
    if(!primDef)
        primDef = reg.FindAppliedAPIPrimDefinition(primToken);
    return primDef;
}

/** Get prim-level documentation for a shader node from its definition layer (e.g. doc = """..."""
 * on def Shader). */
static std::string getShaderNodeDoc(const SdrShaderNodeConstPtr node)
{
    const std::string& defUri = node->GetResolvedDefinitionURI();
    if(defUri.empty())
        return std::string();
    const SdfLayerRefPtr layer = SdfLayer::FindOrOpen(defUri);
    if(!layer)
        return std::string();
    const SdfPath primPath = SdfPath::AbsoluteRootPath().AppendChild(node->GetIdentifier());
    const SdfPrimSpecHandle primSpec = layer->GetPrimAtPath(primPath);
    if(!primSpec)
        return std::string();
    return primSpec->GetDocumentation();
}

/** Get documentation for a shader property: SDR GetHelp() first, then definition layer doc if
 * empty. */
static std::string getShaderPropertyHelp(const SdrShaderNodeConstPtr node,
                                         const SdrShaderPropertyConstPtr prop,
                                         const std::string& propertyName)
{
    std::string help = prop->GetHelp();
    if(!help.empty())
        return help;
    const std::string& defUri = node->GetResolvedDefinitionURI();
    if(defUri.empty())
        return std::string();
    const SdfLayerRefPtr layer = SdfLayer::FindOrOpen(defUri);
    if(!layer)
        return help;
    const SdfPath primPath = SdfPath::AbsoluteRootPath().AppendChild(node->GetIdentifier());
    const SdfPath attrPath = primPath.AppendProperty(TfToken(propertyName));
    const SdfAttributeSpecHandle attrSpec = layer->GetAttributeAtPath(attrPath);
    if(attrSpec)
        help = attrSpec->GetDocumentation();
    return help;
}

namespace
{

// Constants for string processing
constexpr std::size_t INPUTS_PREFIX_LENGTH = 7;
constexpr std::size_t OUTPUTS_PREFIX_LENGTH = 8;
constexpr std::size_t MAX_DOCS_TRUNCATION = 800;
constexpr std::size_t MAX_HELP_TRUNCATION = 300;
constexpr std::size_t MAX_DEFAULT_TRUNCATION = 80;

constexpr std::string_view INPUTS_PREFIX = "inputs:";
constexpr std::string_view OUTPUTS_PREFIX = "outputs:";
constexpr std::string_view SHADER_DEFAULT_MSG = "Shader input/output (no description in SDR).";

/** Convert schema default VtValue to a short display string. */
std::string valueToString(const VtValue& val)
{
    if(val.IsEmpty())
        return std::string();
    return TfStringify(val);
}

std::string toAbsoluteAnchor(const std::string& anchorFilePath)
{
    std::filesystem::path p(anchorFilePath);
    if(p.is_absolute())
        return p.lexically_normal().string();
    return (std::filesystem::current_path() / p).lexically_normal().string();
}

/** If propertyName has inputs: or outputs: prefix, return (bareName, isOutput). Otherwise nullopt
 * (don't use SDR for other attributes e.g. info:id). */
std::optional<std::pair<std::string, bool>>
shaderBareNameAndKind(const std::string_view propertyName)
{
    if(propertyName.size() > OUTPUTS_PREFIX_LENGTH &&
       propertyName.substr(0, OUTPUTS_PREFIX_LENGTH) == OUTPUTS_PREFIX)
        return std::make_pair(std::string(propertyName.substr(OUTPUTS_PREFIX_LENGTH)), true);
    if(propertyName.size() > INPUTS_PREFIX_LENGTH &&
       propertyName.substr(0, INPUTS_PREFIX_LENGTH) == INPUTS_PREFIX)
        return std::make_pair(std::string(propertyName.substr(INPUTS_PREFIX_LENGTH)), false);
    return std::nullopt;
}

SdrShaderPropertyConstPtr getShaderProperty(const SdrShaderNodeConstPtr node,
                                            const std::string& bareName,
                                            const bool isOutput)
{
    const TfToken nameToken(bareName);
    if(isOutput)
        return node->GetShaderOutput(nameToken);
    return node->GetShaderInput(nameToken);
}

/** Strip only the inputs: or outputs: namespace; leave other colons (e.g. in names) unchanged. */
std::string stripInputsOutputsNamespace(const std::string_view name)
{
    if(name.size() > OUTPUTS_PREFIX_LENGTH &&
       name.substr(0, OUTPUTS_PREFIX_LENGTH) == OUTPUTS_PREFIX)
        return std::string(name.substr(OUTPUTS_PREFIX_LENGTH));
    if(name.size() > INPUTS_PREFIX_LENGTH && name.substr(0, INPUTS_PREFIX_LENGTH) == INPUTS_PREFIX)
        return std::string(name.substr(INPUTS_PREFIX_LENGTH));
    return std::string(name);
}

std::string truncateString(const std::string& s, const std::size_t maxLen)
{
    if(maxLen == 0 || s.size() <= maxLen)
        return s;
    if(maxLen <= 1)
        return std::string("…");
    return s.substr(0, maxLen - 1) + "…";
}

std::optional<std::string> buildShaderPrimSdrDocsInternal(const std::string& shaderId,
                                                          const int maxPorts)
{
    if(shaderId.empty())
        return std::nullopt;
    SdrRegistry& sdr = SdrRegistry::GetInstance();
    const SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
    if(!node)
        return std::nullopt;

    const int portLimit = (maxPorts <= 0) ? std::numeric_limits<int>::max() : maxPorts;

    std::ostringstream out;
    const std::string label = node->GetLabel();
    const std::string family = node->GetFamily();
    const std::string context = node->GetContext();
    const std::string sourceType = node->GetSourceType();

    out << "**Shader** `" << shaderId << "`";
    if(!label.empty())
        out << " — " << label;

    std::string nodeDoc = getShaderNodeDoc(node);
    if(!nodeDoc.empty())
        out << "\n\n" << truncateString(nodeDoc, MAX_DOCS_TRUNCATION);

    if(!family.empty() || !context.empty() || !sourceType.empty())
    {
        out << "\n\n";
        out << "`family`: `" << family << "`";
        if(!context.empty())
            out << " · `context`: `" << context << "`";
        if(!sourceType.empty())
            out << " · `source`: `" << sourceType << "`";
    }

    int remaining = portLimit;

    const SdrTokenVec& inputNames = node->GetShaderInputNames();
    if(!inputNames.empty() && remaining > 0)
    {
        out << "\n\n**Inputs**\n";
        int shown = 0;
        for(const TfToken& nameToken : inputNames)
        {
            if(remaining <= 0)
                break;
            const std::string name = nameToken.GetString();
            const SdrShaderPropertyConstPtr prop = node->GetShaderInput(nameToken);
            if(!prop)
                continue;
            --remaining;
            ++shown;
            const SdrSdfTypeIndicator indicator = prop->GetTypeAsSdfType();
            const std::string typeName = indicator.GetSdfType().GetAsToken().GetString();
            const std::string bareName = stripInputsOutputsNamespace(name);
            const std::string fullPropName = "inputs:" + bareName;
            const std::string help = getShaderPropertyHelp(node, prop, fullPropName);
            const std::string defStr = valueToString(prop->GetDefaultValue());
            out << "- ";
            if(!typeName.empty())
                out << "`" << typeName << "` ";
            out << "`" << bareName << "`";
            if(!defStr.empty())
                out << " = `" << truncateString(defStr, MAX_DEFAULT_TRUNCATION) << "`";
            if(!help.empty())
                out << "\n\n  " << truncateString(help, MAX_HELP_TRUNCATION);
            out << "\n";
        }
        if(static_cast<int>(inputNames.size()) > shown)
            out << "- _and " << (inputNames.size() - static_cast<size_t>(shown))
                << " more inputs…_\n";
    }

    const SdrTokenVec& outputNames = node->GetShaderOutputNames();
    if(!outputNames.empty() && remaining > 0)
    {
        out << "\n**Outputs**\n";
        int shown = 0;
        for(const TfToken& nameToken : outputNames)
        {
            if(remaining <= 0)
                break;
            const std::string name = nameToken.GetString();
            const SdrShaderPropertyConstPtr prop = node->GetShaderOutput(nameToken);
            if(!prop)
                continue;
            --remaining;
            ++shown;
            const SdrSdfTypeIndicator indicator = prop->GetTypeAsSdfType();
            const std::string typeName = indicator.GetSdfType().GetAsToken().GetString();
            const std::string bareName = stripInputsOutputsNamespace(name);
            const std::string fullPropName = "outputs:" + bareName;
            const std::string help = getShaderPropertyHelp(node, prop, fullPropName);
            const std::string defStr = valueToString(prop->GetDefaultValue());
            out << "- ";
            if(!typeName.empty())
                out << "`" << typeName << "` ";
            out << "`" << bareName << "`";
            if(!defStr.empty())
                out << " = `" << truncateString(defStr, MAX_DEFAULT_TRUNCATION) << "`";
            if(!help.empty())
                out << "\n\n  " << truncateString(help, 300);
            out << "\n";
        }
        if(static_cast<int>(outputNames.size()) > shown)
            out << "- _and " << (outputNames.size() - static_cast<size_t>(shown))
                << " more outputs…_\n";
    }

    return out.str();
}

/** Common shader node and property resolution pattern used by multiple functions. */
static std::pair<SdrShaderNodeConstPtr, SdrShaderPropertyConstPtr>
getShaderNodeAndProperty(const std::string& shaderId, const std::string& propertyName)
{
    if(shaderId.empty() || propertyName.empty())
        return {nullptr, nullptr};
    auto parsed = shaderBareNameAndKind(propertyName);
    if(!parsed || parsed->first.empty())
        return {nullptr, nullptr};
    const auto& [bareName, isOutput] = *parsed;
    SdrRegistry& sdr = SdrRegistry::GetInstance();
    SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
    if(!node)
        return {nullptr, nullptr};
    SdrShaderPropertyConstPtr prop = getShaderProperty(node, bareName, isOutput);
    return {node, prop};
}

} // namespace

std::optional<std::string> resolveAssetPath(const std::string& assetPath,
                                            const std::string& anchorFilePath)
{
    if(assetPath.empty())
        return std::nullopt;

    // Prefer a robust filesystem-based resolution. On some Windows setups, invoking
    // ArResolver can hard-abort the process if USD plugins/runtime are not configured.
    std::filesystem::path base = std::filesystem::path(anchorFilePath).parent_path();
    std::filesystem::path combined = (base / assetPath).lexically_normal();
    return std::filesystem::absolute(combined).string();
}

std::optional<std::string> getAssetInfo(const std::string& assetPath,
                                        const std::string& anchorFilePath)
{
    if(assetPath.empty())
        return std::nullopt;
    std::optional<std::string> resolved = resolveAssetPath(assetPath, anchorFilePath);
    if(!resolved.has_value())
        return std::nullopt;
    return std::string("Resolved: ") + *resolved;
}

std::optional<std::string> getSchemaDocs(const std::string& typeName)
{
    if(typeName.empty())
        return std::nullopt;
    const UsdPrimDefinition* primDef = findPrimDefinition(typeName);
    if(!primDef)
        return std::nullopt;
    const std::string doc = primDef->GetDocumentation();
    if(!doc.empty())
        return doc;
    std::ostringstream out;
    out << "Schema type: " << typeName;
    return out.str();
}

bool isRegisteredPrimType(const std::string& typeName)
{
    if(typeName.empty())
        return false;
    return findPrimDefinition(typeName) != nullptr;
}

std::optional<std::string> getAttributeDocs(const std::string& primTypeName,
                                            const std::string& attributeName)
{
    if(primTypeName.empty() || attributeName.empty())
        return std::nullopt;
    const UsdPrimDefinition* primDef = findPrimDefinition(primTypeName);
    if(!primDef)
        return std::nullopt;
    const std::string attrStr(attributeName);
    const TfToken propToken(attrStr);
    // GetPropertyDocumentation works for both attributes and relationships (e.g. proxyPrim).
    const std::string doc = primDef->GetPropertyDocumentation(propToken);
    if(!doc.empty())
        return doc;
    const UsdPrimDefinition::Attribute attrDef = primDef->GetAttributeDefinition(propToken);
    if(attrDef)
    {
        const SdfAttributeSpecHandle spec = primDef->GetSchemaAttributeSpec(propToken);
        if(spec)
        {
            const std::string specDoc = spec->GetDocumentation();
            if(!specDoc.empty())
                return specDoc;
        }
    }
    else
    {
        const UsdPrimDefinition::Relationship relDef =
            primDef->GetRelationshipDefinition(propToken);
        if(relDef)
        {
            const SdfRelationshipSpecHandle relSpec = primDef->GetSchemaRelationshipSpec(propToken);
            if(relSpec)
            {
                const std::string relDoc = relSpec->GetDocumentation();
                if(!relDoc.empty())
                    return relDoc;
            }
        }
    }
    return std::nullopt;
}

std::optional<std::string> getAttributeSchemaDefault(const std::string& primTypeName,
                                                     const std::string& attributeName)
{
    if(primTypeName.empty() || attributeName.empty())
        return std::nullopt;
    const UsdPrimDefinition* primDef = findPrimDefinition(primTypeName);
    if(!primDef)
        return std::nullopt;
    SdfAttributeSpecHandle spec = primDef->GetSchemaAttributeSpec(TfToken(attributeName));
    if(!spec || !spec->HasDefaultValue())
        return std::nullopt;
    std::string str = valueToString(spec->GetDefaultValue());
    if(str.empty())
        return std::nullopt;
    return str;
}

std::optional<std::string> getAttributeExpectedType(const std::string& primTypeName,
                                                    const std::string& attributeName)
{
    if(primTypeName.empty() || attributeName.empty())
        return std::nullopt;
    const UsdPrimDefinition* primDef = findPrimDefinition(primTypeName);
    if(!primDef)
        return std::nullopt;
    UsdPrimDefinition::Attribute attrDef = primDef->GetAttributeDefinition(TfToken(attributeName));
    if(!attrDef)
        return std::nullopt;
    TfToken typeToken = attrDef.GetTypeNameToken();
    if(typeToken.IsEmpty())
        return std::nullopt;
    return typeToken.GetString();
}

std::optional<std::vector<std::string>> getAttributeAllowedTokens(const std::string& primTypeName,
                                                                  const std::string& attributeName)
{
    if(primTypeName.empty() || attributeName.empty())
        return std::nullopt;
    const UsdPrimDefinition* primDef = findPrimDefinition(primTypeName);
    if(!primDef)
        return std::nullopt;
    SdfAttributeSpecHandle spec = primDef->GetSchemaAttributeSpec(TfToken(attributeName));
    if(!spec || !spec->HasAllowedTokens())
        return std::nullopt;
    VtTokenArray allowed = spec->GetAllowedTokens();
    std::vector<std::string> result;
    result.reserve(allowed.size());
    for(const TfToken& t : allowed)
        result.push_back(t.GetString());
    return result;
}

std::optional<bool> isValidAppliedAPISchema(const std::string& typeName)
{
    if(typeName.empty())
        return false;
    const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
    const UsdPrimDefinition* apiDef = reg.FindAppliedAPIPrimDefinition(TfToken(typeName));
    return apiDef != nullptr;
}

std::optional<std::vector<std::string>> listShaderNodeNames()
{
    // Ensure registry and UsdShade discovery plugins are initialized before querying.
    SdrRegistry& sdr = SdrRegistry::GetInstance();
    SdrStringVec names = sdr.GetShaderNodeNames();
    std::vector<std::string> result;
    result.reserve(names.size());
    for(const std::string& n : names)
        result.push_back(n);
    return result;
}

std::optional<std::vector<std::string>> getShaderInputNames(const std::string& shaderId)
{
    if(shaderId.empty())
        return std::nullopt;
    SdrRegistry& sdr = SdrRegistry::GetInstance();
    const SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
    if(!node)
        return std::nullopt;
    const SdrTokenVec& inputNames = node->GetShaderInputNames();
    std::vector<std::string> result;
    result.reserve(inputNames.size());
    for(const TfToken& t : inputNames)
        result.push_back(t.GetString());
    return result;
}

std::optional<std::vector<std::string>> getShaderOutputNames(const std::string& shaderId)
{
    if(shaderId.empty())
        return std::nullopt;
    SdrRegistry& sdr = SdrRegistry::GetInstance();
    const SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
    if(!node)
        return std::nullopt;
    const SdrTokenVec& outputNames = node->GetShaderOutputNames();
    std::vector<std::string> result;
    result.reserve(outputNames.size());
    for(const TfToken& t : outputNames)
        result.push_back(t.GetString());
    return result;
}

std::optional<std::string> getShaderAttributeDocs(const std::string& shaderId,
                                                  const std::string& propertyName)
{
    const auto [node, prop] = getShaderNodeAndProperty(shaderId, propertyName);
    if(!node || !prop)
        return std::nullopt;
    const std::string help = getShaderPropertyHelp(node, prop, propertyName);
    if(!help.empty())
        return help;
    return std::string(SHADER_DEFAULT_MSG);
}

std::optional<std::string> getShaderAttributeExpectedType(const std::string& shaderId,
                                                          const std::string& propertyName)
{
    const auto [node, prop] = getShaderNodeAndProperty(shaderId, propertyName);
    if(!node || !prop)
        return std::nullopt;
    const SdrSdfTypeIndicator indicator = prop->GetTypeAsSdfType();
    return indicator.GetSdfType().GetAsToken().GetString();
}

std::optional<std::string> getShaderAttributeDefault(const std::string& shaderId,
                                                     const std::string& propertyName)
{
    const auto [node, prop] = getShaderNodeAndProperty(shaderId, propertyName);
    if(!node || !prop)
        return std::nullopt;
    const VtValue& def = prop->GetDefaultValue();
    if(def.IsEmpty())
        return std::nullopt;
    const std::string str = valueToString(def);
    if(str.empty())
        return std::nullopt;
    return str;
}

std::optional<std::vector<std::string>>
getShaderAttributeAllowedTokens(const std::string& shaderId, const std::string& propertyName)
{
    const auto [node, prop] = getShaderNodeAndProperty(shaderId, propertyName);
    if(!node || !prop)
        return std::nullopt;
    const SdrOptionVec& options = prop->GetOptions();
    if(options.empty())
        return std::nullopt;
    std::vector<std::string> tokens;
    tokens.reserve(options.size());
    for(const auto& opt : options)
        tokens.push_back(opt.first.GetString());
    return tokens;
}

std::optional<std::vector<std::string>> listConcretePrimTypes()
{
    std::vector<std::string> result;

    // Ensure USD schema registry is properly initialized
    UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();

    // Get all types derived from UsdTyped
    std::set<TfType> types;
    TfType::Find<UsdSchemaBase>().GetAllDerivedTypes(&types);

    for(const TfType& t : types)
    {
        // Convert to schema name (may be empty for non-schema types)
        const TfToken name = UsdSchemaRegistry::GetSchemaTypeName(t);
        if(name.IsEmpty())
            continue;

        // Filter: only concrete prim types
        if(UsdSchemaRegistry::IsConcrete(name))
        {
            result.push_back(name.GetString());
        }
    }
    
    if(result.empty())
        return std::nullopt;
    return result;
}

/** Helper function to check if an auto-apply schema applies to the given prim type */
static bool
autoApplySchemaAppliesToPrimType(const TfToken& schemaName,
                                 const std::string& primTypeName,
                                 const UsdSchemaRegistry::TokenToTokenVectorMap& autoApplySchemas)
{
    auto it = autoApplySchemas.find(schemaName);
    if(it == autoApplySchemas.end())
        return false; // Not an auto-apply schema, so it applies

    // This is an auto-apply schema, check if it applies to the prim type
    const std::vector<TfToken>& applicableTypes = it->second;
    for(const TfToken& applicableType : applicableTypes)
    {
        if(applicableType == TfToken(primTypeName))
        {
            return true;
        }
        // TODO: Check if prim type is derived from applicable type
        // This would require checking TfType inheritance
    }

    return false; // Auto-apply schema doesn't apply to this prim type
}

std::optional<std::vector<std::string>> listAppliedAPISchemas(const std::string& primTypeName)
{
    std::vector<std::string> result;

    // Get all types derived from UsdSchemaBase
    std::set<TfType> types;
    TfType::Find<UsdSchemaBase>().GetAllDerivedTypes(&types);

    // Get auto-apply schemas for filtering if prim type is specified
    const UsdSchemaRegistry::TokenToTokenVectorMap* autoApplySchemas = nullptr;
    if(!primTypeName.empty())
    {
        autoApplySchemas = &UsdSchemaRegistry::GetInstance().GetAutoApplyAPISchemas();
    }

    for(const TfType& t : types)
    {
        // Convert to schema name (may be empty for non-schema types)
        const TfToken name = UsdSchemaRegistry::GetSchemaTypeName(t);
        assert(!name.IsEmpty());

        // Filter: only applied API schema types (not concrete)
        if(UsdSchemaRegistry::IsConcrete(name))
            continue;

        const UsdPrimDefinition* primDef =
            UsdSchemaRegistry::GetInstance().FindAppliedAPIPrimDefinition(name);
        if(!primDef)
            continue;

        // If prim type is specified, filter out auto-apply schemas that don't match
        if(!primTypeName.empty() && autoApplySchemas)
        {
            if(autoApplySchemaAppliesToPrimType(name, primTypeName, *autoApplySchemas))
                continue;
        }

        result.push_back(name.GetString());
    }

    if(result.empty())
        return std::nullopt;
    return result;
}

std::optional<std::string> getShaderPrimSdrDocs(const std::string& shaderId, const int maxPorts)
{
    static std::unordered_map<std::string, std::string> cache;
    const std::string cacheKey = shaderId + '|' + std::to_string(maxPorts);
    const auto it = cache.find(cacheKey);
    if(it != cache.end())
        return it->second;
    const std::optional<std::string> built = buildShaderPrimSdrDocsInternal(shaderId, maxPorts);
    if(!built.has_value())
        return std::nullopt;
    cache.emplace(cacheKey, *built);
    return *built;
}
