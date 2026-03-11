// Only this file may include OpenUSD/USD headers. No other source in the project may do so.
#include "adapter.hpp"
#include <pxr/base/tf/token.h>
#include <pxr/usd/ar/ar.h>
#include <pxr/usd/ar/resolvedPath.h>
#include <pxr/usd/ar/resolver.h>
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
} // namespace

std::optional<std::string> resolveAssetPath(const std::string& assetPath)
{
    pxr::ArResolver& resolver = pxr::ArGetResolver();
    pxr::ArResolvedPath resolved = resolver.Resolve(assetPath);
    if(resolved.IsEmpty())
        return std::nullopt;
    return resolved.GetPathString();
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
    std::ostringstream out;
    out << "Schema type: " << typeName;
    return out.str();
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
    pxr::UsdPrimDefinition::Attribute attrDef =
        primDef->GetAttributeDefinition(pxr::TfToken(attributeName));
    if(!attrDef)
        return std::nullopt;
    std::ostringstream out;
    out << "Attribute: " << attributeName;
    pxr::TfToken typeToken = attrDef.GetTypeNameToken();
    if(!typeToken.IsEmpty())
        out << " (" << typeToken.GetString() << ")";
    return out.str();
}

std::optional<std::vector<std::string>> listShaderNodeNames()
{
    // Query SdrRegistry (UsdShade / shader discovery) for all known shader node names.
    pxr::SdrRegistry& sdr = pxr::SdrRegistry::GetInstance();
    pxr::SdrStringVec names = sdr.GetShaderNodeNames();
    std::vector<std::string> result;
    result.reserve(names.size());
    for(const std::string& n : names)
        result.push_back(n);
    return result;
}
