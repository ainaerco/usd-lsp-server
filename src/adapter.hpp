#pragma once

#include <optional>
#include <string>
#include <vector>

/**
 * OpenUSD adapter API. No USD/OpenUSD types appear in this header.
 * All USD access is implemented in adapter_stub.cpp (no USD) or adapter_usd.cpp (with USD).
 * No other source file may include any OpenUSD/USD header.
 */

/** Resolve an asset path (e.g. @path@) to a resolved path or URI. For Phase 5 cross-file. */
std::optional<std::string> resolveAssetPath(const std::string& assetPath);

/** Schema/type documentation for hover (e.g. typeName "Sphere" -> UsdGeomSphere docs). */
std::optional<std::string> getSchemaDocs(const std::string& typeName);

/** Attribute documentation for a prim type and attribute name (hover and future autocomplete). */
std::optional<std::string> getAttributeDocs(const std::string& primTypeName,
                                            const std::string& attributeName);

/** Optional: shader node names for discovery. Stub and initial real impl may return nullopt. */
std::optional<std::vector<std::string>> listShaderNodeNames();
