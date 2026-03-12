// Only this file may include OpenUSD/USD headers. No other source in the project may do so.
#include "adapter.hpp"
#include <filesystem>
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/stringUtils.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/usd/ar/ar.h>
#include <pxr/usd/ar/assetInfo.h>
#include <pxr/usd/ar/resolvedPath.h>
#include <pxr/usd/ar/resolver.h>
#include <pxr/usd/ar/resolverContextBinder.h>
#include <pxr/usd/sdf/attributeSpec.h>
#include <pxr/usd/sdf/relationshipSpec.h>
#include <pxr/usd/sdr/registry.h>
#include <pxr/usd/usd/primDefinition.h>
#include <pxr/usd/usd/schemaRegistry.h>
#include <sstream>

namespace
{
const pxr::UsdSchemaRegistry& getRegistry()
{
    return pxr::UsdSchemaRegistry::GetInstance();
}

/** Convert schema default VtValue to a short display string. */
std::string valueToString(const pxr::VtValue& val)
{
    if(val.IsEmpty())
        return std::string();
#define TRY_TYPE(T)                                                                                \
    if(val.IsHolding<T>())                                                                         \
    return pxr::TfStringify(val.UncheckedGet<T>())
    TRY_TYPE(bool);
    TRY_TYPE(int);
    TRY_TYPE(int64_t);
    TRY_TYPE(unsigned int);
    TRY_TYPE(float);
    TRY_TYPE(double);
    TRY_TYPE(std::string);
    if(val.IsHolding<pxr::TfToken>())
        return val.UncheckedGet<pxr::TfToken>().GetString();
#undef TRY_TYPE
    return val.GetTypeName();
}
} // namespace

namespace
{
std::string toAbsoluteAnchor(const std::string& anchorFilePath)
{
    std::filesystem::path p(anchorFilePath);
    if(p.is_absolute())
        return p.lexically_normal().string();
    return (std::filesystem::current_path() / p).lexically_normal().string();
}
} // namespace

std::optional<std::string> resolveAssetPath(const std::string& assetPath,
                                            const std::string& anchorFilePath)
{
    if(assetPath.empty())
        return std::nullopt;
    std::string anchor = toAbsoluteAnchor(anchorFilePath);
    pxr::ArResolver& resolver = pxr::ArGetResolver();
    pxr::ArResolverContext ctx = resolver.CreateDefaultContextForAsset(anchor);
    pxr::ArResolverContextBinder binder(ctx);
    pxr::ArResolvedPath resolved = resolver.Resolve(assetPath);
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
    pxr::ArResolver& resolver = pxr::ArGetResolver();
    pxr::ArResolverContext ctx = resolver.CreateDefaultContextForAsset(anchor);
    pxr::ArResolverContextBinder binder(ctx);
    pxr::ArResolvedPath resolved = resolver.Resolve(assetPath);
    if(resolved.IsEmpty())
        return std::nullopt;
    pxr::ArAssetInfo info = resolver.GetAssetInfo(assetPath, resolved);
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
    const pxr::UsdSchemaRegistry& reg = getRegistry();
    pxr::TfToken token(typeName);
    const pxr::UsdPrimDefinition* primDef = reg.FindConcretePrimDefinition(token);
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
    const pxr::UsdSchemaRegistry& reg = getRegistry();
    pxr::TfToken token(typeName);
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
    const pxr::UsdSchemaRegistry& reg = getRegistry();
    const pxr::UsdPrimDefinition* primDef =
        reg.FindConcretePrimDefinition(pxr::TfToken(primTypeName));
    if(!primDef)
        primDef = reg.FindAppliedAPIPrimDefinition(pxr::TfToken(primTypeName));
    if(!primDef)
        return std::nullopt;
    pxr::TfToken propToken(attributeName);
    // GetPropertyDocumentation works for both attributes and relationships (e.g. proxyPrim).
    std::string doc = primDef->GetPropertyDocumentation(propToken);
    if(!doc.empty())
        return doc;
    pxr::UsdPrimDefinition::Attribute attrDef = primDef->GetAttributeDefinition(propToken);
    if(attrDef)
    {
        pxr::SdfAttributeSpecHandle spec = primDef->GetSchemaAttributeSpec(propToken);
        if(spec)
        {
            doc = spec->GetDocumentation();
            if(!doc.empty())
                return doc;
        }
    }
    else
    {
        pxr::UsdPrimDefinition::Relationship relDef = primDef->GetRelationshipDefinition(propToken);
        if(relDef)
        {
            pxr::SdfRelationshipSpecHandle relSpec = primDef->GetSchemaRelationshipSpec(propToken);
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
    const pxr::UsdSchemaRegistry& reg = getRegistry();
    const pxr::UsdPrimDefinition* primDef =
        reg.FindConcretePrimDefinition(pxr::TfToken(primTypeName));
    if(!primDef)
        primDef = reg.FindAppliedAPIPrimDefinition(pxr::TfToken(primTypeName));
    if(!primDef)
        return std::nullopt;
    pxr::SdfAttributeSpecHandle spec = primDef->GetSchemaAttributeSpec(pxr::TfToken(attributeName));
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
    const pxr::UsdSchemaRegistry& reg = getRegistry();
    const pxr::UsdPrimDefinition* primDef =
        reg.FindConcretePrimDefinition(pxr::TfToken(primTypeName));
    if(!primDef)
        primDef = reg.FindAppliedAPIPrimDefinition(pxr::TfToken(primTypeName));
    if(!primDef)
        return std::nullopt;
    pxr::UsdPrimDefinition::Attribute attrDef =
        primDef->GetAttributeDefinition(pxr::TfToken(attributeName));
    if(!attrDef)
        return std::nullopt;
    pxr::TfToken typeToken = attrDef.GetTypeNameToken();
    if(typeToken.IsEmpty())
        return std::nullopt;
    return typeToken.GetString();
}

std::optional<std::vector<std::string>> getAttributeAllowedTokens(const std::string& primTypeName,
                                                                  const std::string& attributeName)
{
    if(primTypeName.empty() || attributeName.empty())
        return std::nullopt;
    const pxr::UsdSchemaRegistry& reg = getRegistry();
    const pxr::UsdPrimDefinition* primDef =
        reg.FindConcretePrimDefinition(pxr::TfToken(primTypeName));
    if(!primDef)
        primDef = reg.FindAppliedAPIPrimDefinition(pxr::TfToken(primTypeName));
    if(!primDef)
        return std::nullopt;
    pxr::SdfAttributeSpecHandle spec = primDef->GetSchemaAttributeSpec(pxr::TfToken(attributeName));
    if(!spec || !spec->HasAllowedTokens())
        return std::nullopt;
    pxr::VtTokenArray allowed = spec->GetAllowedTokens();
    std::vector<std::string> result;
    result.reserve(allowed.size());
    for(const pxr::TfToken& t : allowed)
        result.push_back(t.GetString());
    return result;
}

std::optional<bool> isValidAppliedAPISchema(const std::string& typeName)
{
    if(typeName.empty())
        return false;
    const pxr::UsdSchemaRegistry& reg = getRegistry();
    const pxr::UsdPrimDefinition* apiDef = reg.FindAppliedAPIPrimDefinition(pxr::TfToken(typeName));
    return apiDef != nullptr;
}

std::optional<std::vector<std::string>> listShaderNodeNames()
{
    // Ensure registry and UsdShade discovery plugins are initialized before querying.
    pxr::TfRegistryManager::GetInstance();
    (void)pxr::TfType::FindByName("UsdShadeShader");
    pxr::SdrRegistry& sdr = pxr::SdrRegistry::GetInstance();
    pxr::SdrStringVec names = sdr.GetShaderNodeNames();
    std::vector<std::string> result;
    result.reserve(names.size());
    for(const std::string& n : names)
        result.push_back(n);
    return result;
}
