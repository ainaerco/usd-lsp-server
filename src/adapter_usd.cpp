// Only this file may include OpenUSD/USD headers. No other source in the project may do so.
#include "adapter.hpp"
#include <filesystem>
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
#include <pxr/usd/usd/schemaRegistry.h>
#if defined(_MSC_VER)
#include <excpt.h>
#endif
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>

PXR_NAMESPACE_USING_DIRECTIVE

/** Get prim-level documentation for a shader node from its definition layer (e.g. doc = """..."""
 * on def Shader). */
static std::string getShaderNodeDoc(SdrShaderNodeConstPtr node)
{
    const std::string& defUri = node->GetResolvedDefinitionURI();
    if(defUri.empty())
        return std::string();
    SdfLayerRefPtr layer = SdfLayer::FindOrOpen(defUri);
    if(!layer)
        return std::string();
    SdfPath primPath = SdfPath::AbsoluteRootPath().AppendChild(node->GetIdentifier());
    SdfPrimSpecHandle primSpec = layer->GetPrimAtPath(primPath);
    if(!primSpec)
        return std::string();
    return primSpec->GetDocumentation();
}

/** Get documentation for a shader property: SDR GetHelp() first, then definition layer doc if
 * empty. */
static std::string getShaderPropertyHelp(SdrShaderNodeConstPtr node,
                                         SdrShaderPropertyConstPtr prop,
                                         const std::string& propertyName)
{
    std::string help = prop->GetHelp();
    if(help.empty())
    {
        const std::string& defUri = node->GetResolvedDefinitionURI();
        if(!defUri.empty())
        {
            SdfLayerRefPtr layer = SdfLayer::FindOrOpen(defUri);
            if(layer)
            {
                SdfPath primPath = SdfPath::AbsoluteRootPath().AppendChild(node->GetIdentifier());
                SdfPath attrPath = primPath.AppendProperty(TfToken(propertyName));
                SdfAttributeSpecHandle attrSpec = layer->GetAttributeAtPath(attrPath);
                if(attrSpec)
                    help = attrSpec->GetDocumentation();
            }
        }
    }
    return help;
}

namespace
{

template <typename T, typename F>
std::optional<T> exceptionGuardOptional(F&& f)
{
    try
    {
        return f();
    }
    catch(...)
    {
        return std::nullopt;
    }
}

template <typename F>
bool exceptionGuardBool(F&& f)
{
    try
    {
        return f();
    }
    catch(...)
    {
        return false;
    }
}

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
std::optional<std::pair<std::string, bool>> shaderBareNameAndKind(const std::string& propertyName)
{
    if(propertyName.size() > 8 && propertyName.compare(0, 8, "outputs:") == 0)
        return std::make_pair(propertyName.substr(8), true);
    if(propertyName.size() > 7 && propertyName.compare(0, 7, "inputs:") == 0)
        return std::make_pair(propertyName.substr(7), false);
    return std::nullopt;
}

SdrShaderPropertyConstPtr getShaderProperty(SdrShaderNodeConstPtr node,
                                            const std::string& bareName,
                                            bool isOutput)
{
    const TfToken nameToken(bareName);
    if(isOutput)
        return node->GetShaderOutput(nameToken);
    return node->GetShaderInput(nameToken);
}

/** Strip only the inputs: or outputs: namespace; leave other colons (e.g. in names) unchanged. */
std::string stripInputsOutputsNamespace(const std::string& name)
{
    if(name.size() > 8 && name.compare(0, 8, "outputs:") == 0)
        return name.substr(8);
    if(name.size() > 7 && name.compare(0, 7, "inputs:") == 0)
        return name.substr(7);
    return name;
}

std::string truncateString(const std::string& s, std::size_t maxLen)
{
    if(maxLen == 0 || s.size() <= maxLen)
        return s;
    if(maxLen <= 1)
        return std::string("…");
    return s.substr(0, maxLen - 1) + "…";
}

std::optional<std::string> buildShaderPrimSdrDocsInternal(const std::string& shaderId, int maxPorts)
{
    if(shaderId.empty())
        return std::nullopt;
    SdrRegistry& sdr = SdrRegistry::GetInstance();
    SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
    if(!node)
        return std::nullopt;

    const int portLimit = (maxPorts <= 0) ? std::numeric_limits<int>::max() : maxPorts;

    std::ostringstream out;
    std::string label = node->GetLabel();
    std::string family = node->GetFamily();
    std::string context = node->GetContext();
    std::string sourceType = node->GetSourceType();

    out << "**Shader** `" << shaderId << "`";
    if(!label.empty())
        out << " — " << label;

    std::string nodeDoc = getShaderNodeDoc(node);
    if(!nodeDoc.empty())
        out << "\n\n" << truncateString(nodeDoc, 800);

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
            std::string name = nameToken.GetString();
            SdrShaderPropertyConstPtr prop = node->GetShaderInput(nameToken);
            if(!prop)
                continue;
            --remaining;
            ++shown;
            SdrSdfTypeIndicator indicator = prop->GetTypeAsSdfType();
            std::string typeName = indicator.GetSdfType().GetAsToken().GetString();
            std::string bareName = stripInputsOutputsNamespace(name);
            std::string fullPropName = "inputs:" + bareName;
            std::string help = getShaderPropertyHelp(node, prop, fullPropName);
            std::string defStr = valueToString(prop->GetDefaultValue());
            out << "- ";
            if(!typeName.empty())
                out << "`" << typeName << "` ";
            out << "`" << bareName << "`";
            if(!defStr.empty())
                out << " = `" << truncateString(defStr, 80) << "`";
            if(!help.empty())
                out << "\n\n  " << truncateString(help, 300);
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
            std::string name = nameToken.GetString();
            SdrShaderPropertyConstPtr prop = node->GetShaderOutput(nameToken);
            if(!prop)
                continue;
            --remaining;
            ++shown;
            SdrSdfTypeIndicator indicator = prop->GetTypeAsSdfType();
            std::string typeName = indicator.GetSdfType().GetAsToken().GetString();
            std::string bareName = stripInputsOutputsNamespace(name);
            std::string fullPropName = "outputs:" + bareName;
            std::string help = getShaderPropertyHelp(node, prop, fullPropName);
            out << "- ";
            if(!typeName.empty())
                out << "`" << typeName << "` ";
            out << "`" << bareName << "`";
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

} // namespace

std::optional<std::string> resolveAssetPath(const std::string& assetPath,
                                            const std::string& anchorFilePath)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::string>(
        [&]() -> std::optional<std::string>
        {
#endif
            if(assetPath.empty())
                return std::nullopt;

            // Prefer a robust filesystem-based resolution. On some Windows setups, invoking
            // ArResolver can hard-abort the process if USD plugins/runtime are not configured.
            std::filesystem::path base = std::filesystem::path(anchorFilePath).parent_path();
            std::filesystem::path combined = (base / assetPath).lexically_normal();
            return std::filesystem::absolute(combined).string();
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::string> getAssetInfo(const std::string& assetPath,
                                        const std::string& anchorFilePath)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::string>(
        [&]() -> std::optional<std::string>
        {
#endif
            if(assetPath.empty())
                return std::nullopt;
            std::optional<std::string> resolved = resolveAssetPath(assetPath, anchorFilePath);
            if(!resolved.has_value())
                return std::nullopt;
            return std::string("Resolved: ") + *resolved;
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::string> getSchemaDocs(const std::string& typeName)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::string>(
        [&]() -> std::optional<std::string>
        {
#endif
            if(typeName.empty())
                return std::nullopt;
            const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
            TfToken token(typeName);
            const UsdPrimDefinition* primDef = reg.FindConcretePrimDefinition(token);
            if(!primDef)
                primDef = reg.FindAppliedAPIPrimDefinition(token);
            if(!primDef)
                return std::nullopt;
            std::string doc = primDef->GetDocumentation();
            if(!doc.empty())
                return doc;
            std::ostringstream out;
            out << "Schema type: " << typeName;
            return out.str();
#if defined(_MSC_VER)
        });
#endif
}

bool isRegisteredPrimType(const std::string& typeName)
{
#if defined(_MSC_VER)
    return exceptionGuardBool(
        [&]()
        {
#endif
            if(typeName.empty())
                return false;
            const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
            TfToken token(typeName);
            if(reg.FindConcretePrimDefinition(token))
                return true;
            if(reg.FindAppliedAPIPrimDefinition(token))
                return true;
            return false;
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::string> getAttributeDocs(const std::string& primTypeName,
                                            const std::string& attributeName)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::string>(
        [&]() -> std::optional<std::string>
        {
#endif
            if(primTypeName.empty() || attributeName.empty())
                return std::nullopt;
            const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
            const UsdPrimDefinition* primDef =
                reg.FindConcretePrimDefinition(TfToken(primTypeName));
            if(!primDef)
                primDef = reg.FindAppliedAPIPrimDefinition(TfToken(primTypeName));
            if(!primDef)
                return std::nullopt;
            TfToken propToken(attributeName);
            // GetPropertyDocumentation works for both attributes and relationships (e.g. proxyPrim).
            std::string doc = primDef->GetPropertyDocumentation(propToken);
            if(!doc.empty())
                return doc;
            UsdPrimDefinition::Attribute attrDef = primDef->GetAttributeDefinition(propToken);
            if(attrDef)
            {
                SdfAttributeSpecHandle spec = primDef->GetSchemaAttributeSpec(propToken);
                if(spec)
                {
                    doc = spec->GetDocumentation();
                    if(!doc.empty())
                        return doc;
                }
            }
            else
            {
                UsdPrimDefinition::Relationship relDef =
                    primDef->GetRelationshipDefinition(propToken);
                if(relDef)
                {
                    SdfRelationshipSpecHandle relSpec =
                        primDef->GetSchemaRelationshipSpec(propToken);
                    if(relSpec)
                    {
                        doc = relSpec->GetDocumentation();
                        if(!doc.empty())
                            return doc;
                    }
                }
            }
            return std::nullopt;
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::string> getAttributeSchemaDefault(const std::string& primTypeName,
                                                     const std::string& attributeName)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::string>(
        [&]() -> std::optional<std::string>
        {
#endif
            if(primTypeName.empty() || attributeName.empty())
                return std::nullopt;
            const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
            const UsdPrimDefinition* primDef =
                reg.FindConcretePrimDefinition(TfToken(primTypeName));
            if(!primDef)
                primDef = reg.FindAppliedAPIPrimDefinition(TfToken(primTypeName));
            if(!primDef)
                return std::nullopt;
            SdfAttributeSpecHandle spec = primDef->GetSchemaAttributeSpec(TfToken(attributeName));
            if(!spec || !spec->HasDefaultValue())
                return std::nullopt;
            std::string str = valueToString(spec->GetDefaultValue());
            if(str.empty())
                return std::nullopt;
            return str;
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::string> getAttributeExpectedType(const std::string& primTypeName,
                                                    const std::string& attributeName)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::string>(
        [&]() -> std::optional<std::string>
        {
#endif
            if(primTypeName.empty() || attributeName.empty())
                return std::nullopt;
            const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
            const UsdPrimDefinition* primDef =
                reg.FindConcretePrimDefinition(TfToken(primTypeName));
            if(!primDef)
                primDef = reg.FindAppliedAPIPrimDefinition(TfToken(primTypeName));
            if(!primDef)
                return std::nullopt;
            UsdPrimDefinition::Attribute attrDef =
                primDef->GetAttributeDefinition(TfToken(attributeName));
            if(!attrDef)
                return std::nullopt;
            TfToken typeToken = attrDef.GetTypeNameToken();
            if(typeToken.IsEmpty())
                return std::nullopt;
            return typeToken.GetString();
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::vector<std::string>> getAttributeAllowedTokens(const std::string& primTypeName,
                                                                  const std::string& attributeName)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::vector<std::string>>(
        [&]() -> std::optional<std::vector<std::string>>
        {
#endif
            if(primTypeName.empty() || attributeName.empty())
                return std::nullopt;
            const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
            const UsdPrimDefinition* primDef =
                reg.FindConcretePrimDefinition(TfToken(primTypeName));
            if(!primDef)
                primDef = reg.FindAppliedAPIPrimDefinition(TfToken(primTypeName));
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
#if defined(_MSC_VER)
        });
#endif
}

std::optional<bool> isValidAppliedAPISchema(const std::string& typeName)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<bool>(
        [&]() -> std::optional<bool>
        {
#endif
            if(typeName.empty())
                return false;
            const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
            const UsdPrimDefinition* apiDef = reg.FindAppliedAPIPrimDefinition(TfToken(typeName));
            return apiDef != nullptr;
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::vector<std::string>> listShaderNodeNames()
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::vector<std::string>>(
        [&]() -> std::optional<std::vector<std::string>>
        {
#endif
            // Ensure registry and UsdShade discovery plugins are initialized before querying.
            SdrRegistry& sdr = SdrRegistry::GetInstance();
            SdrStringVec names = sdr.GetShaderNodeNames();
            std::vector<std::string> result;
            result.reserve(names.size());
            for(const std::string& n : names)
                result.push_back(n);
            return result;
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::vector<std::string>> getShaderInputNames(const std::string& shaderId)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::vector<std::string>>(
        [&]() -> std::optional<std::vector<std::string>>
        {
#endif
            if(shaderId.empty())
                return std::nullopt;
            SdrRegistry& sdr = SdrRegistry::GetInstance();
            SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
            if(!node)
                return std::nullopt;
            const SdrTokenVec& inputNames = node->GetShaderInputNames();
            std::vector<std::string> result;
            result.reserve(inputNames.size());
            for(const TfToken& t : inputNames)
                result.push_back(t.GetString());
            return result;
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::vector<std::string>> getShaderOutputNames(const std::string& shaderId)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::vector<std::string>>(
        [&]() -> std::optional<std::vector<std::string>>
        {
#endif
            if(shaderId.empty())
                return std::nullopt;
            SdrRegistry& sdr = SdrRegistry::GetInstance();
            SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
            if(!node)
                return std::nullopt;
            const SdrTokenVec& outputNames = node->GetShaderOutputNames();
            std::vector<std::string> result;
            result.reserve(outputNames.size());
            for(const TfToken& t : outputNames)
                result.push_back(t.GetString());
            return result;
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::string> getShaderAttributeDocs(const std::string& shaderId,
                                                  const std::string& propertyName)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::string>(
        [&]() -> std::optional<std::string>
        {
#endif
            if(shaderId.empty() || propertyName.empty())
                return std::nullopt;
            auto parsed = shaderBareNameAndKind(propertyName);
            if(!parsed || parsed->first.empty())
                return std::nullopt;
            auto [bareName, isOutput] = *parsed;
            SdrRegistry& sdr = SdrRegistry::GetInstance();
            SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
            if(!node)
                return std::nullopt;
            SdrShaderPropertyConstPtr prop = getShaderProperty(node, bareName, isOutput);
            if(!prop)
                return std::nullopt;
            std::string help = getShaderPropertyHelp(node, prop, propertyName);
            if(!help.empty())
                return help;
            return "Shader input/output (no description in SDR).";
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::string> getShaderAttributeExpectedType(const std::string& shaderId,
                                                          const std::string& propertyName)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::string>(
        [&]() -> std::optional<std::string>
        {
#endif
            if(shaderId.empty() || propertyName.empty())
                return std::nullopt;
            auto parsed = shaderBareNameAndKind(propertyName);
            if(!parsed || parsed->first.empty())
                return std::nullopt;
            auto [bareName, isOutput] = *parsed;
            SdrRegistry& sdr = SdrRegistry::GetInstance();
            SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
            if(!node)
                return std::nullopt;
            SdrShaderPropertyConstPtr prop = getShaderProperty(node, bareName, isOutput);
            if(!prop)
                return std::nullopt;
            SdrSdfTypeIndicator indicator = prop->GetTypeAsSdfType();
            return indicator.GetSdfType().GetAsToken().GetString();
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::string> getShaderAttributeDefault(const std::string& shaderId,
                                                     const std::string& propertyName)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::string>(
        [&]() -> std::optional<std::string>
        {
#endif
            if(shaderId.empty() || propertyName.empty())
                return std::nullopt;
            auto parsed = shaderBareNameAndKind(propertyName);
            if(!parsed || parsed->first.empty())
                return std::nullopt;
            auto [bareName, isOutput] = *parsed;
            SdrRegistry& sdr = SdrRegistry::GetInstance();
            SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
            if(!node)
                return std::nullopt;
            SdrShaderPropertyConstPtr prop = getShaderProperty(node, bareName, isOutput);
            if(!prop)
                return std::nullopt;
            const VtValue& def = prop->GetDefaultValue();
            if(def.IsEmpty())
                return std::nullopt;
            std::string str = valueToString(def);
            if(str.empty())
                return std::nullopt;
            return str;
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::vector<std::string>>
getShaderAttributeAllowedTokens(const std::string& shaderId, const std::string& propertyName)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::vector<std::string>>(
        [&]() -> std::optional<std::vector<std::string>>
        {
#endif
            if(shaderId.empty() || propertyName.empty())
                return std::nullopt;
            auto parsed = shaderBareNameAndKind(propertyName);
            if(!parsed || parsed->first.empty())
                return std::nullopt;
            auto [bareName, isOutput] = *parsed;
            SdrRegistry& sdr = SdrRegistry::GetInstance();
            SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
            if(!node)
                return std::nullopt;
            SdrShaderPropertyConstPtr prop = getShaderProperty(node, bareName, isOutput);
            if(!prop)
                return std::nullopt;
            const SdrOptionVec& options = prop->GetOptions();
            if(options.empty())
                return std::nullopt;
            std::vector<std::string> tokens;
            tokens.reserve(options.size());
            for(const auto& opt : options)
                tokens.push_back(opt.first.GetString());
            return tokens;
#if defined(_MSC_VER)
        });
#endif
}

std::optional<std::string> getShaderPrimSdrDocs(const std::string& shaderId, int maxPorts)
{
#if defined(_MSC_VER)
    return exceptionGuardOptional<std::string>(
        [&]() -> std::optional<std::string>
        {
#endif
            static std::unordered_map<std::string, std::string> cache;
            const std::string cacheKey = shaderId + '|' + std::to_string(maxPorts);
            auto it = cache.find(cacheKey);
            if(it != cache.end())
                return it->second;
            std::optional<std::string> built = buildShaderPrimSdrDocsInternal(shaderId, maxPorts);
            if(!built.has_value())
                return std::nullopt;
            cache.emplace(cacheKey, *built);
            return *built;
#if defined(_MSC_VER)
        });
#endif
}
