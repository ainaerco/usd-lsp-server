#pragma once

#include <string>

/**
 * Convert a filesystem path to a file URI (e.g. for LSP location.uri).
 * On Windows: uses forward slashes and uppercase drive letter so clients
 * treat the URI as absolute (avoids workspace + path concatenation).
 */
std::string pathToUri(const std::string& path);

/**
 * Extract filesystem path from a file URI.
 */
std::string uriToPath(const std::string& uri);
