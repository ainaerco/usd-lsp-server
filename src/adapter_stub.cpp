#include "adapter.hpp"

std::optional<std::string> resolveAssetPath(const std::string& /*assetPath*/)
{
    return std::nullopt;
}

std::optional<std::string> getSchemaDocs(const std::string& /*typeName*/)
{
    return std::nullopt;
}

std::optional<std::string> getAttributeDocs(const std::string& /*primTypeName*/,
                                            const std::string& /*attributeName*/)
{
    return std::nullopt;
}

std::optional<std::vector<std::string>> listShaderNodeNames()
{
    return std::nullopt;
}
