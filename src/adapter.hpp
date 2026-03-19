#pragma once

#include <optional>
#include <string>
#include <vector>

/**
 * OpenUSD adapter API. No USD/OpenUSD types appear in this header.
 * All USD access is implemented in adapter_stub.cpp (no USD) or adapter_usd.cpp (with USD).
 * No other source file may include any OpenUSD/USD header.
 */

/**
 * Resolve an asset path (e.g. @path@) to a resolved filesystem path.
 * anchorFilePath is the path of the document containing the asset path (used to resolve relative
 * paths). Returns nullopt if resolution fails.
 */
std::optional<std::string> resolveAssetPath(const std::string& assetPath,
                                            const std::string& anchorFilePath);

/**
 * Asset info for hover (resolved path, version, asset name from the resolver).
 * Returns nullopt if resolution fails or no info is available.
 */
std::optional<std::string> getAssetInfo(const std::string& assetPath,
                                        const std::string& anchorFilePath);

/** Schema/type documentation for hover (e.g. typeName "Sphere" -> UsdGeomSphere docs). */
std::optional<std::string> getSchemaDocs(const std::string& typeName);

/**
 * True if the given type name is a registered concrete or API prim type in USD.
 * Used for diagnostics (unknown prim type). Stub adapter returns true (no validation).
 */
bool isRegisteredPrimType(const std::string& typeName);

/** Attribute documentation for a prim type and attribute name (hover and future autocomplete). */
std::optional<std::string> getAttributeDocs(const std::string& primTypeName,
                                            const std::string& attributeName);

/**
 * Schema default value for an attribute (for hover).
 * Returns a human-readable string of the default, or nullopt if unknown / no default.
 */
std::optional<std::string> getAttributeSchemaDefault(const std::string& primTypeName,
                                                     const std::string& attributeName);

/**
 * Expected attribute type from the prim's schema (for diagnostics).
 * Returns nullopt if the prim type or attribute is unknown (e.g. stub adapter).
 */
std::optional<std::string> getAttributeExpectedType(const std::string& primTypeName,
                                                    const std::string& attributeName);

/**
 * Allowed token values for a token attribute (schema allowedTokens).
 * Returns nullopt if the prim type, attribute, or allowedTokens are unknown.
 */
std::optional<std::vector<std::string>> getAttributeAllowedTokens(const std::string& primTypeName,
                                                                  const std::string& attributeName);

/**
 * Whether the given type name is a known applied API schema (for diagnostics).
 * Returns true if known applied API, false if not (or concrete-only). nullopt if unknown (e.g.
 * stub).
 */
std::optional<bool> isValidAppliedAPISchema(const std::string& typeName);

/** List all registered concrete prim types in USD (for completion). */
std::optional<std::vector<std::string>> listConcretePrimTypes();

/** List all registered applied API schema types in USD (for completion).
 *  If primTypeName is provided, filters out auto-apply schemas that don't match the prim type. */
std::optional<std::vector<std::string>> listAppliedAPISchemas(const std::string& primTypeName = "");

/** Optional: shader node names for discovery. Stub and initial real impl may return nullopt. */
std::optional<std::vector<std::string>> listShaderNodeNames();

/** SDR shader input port names for a shader node identifier (bare names, no "inputs:" prefix). */
std::optional<std::vector<std::string>> getShaderInputNames(const std::string& shaderId);

/** SDR shader output port names for a shader node identifier (bare names, no "outputs:" prefix). */
std::optional<std::vector<std::string>> getShaderOutputNames(const std::string& shaderId);

/**
 * SDR documentation for a shader input or output (hover).
 * propertyName is the bare name (no "inputs:" or "outputs:" prefix).
 * Returns nullopt if SDR is unavailable, shader ID not found, or property is not an input/output.
 */
std::optional<std::string> getShaderAttributeDocs(const std::string& shaderId,
                                                  const std::string& propertyName);

/**
 * Expected type for a shader input or output from SDR (for diagnostics).
 * propertyName can be "inputs:name" or "outputs:name" or bare "name"; prefix is stripped.
 * Returns the Sdf type name (e.g. "float", "color3f", "float2") or nullopt if unknown.
 */
std::optional<std::string> getShaderAttributeExpectedType(const std::string& shaderId,
                                                          const std::string& propertyName);

/**
 * Default value for a shader input or output from SDR (for hover).
 * propertyName can be "inputs:name" or "outputs:name" or bare "name"; prefix is stripped.
 * Returns a human-readable string of the default, or nullopt if none / unknown.
 */
std::optional<std::string> getShaderAttributeDefault(const std::string& shaderId,
                                                     const std::string& propertyName);

/**
 * Allowed token values for a shader input from SDR (for hover).
 * propertyName can be "inputs:name" or "outputs:name" or bare "name"; prefix is stripped.
 * Returns nullopt if unknown or the property has no options (e.g. not a token input).
 */
std::optional<std::vector<std::string>>
getShaderAttributeAllowedTokens(const std::string& shaderId, const std::string& propertyName);

/**
 * Rich SDR documentation for a shader prim identified by info:id.
 * Returns markdown including a summary and input/output port lists, or nullopt if SDR is
 * unavailable or the shader identifier is not known to the registry.
 * maxPorts caps the total number of inputs+outputs listed to keep hovers small.
 */
std::optional<std::string> getShaderPrimSdrDocs(const std::string& shaderId, int maxPorts = 64);
