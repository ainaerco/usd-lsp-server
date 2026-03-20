#include "uri_utils.hpp"
#include <cctype>
#include <cstdlib>

#include <string>
#include <string_view>
#include <cstdlib>

#include <string>
#include <string_view>
#include <cstdlib>

std::string uriToPath(const std::string& uri)
{
    constexpr std::string_view prefix = "file://";

    // C++17-compatible prefix check
    if (uri.compare(0, prefix.size(), prefix) != 0)
        return uri;

    std::string path(uri.substr(prefix.size()));

    // Remove leading slashes
    path.erase(0, path.find_first_not_of('/'));

    std::string decoded;
    decoded.reserve(path.size());

    for (size_t i = 0; i < path.size(); ++i) {
        if (path[i] == '%' && i + 2 < path.size()) {
            char hex[3] = { path[i + 1], path[i + 2], '\0' };

            char* end = nullptr;
            long val = std::strtol(hex, &end, 16);

            if (*end == '\0' && val >= 0 && val <= 255) {
                decoded += static_cast<char>(val);
                i += 2;
                continue;
            }
        }

        decoded += path[i];
    }

    return decoded;
}

std::string pathToUri(const std::string& path)
{
    if(path.empty())
        return "file://";
    std::string normalized = path;
#if defined(_WIN32) || defined(_WIN64)
    /* File URIs must use forward slashes (RFC 3986). Backslashes can cause
     * clients to misparse the URI and treat the path as relative, producing
     * workspace + path (e.g. E:\dev\usd-lsp-server\e:\usd-examples\...). */
    for(char& c : normalized)
        if(c == '\\')
            c = '/';
    /* Uppercase drive letter so file URI is unambiguously absolute (e.g. file:///E:/...). */
    if(normalized.size() >= 2 && normalized[1] == ':')
        normalized[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(normalized[0])));
#endif
    std::string u = "file://";
    if(normalized.size() >= 2 && normalized[1] == ':')
        u += "/";
    u += normalized;
    return u;
}
