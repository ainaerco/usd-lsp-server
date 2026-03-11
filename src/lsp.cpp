#include "lsp.hpp"
#include "document.hpp"
#include "navigation.hpp"
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <unordered_map>

using json = nlohmann::json;

namespace
{
std::unordered_map<std::string, Document> g_documents;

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
    std::string u = "file://";
    if(path.size() >= 2 && path[1] == ':')
        u += "/";
    u += path;
    return u;
}

bool readHeaderLine(std::istream& in, std::string& key, std::string& value)
{
    std::string line;
    if(!std::getline(in, line))
        return false;
    if(!line.empty() && line.back() == '\r')
        line.pop_back();
    if(line.empty())
        return false;
    std::size_t colon = line.find(':');
    if(colon == std::string::npos)
        return false;
    key = line.substr(0, colon);
    value = line.substr(colon + 1);
    while(!value.empty() && (value.front() == ' ' || value.front() == '\t'))
        value.erase(0, 1);
    return true;
}

bool readLspMessage(std::istream& in, std::string& body)
{
    body.clear();
    std::string key, value;
    long contentLength = -1;
    while(readHeaderLine(in, key, value))
    {
        if(key == "Content-Length")
            contentLength = std::stol(value);
        else if(key == "Content-Type")
            ;
    }
    if(contentLength <= 0)
        return false;
    body.resize(static_cast<std::size_t>(contentLength));
    in.read(&body[0], contentLength);
    return static_cast<std::size_t>(in.gcount()) == body.size();
}

void sendResponse(std::ostream& out, const json& result, int id)
{
    json msg;
    msg["jsonrpc"] = "2.0";
    msg["id"] = id;
    msg["result"] = result;
    std::string s = msg.dump();
    out << "Content-Length: " << s.size() << "\r\n\r\n" << s << std::flush;
}

void sendError(std::ostream& out, int code, const std::string& message, int id)
{
    json err;
    err["code"] = code;
    err["message"] = message;
    json msg;
    msg["jsonrpc"] = "2.0";
    msg["id"] = id;
    msg["error"] = err;
    std::string s = msg.dump();
    out << "Content-Length: " << s.size() << "\r\n\r\n" << s << std::flush;
}

json locationToLsp(const std::string& file, const TextRange& range)
{
    json j;
    j["uri"] = pathToUri(file);
    j["range"]["start"]["line"] = range.startLine;
    j["range"]["start"]["character"] = range.startColumn;
    j["range"]["end"]["line"] = range.endLine;
    j["range"]["end"]["character"] = range.endColumn;
    return j;
}

json handleInitialize(int id)
{
    json result;
    result["capabilities"]["definitionProvider"] = true;
    result["capabilities"]["hoverProvider"] = true;
    result["capabilities"]["textDocumentSync"] = 2;
    return result;
}

void handleDidOpen(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string text = params["textDocument"]["text"].get<std::string>();
    std::string path = uriToPath(uri);
    g_documents[uri] = Document(text, path);
}

void handleDidChange(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    auto it = g_documents.find(uri);
    if(it == g_documents.end())
        return;
    const json& changes = params["contentChanges"];
    if(!changes.is_array() || changes.empty())
        return;
    const std::string& currentText = it->second.text();
    std::vector<TextEdit> edits;
    for(const auto& c : changes)
    {
        TextEdit e;
        e.newText = c["text"].get<std::string>();
        if(c.contains("range") && !c["range"].is_null())
        {
            e.startLine = c["range"]["start"]["line"].get<int>();
            e.startColumn = c["range"]["start"]["character"].get<int>();
            e.endLine = c["range"]["end"]["line"].get<int>();
            e.endColumn = c["range"]["end"]["character"].get<int>();
        }
        else
        {
            // Full document replacement (LSP: omitted range means replace entire document)
            e.startLine = 0;
            e.startColumn = 0;
            auto [endLine, endColumn] = offsetToPoint(currentText, currentText.size());
            e.endLine = endLine;
            e.endColumn = endColumn;
        }
        edits.push_back(e);
    }
    it->second.applyEdits(edits);
}

json handleDefinition(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    int line = params["position"]["line"].get<int>();
    int column = params["position"]["character"].get<int>();
    auto it = g_documents.find(uri);
    if(it == g_documents.end())
        return json(nullptr);
    std::optional<Location> loc = resolveDefinition(it->second, line, column);
    if(!loc.has_value())
        return json(nullptr);
    return locationToLsp(loc->file, loc->range);
}

json handleHover(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    int line = params["position"]["line"].get<int>();
    int column = params["position"]["character"].get<int>();
    auto it = g_documents.find(uri);
    if(it == g_documents.end())
        return json(nullptr);
    std::optional<HoverInfo> hover = getHover(it->second, line, column);
    if(!hover.has_value())
        return json(nullptr);
    json result;
    result["contents"]["kind"] = "plaintext";
    result["contents"]["value"] = hover->contents;
    result["range"]["start"]["line"] = hover->range.startLine;
    result["range"]["start"]["character"] = hover->range.startColumn;
    result["range"]["end"]["line"] = hover->range.endLine;
    result["range"]["end"]["character"] = hover->range.endColumn;
    return result;
}
} // namespace

void runLspStdio()
{
    while(true)
    {
        std::string body;
        if(!readLspMessage(std::cin, body))
            break;
        json msg;
        try
        {
            msg = json::parse(body);
        }
        catch(const json::parse_error&)
        {
            continue;
        }
        std::string method = msg.value("method", "");
        json params = msg.value("params", json::object());
        int id = -1;
        if(msg.contains("id") && !msg["id"].is_null())
            id = msg["id"].get<int>();

        if(!method.empty() && id >= 0)
        {
            json result = nullptr;
            if(method == "initialize")
                result = handleInitialize(id);
            else if(method == "textDocument/definition")
                result = handleDefinition(params);
            else if(method == "textDocument/hover")
                result = handleHover(params);
            // Future: textDocument/completion — use adapter getAttributeDocs/listShaderNodeNames
            // for attribute list for current prim type and shader discovery.
            else
                result = json(nullptr);
            sendResponse(std::cout, result, id);
        }
        else if(!method.empty())
        {
            if(method == "initialized")
                ;
            else if(method == "textDocument/didOpen")
                handleDidOpen(params);
            else if(method == "textDocument/didChange")
                handleDidChange(params);
        }
    }
}
