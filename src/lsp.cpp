#include "lsp.hpp"
#include "adapter.hpp"
#include "color_provider.hpp"
#include "completion.hpp"
#include "diagnostics.hpp"
#include "document.hpp"
#include "navigation.hpp"
#include "syntax.hpp"
#include "uri_utils.hpp"
#include <cctype>
#include <filesystem>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <unordered_map>

using json = nlohmann::json;

/** Semantic token types; index in this array is the tokenType in LSP encoding. */
static const char* const g_semanticTokenTypes[] =
    {"keyword", "comment", "string", "variable", "type", "number", "property"};
static const std::size_t g_semanticTokenTypeCount =
    sizeof(g_semanticTokenTypes) / sizeof(g_semanticTokenTypes[0]);

namespace
{
std::unordered_map<std::string, Document> g_documents;

/** Normalize file URI for use as map key so lookup succeeds regardless of client casing (e.g. E:/
 * vs e:/). */
std::string normalizeDocUri(const std::string& uri)
{
    const char prefix[] = "file://";
    if(uri.size() <= sizeof(prefix) - 1 || uri.compare(0, sizeof(prefix) - 1, prefix) != 0)
        return uri;
    std::string path = uri.substr(sizeof(prefix) - 1);
    while(!path.empty() && path.front() == '/')
        path.erase(0, 1);
#if defined(_WIN32) || defined(_WIN64)
    /* Lowercase drive letter so file:///E:/ and file:///e:/ match. */
    if(path.size() >= 2 && path[1] == ':')
        path[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(path[0])));
#endif
    std::string out = "file:///";
    if(path.size() >= 2 && path[1] == ':')
        out.pop_back(); /* file:///E:/ not file:////E:/ */
    out += path;
    return out;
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

void sendNotification(std::ostream& out, const std::string& method, const json& params)
{
    json msg;
    msg["jsonrpc"] = "2.0";
    msg["method"] = method;
    msg["params"] = params;
    std::string s = msg.dump();
    out << "Content-Length: " << s.size() << "\r\n\r\n" << s << std::flush;
}

void publishDiagnosticsForDocument(std::ostream& out, const std::string& uri, const Document& doc)
{
    std::vector<LspDiagnostic> diags = getDocumentDiagnostics(doc);
    json arr = json::array();
    for(const LspDiagnostic& d : diags)
    {
        json item;
        item["range"]["start"]["line"] = d.range.startLine;
        item["range"]["start"]["character"] = d.range.startColumn;
        item["range"]["end"]["line"] = d.range.endLine;
        item["range"]["end"]["character"] = d.range.endColumn;
        item["message"] = d.message;
        item["severity"] = d.severity;
        arr.push_back(std::move(item));
    }
    sendNotification(out, "textDocument/publishDiagnostics", {{"uri", uri}, {"diagnostics", arr}});
}

json locationToLsp(const std::string& file, const TextRange& range)
{
    /* Ensure absolute path so client never concatenates workspace + path. */
    std::string pathForUri = file;
    
    // Only convert to absolute if the path is not already absolute
    if(!pathForUri.empty() && !std::filesystem::path(pathForUri).is_absolute()) {
        std::filesystem::path p(file);
        if(!p.is_absolute())
            p = std::filesystem::absolute(p);
        pathForUri = p.string();
    }

    json j;
    j["uri"] = pathToUri(pathForUri);
    j["range"]["start"]["line"] = range.startLine;
    j["range"]["start"]["character"] = range.startColumn;
    j["range"]["end"]["line"] = range.endLine;
    j["range"]["end"]["character"] = range.endColumn;
    return j;
}

int semanticTokenTypeToIndex(const std::string& type)
{
    for(std::size_t i = 0; i < g_semanticTokenTypeCount; ++i)
        if(type == g_semanticTokenTypes[i])
            return static_cast<int>(i);
    return 3; /* variable as safe default */
}

/** Encode tokens to LSP semanticTokens data (delta line, delta start, length, type, modifiers). */
json encodeSemanticTokens(const std::vector<UsdToken>& tokens)
{
    json data = json::array();
    int prevLine = 0;
    int prevChar = 0;
    for(const UsdToken& t : tokens)
    {
        if(t.range.startLine != t.range.endLine)
            continue; /* LSP semantic tokens are single-line; skip multiline */
        int line = t.range.startLine;
        int startChar = t.range.startColumn;
        int length = (t.range.endLine == line) ? (t.range.endColumn - t.range.startColumn) : 0;
        if(length <= 0)
            continue;
        int deltaLine = line - prevLine;
        int deltaStart = (line == prevLine) ? (startChar - prevChar) : startChar;
        int typeIndex = semanticTokenTypeToIndex(t.type);
        data.push_back(deltaLine);
        data.push_back(deltaStart);
        data.push_back(length);
        data.push_back(typeIndex);
        data.push_back(0); /* no modifiers */
        prevLine = line;
        prevChar = startChar;
    }
    return json::object({{"data", data}});
}

bool rangeOverlaps(int startLine,
                   int startCol,
                   int endLine,
                   int endCol,
                   int rangeStartLine,
                   int rangeStartCol,
                   int rangeEndLine,
                   int rangeEndCol)
{
    if(endLine < rangeStartLine || startLine > rangeEndLine)
        return false;
    if(startLine == rangeEndLine && startCol >= rangeEndCol)
        return false;
    if(endLine == rangeStartLine && endCol <= rangeStartCol)
        return false;
    return true;
}

json handleInitialize(int id)
{
    json result;
    result["capabilities"]["definitionProvider"] = true;
    result["capabilities"]["typeDefinitionProvider"] = true;
    result["capabilities"]["referencesProvider"] = true;
    result["capabilities"]["documentLinkProvider"] = json::object();
    result["capabilities"]["hoverProvider"] = true;
    result["capabilities"]["textDocumentSync"] = 2;
    result["capabilities"]["completionProvider"]["triggerCharacters"] =
        json::array({"\"", "=", ":"});
    json legendTypes = json::array();
    for(std::size_t i = 0; i < g_semanticTokenTypeCount; ++i)
        legendTypes.push_back(g_semanticTokenTypes[i]);
    result["capabilities"]["semanticTokensProvider"]["legend"]["tokenTypes"] = legendTypes;
    result["capabilities"]["semanticTokensProvider"]["legend"]["tokenModifiers"] = json::array();
    result["capabilities"]["semanticTokensProvider"]["full"] = true;
    result["capabilities"]["semanticTokensProvider"]["range"] = true;
    result["capabilities"]["colorProvider"] = true;
    return result;
}

json handleCompletion(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string key = normalizeDocUri(uri);
    int line = params["position"]["line"].get<int>();
    int column = params["position"]["character"].get<int>();
    auto it = g_documents.find(key);
    if(it == g_documents.end())
        return json::array();

    std::vector<CompletionItem> items = getCompletions(it->second, line, column);
    json arr = json::array();
    for(const CompletionItem& item : items)
    {
        json j;
        j["label"] = item.label;
        j["insertText"] = item.insertText;
        j["textEdit"]["range"]["start"]["line"] = item.replaceRange.startLine;
        j["textEdit"]["range"]["start"]["character"] = item.replaceRange.startColumn;
        j["textEdit"]["range"]["end"]["line"] = item.replaceRange.endLine;
        j["textEdit"]["range"]["end"]["character"] = item.replaceRange.endColumn;
        j["textEdit"]["newText"] = item.insertText;
        arr.push_back(std::move(j));
    }
    return arr;
}

void handleDidOpen(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string key = normalizeDocUri(uri);
    std::string text = params["textDocument"]["text"].get<std::string>();
    std::string path = uriToPath(uri);
    g_documents[key] = Document(text, path);
    publishDiagnosticsForDocument(std::cout, key, g_documents[key]);
}

void handleDidChange(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string key = normalizeDocUri(uri);
    auto it = g_documents.find(key);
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
    publishDiagnosticsForDocument(std::cout, key, it->second);
}

json handleDefinition(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string key = normalizeDocUri(uri);
    int line = params["position"]["line"].get<int>();
    int column = params["position"]["character"].get<int>();
    auto it = g_documents.find(key);
    if(it == g_documents.end())
        return json(nullptr);
    std::optional<Location> loc = resolveDefinition(it->second, line, column);
    if(!loc.has_value())
        return json(nullptr);
    return locationToLsp(loc->file, loc->range);
}

json handleTypeDefinition(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string key = normalizeDocUri(uri);
    int line = params["position"]["line"].get<int>();
    int column = params["position"]["character"].get<int>();
    auto it = g_documents.find(key);
    if(it == g_documents.end())
        return json(nullptr);
    std::optional<Location> loc = resolveTypeDefinition(it->second, line, column);
    if(!loc.has_value())
        return json(nullptr);
    return locationToLsp(loc->file, loc->range);
}

json handleReferences(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string key = normalizeDocUri(uri);
    int line = params["position"]["line"].get<int>();
    int column = params["position"]["character"].get<int>();
    auto it = g_documents.find(key);
    if(it == g_documents.end())
        return json::array();
    std::vector<std::pair<std::string, const Document*>> documents;
    documents.reserve(g_documents.size());
    for(auto& kv : g_documents)
        documents.emplace_back(kv.second.path(), &kv.second);
    std::string currentDocPath = it->second.path();
    std::vector<Location> locs = resolveReferences(documents, currentDocPath, line, column);
    json arr = json::array();
    for(const Location& loc : locs)
        arr.push_back(locationToLsp(loc.file, loc.range));
    return arr;
}

json handleDocumentLink(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string key = normalizeDocUri(uri);
    auto it = g_documents.find(key);
    if(it == g_documents.end())
        return json::array();
    const Document& doc = it->second;
    const std::string& text = doc.text();
    std::string docPath = doc.path();
    std::vector<std::pair<TextRange, std::string>> nodes =
        getAssetPathNodes(doc.getParseResult(), text);
    json arr = json::array();
    for(const auto& np : nodes)
    {
        std::optional<std::string> resolved = resolveAssetPath(np.second, docPath);
        if(!resolved.has_value())
            continue;
        std::string pathForUri = *resolved;
        if(!pathForUri.empty())
        {
            std::filesystem::path p(pathForUri);
            if(!p.is_absolute())
                p = std::filesystem::absolute(p);
            pathForUri = p.string();
        }
        json link;
        link["range"]["start"]["line"] = np.first.startLine;
        link["range"]["start"]["character"] = np.first.startColumn;
        link["range"]["end"]["line"] = np.first.endLine;
        link["range"]["end"]["character"] = np.first.endColumn;
        link["target"] = pathToUri(pathForUri);
        arr.push_back(std::move(link));
    }
    return arr;
}

json handleHover(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string key = normalizeDocUri(uri);
    int line = params["position"]["line"].get<int>();
    int column = params["position"]["character"].get<int>();
    auto it = g_documents.find(key);
    if(it == g_documents.end())
        return json(nullptr);
    std::optional<HoverInfo> hover = getHover(it->second, line, column);
    if(!hover.has_value())
        return json(nullptr);
    json result;
    result["contents"]["kind"] = "markdown";
    result["contents"]["value"] = hover->contents;
    result["range"]["start"]["line"] = hover->range.startLine;
    result["range"]["start"]["character"] = hover->range.startColumn;
    result["range"]["end"]["line"] = hover->range.endLine;
    result["range"]["end"]["character"] = hover->range.endColumn;
    return result;
}

json handleSemanticTokensFull(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string key = normalizeDocUri(uri);
    auto it = g_documents.find(key);
    if(it == g_documents.end())
        return json::object({{"data", json::array()}});
    std::vector<UsdToken> tokens = getTokens(it->second.getParseResult());
    return encodeSemanticTokens(tokens);
}

json handleSemanticTokensRange(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string key = normalizeDocUri(uri);
    int rangeStartLine = params["range"]["start"]["line"].get<int>();
    int rangeStartCol = params["range"]["start"]["character"].get<int>();
    int rangeEndLine = params["range"]["end"]["line"].get<int>();
    int rangeEndCol = params["range"]["end"]["character"].get<int>();
    auto it = g_documents.find(key);
    if(it == g_documents.end())
        return json::object({{"data", json::array()}});
    std::vector<UsdToken> allTokens = getTokens(it->second.getParseResult());
    std::vector<UsdToken> filtered;
    for(const UsdToken& t : allTokens)
    {
        if(rangeOverlaps(t.range.startLine,
                         t.range.startColumn,
                         t.range.endLine,
                         t.range.endColumn,
                         rangeStartLine,
                         rangeStartCol,
                         rangeEndLine,
                         rangeEndCol))
            filtered.push_back(t);
    }
    return encodeSemanticTokens(filtered);
}

json handleDocumentColor(const json& params)
{
    std::string uri = params["textDocument"]["uri"].get<std::string>();
    std::string key = normalizeDocUri(uri);
    auto it = g_documents.find(key);
    if(it == g_documents.end())
        return json::array();
    const Document& doc = it->second;
    std::vector<ColorInfo> colors = getDocumentColors(doc);
    json arr = json::array();
    for(const ColorInfo& ci : colors)
    {
        json item;
        item["range"]["start"]["line"] = ci.range.startLine;
        item["range"]["start"]["character"] = ci.range.startColumn;
        item["range"]["end"]["line"] = ci.range.endLine;
        item["range"]["end"]["character"] = ci.range.endColumn;
        item["color"]["red"] = ci.color.red;
        item["color"]["green"] = ci.color.green;
        item["color"]["blue"] = ci.color.blue;
        item["color"]["alpha"] = ci.color.alpha;
        arr.push_back(std::move(item));
    }
    return arr;
}

json handleColorPresentation(const json& params)
{
    const json& colorJson = params["color"];
    LspColor color;
    color.red = colorJson.value("red", 0.0);
    color.green = colorJson.value("green", 0.0);
    color.blue = colorJson.value("blue", 0.0);
    color.alpha = colorJson.value("alpha", 1.0);
    TextRange range;
    range.startLine = params["range"]["start"]["line"].get<int>();
    range.startColumn = params["range"]["start"]["character"].get<int>();
    range.endLine = params["range"]["end"]["line"].get<int>();
    range.endColumn = params["range"]["end"]["character"].get<int>();
    std::vector<ColorPresentation> pres = getColorPresentations(color, range);
    json arr = json::array();
    for(const ColorPresentation& p : pres)
    {
        json item;
        item["label"] = p.label;
        item["textEdit"]["range"]["start"]["line"] = p.textEdit.startLine;
        item["textEdit"]["range"]["start"]["character"] = p.textEdit.startColumn;
        item["textEdit"]["range"]["end"]["line"] = p.textEdit.endLine;
        item["textEdit"]["range"]["end"]["character"] = p.textEdit.endColumn;
        item["textEdit"]["newText"] = p.textEdit.newText;
        arr.push_back(std::move(item));
    }
    return arr;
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
            else if(method == "textDocument/completion")
                result = handleCompletion(params);
            else if(method == "textDocument/definition")
                result = handleDefinition(params);
            else if(method == "textDocument/typeDefinition")
                result = handleTypeDefinition(params);
            else if(method == "textDocument/references")
                result = handleReferences(params);
            else if(method == "textDocument/documentLink")
                result = handleDocumentLink(params);
            else if(method == "textDocument/hover")
                result = handleHover(params);
            else if(method == "textDocument/semanticTokens" ||
                    method == "textDocument/semanticTokens/full")
                result = handleSemanticTokensFull(params);
            else if(method == "textDocument/semanticTokens/range")
                result = handleSemanticTokensRange(params);
            else if(method == "textDocument/documentColor")
                result = handleDocumentColor(params);
            else if(method == "textDocument/colorPresentation")
                result = handleColorPresentation(params);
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
