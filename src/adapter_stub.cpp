#include "adapter.hpp"
#include <filesystem>
#include <optional>
#include <vector>

std::optional<std::string> resolveAssetPath(const std::string& assetPath,
                                            const std::string& anchorFilePath)
{
    if(assetPath.empty())
        return std::nullopt;
    std::filesystem::path anchor(anchorFilePath);
    std::filesystem::path base =
        anchor.has_parent_path() ? anchor.parent_path() : std::filesystem::current_path();
    std::filesystem::path resolved = (base / assetPath).lexically_normal();
    return resolved.string();
}

std::optional<std::string> getAssetInfo(const std::string& assetPath,
                                        const std::string& anchorFilePath)
{
    std::optional<std::string> resolved = resolveAssetPath(assetPath, anchorFilePath);
    if(!resolved.has_value())
        return std::nullopt;
    return "Resolved: " + *resolved;
}

std::optional<std::string> getSchemaDocs(const std::string& /*typeName*/)
{
    return std::nullopt;
}

bool isRegisteredPrimType(const std::string& /*typeName*/)
{
    return true; /* Stub: no USD schema; skip unknown-type diagnostics. */
}

std::optional<std::string> getAttributeDocs(const std::string& /*primTypeName*/,
                                            const std::string& /*attributeName*/)
{
    return std::nullopt;
}

std::optional<std::string> getAttributeSchemaDefault(const std::string& /*primTypeName*/,
                                                     const std::string& /*attributeName*/)
{
    return std::nullopt;
}

std::optional<std::string> getAttributeExpectedType(const std::string& /*primTypeName*/,
                                                    const std::string& /*attributeName*/)
{
    return std::nullopt;
}

std::optional<std::vector<std::string>>
getAttributeAllowedTokens(const std::string& /*primTypeName*/, const std::string& /*attributeName*/)
{
    return std::nullopt;
}

std::optional<bool> isValidAppliedAPISchema(const std::string& /*typeName*/)
{
    return std::nullopt;
}

std::optional<std::vector<std::string>> listConcretePrimTypes()
{
    return std::nullopt;
}

std::optional<std::vector<std::string>> listAppliedAPISchemas(const std::string& /*primTypeName*/)
{
    return std::nullopt;
}

std::optional<std::vector<std::string>> listShaderNodeNames()
{
    return std::nullopt;
}

std::optional<std::vector<std::string>> getShaderInputNames(const std::string& /*shaderId*/)
{
    return std::nullopt;
}

std::optional<std::vector<std::string>> getShaderOutputNames(const std::string& /*shaderId*/)
{
    return std::nullopt;
}

std::optional<std::string> getShaderAttributeDocs(const std::string& /*shaderId*/,
                                                  const std::string& /*propertyName*/)
{
    return std::nullopt;
}

std::optional<std::string> getShaderAttributeExpectedType(const std::string& /*shaderId*/,
                                                          const std::string& /*propertyName*/)
{
    return std::nullopt;
}

std::optional<std::string> getShaderAttributeDefault(const std::string& /*shaderId*/,
                                                     const std::string& /*propertyName*/)
{
    return std::nullopt;
}

std::optional<std::vector<std::string>> getShaderAttributeAllowedTokens(
    const std::string& /*shaderId*/, const std::string& /*propertyName*/)
{
    return std::nullopt;
}

std::optional<std::string> getShaderPrimSdrDocs(const std::string& /*shaderId*/, int /*maxPorts*/)
{
    return std::nullopt;
}
