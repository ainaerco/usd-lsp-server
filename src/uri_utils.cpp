#include "uri_utils.hpp"
#include <cctype>

std::string uriToPath(const std::string& uri)
{
    const char prefix[] = "file://";
    if(uri.size() > sizeof(prefix) - 1 && uri.compare(0, sizeof(prefix) - 1, prefix) == 0)
    {
        std::string path = uri.substr(sizeof(prefix) - 1);
        while(!path.empty() && path.front() == '/')
            path.erase(0, 1);
        return path;
    }
    return uri;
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
