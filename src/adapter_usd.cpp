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
#include <sstream>

PXR_NAMESPACE_USING_DIRECTIVE

namespace
{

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

} // namespace

std::optional<std::string> resolveAssetPath(const std::string& assetPath,
                                            const std::string& anchorFilePath)
{
    if(assetPath.empty())
        return std::nullopt;
    std::string anchor = anchorFilePath; // toAbsoluteAnchor(anchorFilePath);
    ArResolver& resolver = ArGetResolver();
    ArResolverContext ctx = resolver.CreateDefaultContextForAsset(anchor);
    ArResolverContextBinder binder(ctx);
    ArResolvedPath resolved = resolver.Resolve(assetPath);
    if(!resolved.IsEmpty())
        return resolved.GetPathString();
    // Resolver may return empty for non-existent assets; fallback to path relative to anchor
    std::filesystem::path base = std::filesystem::path(anchor).parent_path();
    std::filesystem::path combined = (base / assetPath).lexically_normal();
    return std::filesystem::absolute(combined).string();
}

std::optional<std::string> getAssetInfo(const std::string& assetPath,
                                        const std::string& anchorFilePath)
{
    if(assetPath.empty())
        return std::nullopt;
    std::string anchor = toAbsoluteAnchor(anchorFilePath);
    ArResolver& resolver = ArGetResolver();
    ArResolverContext ctx = resolver.CreateDefaultContextForAsset(anchor);
    ArResolverContextBinder binder(ctx);
    ArResolvedPath resolved = resolver.Resolve(assetPath);
    if(resolved.IsEmpty())
        return std::nullopt;
    ArAssetInfo info = resolver.GetAssetInfo(assetPath, resolved);
    std::ostringstream out;
    out << "Resolved: " << resolved.GetPathString();
    if(!info.version.empty())
        out << "\nVersion: " << info.version;
    if(!info.assetName.empty())
        out << "\nAsset: " << info.assetName;
    return out.str();
}

std::optional<std::string> getSchemaDocs(const std::string& typeName)
{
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
}

bool isRegisteredPrimType(const std::string& typeName)
{
    if(typeName.empty())
        return false;
    const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
    TfToken token(typeName);
    if(reg.FindConcretePrimDefinition(token))
        return true;
    if(reg.FindAppliedAPIPrimDefinition(token))
        return true;
    return false;
}

std::optional<std::string> getAttributeDocs(const std::string& primTypeName,
                                            const std::string& attributeName)
{
    if(primTypeName.empty() || attributeName.empty())
        return std::nullopt;
    const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
    const UsdPrimDefinition* primDef = reg.FindConcretePrimDefinition(TfToken(primTypeName));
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
        UsdPrimDefinition::Relationship relDef = primDef->GetRelationshipDefinition(propToken);
        if(relDef)
        {
            SdfRelationshipSpecHandle relSpec = primDef->GetSchemaRelationshipSpec(propToken);
            if(relSpec)
            {
                doc = relSpec->GetDocumentation();
                if(!doc.empty())
                    return doc;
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
    const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
    const UsdPrimDefinition* primDef = reg.FindConcretePrimDefinition(TfToken(primTypeName));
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
}

std::optional<std::string> getAttributeExpectedType(const std::string& primTypeName,
                                                    const std::string& attributeName)
{
    if(primTypeName.empty() || attributeName.empty())
        return std::nullopt;
    const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
    const UsdPrimDefinition* primDef = reg.FindConcretePrimDefinition(TfToken(primTypeName));
    if(!primDef)
        primDef = reg.FindAppliedAPIPrimDefinition(TfToken(primTypeName));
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
    const UsdSchemaRegistry& reg = UsdSchemaRegistry::GetInstance();
    const UsdPrimDefinition* primDef = reg.FindConcretePrimDefinition(TfToken(primTypeName));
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
    TfRegistryManager::GetInstance();
    (void)TfType::FindByName("UsdShadeShader");
    SdrRegistry& sdr = SdrRegistry::GetInstance();
    SdrStringVec names = sdr.GetShaderNodeNames();
    std::vector<std::string> result;
    result.reserve(names.size());
    for(const std::string& n : names)
        result.push_back(n);
    return result;
}

std::optional<std::string> getShaderAttributeDocs(const std::string& shaderId,
                                                  const std::string& propertyName)
{
    if(shaderId.empty() || propertyName.empty())
        return std::nullopt;
    auto parsed = shaderBareNameAndKind(propertyName);
    if(!parsed || parsed->first.empty())
        return std::nullopt;
    auto [bareName, isOutput] = *parsed;
    TfRegistryManager::GetInstance();
    (void)TfType::FindByName("UsdShadeShader");
    SdrRegistry& sdr = SdrRegistry::GetInstance();
    SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
    if(!node)
        return std::nullopt;
    SdrShaderPropertyConstPtr prop = getShaderProperty(node, bareName, isOutput);
    if(!prop)
        return std::nullopt;
    std::string help = prop->GetHelp();
    // USDA shader defs use "doc" on attributes; SDR only gets sdrMetadata (not doc). Read from
    // definition layer.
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
                {
                    help = attrSpec->GetDocumentation();
                }
            }
        }
    }
    if(!help.empty())
        return help;
    return "Shader input/output (no description in SDR).";
}

std::optional<std::string> getShaderAttributeExpectedType(const std::string& shaderId,
                                                          const std::string& propertyName)
{
    if(shaderId.empty() || propertyName.empty())
        return std::nullopt;
    auto parsed = shaderBareNameAndKind(propertyName);
    if(!parsed || parsed->first.empty())
        return std::nullopt;
    auto [bareName, isOutput] = *parsed;
    TfRegistryManager::GetInstance();
    (void)TfType::FindByName("UsdShadeShader");
    SdrRegistry& sdr = SdrRegistry::GetInstance();
    SdrShaderNodeConstPtr node = sdr.GetShaderNodeByIdentifier(SdrIdentifier(shaderId));
    if(!node)
        return std::nullopt;
    SdrShaderPropertyConstPtr prop = getShaderProperty(node, bareName, isOutput);
    if(!prop)
        return std::nullopt;
    SdrSdfTypeIndicator indicator = prop->GetTypeAsSdfType();
    return indicator.GetSdfType().GetAsToken().GetString();
}

std::optional<std::string> getShaderAttributeDefault(const std::string& shaderId,
                                                     const std::string& propertyName)
{
    if(shaderId.empty() || propertyName.empty())
        return std::nullopt;
    auto parsed = shaderBareNameAndKind(propertyName);
    if(!parsed || parsed->first.empty())
        return std::nullopt;
    auto [bareName, isOutput] = *parsed;
    TfRegistryManager::GetInstance();
    (void)TfType::FindByName("UsdShadeShader");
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
}

std::optional<std::vector<std::string>>
getShaderAttributeAllowedTokens(const std::string& shaderId, const std::string& propertyName)
{
    if(shaderId.empty() || propertyName.empty())
        return std::nullopt;
    auto parsed = shaderBareNameAndKind(propertyName);
    if(!parsed || parsed->first.empty())
        return std::nullopt;
    auto [bareName, isOutput] = *parsed;
    TfRegistryManager::GetInstance();
    (void)TfType::FindByName("UsdShadeShader");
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
}
