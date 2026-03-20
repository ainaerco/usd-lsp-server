#include "navigation.hpp"
#include "adapter.hpp"
#include "document.hpp"
#include "syntax.hpp"
#include "text_utils.hpp"
#include <cctype>
#include <iostream>
#include <optional>

static bool positionInRange(int line, int column, const TextRange& r)
{
    if(line < r.startLine || (line == r.startLine && column < r.startColumn))
        return false;
    if(line > r.endLine || (line == r.endLine && column >= r.endColumn))
        return false;
    return true;
}

static std::string normalizePrimPath(std::string s)
{
    while(!s.empty() && (s.front() == '<' || std::isspace(static_cast<unsigned char>(s.front()))))
        s.erase(0, 1);
    while(!s.empty() && (s.back() == '>' || std::isspace(static_cast<unsigned char>(s.back()))))
        s.pop_back();
    if(!s.empty() && s.front() != '/')
        s = "/" + s;
    return s;
}

static std::string nodeTextAtRange(const std::string& text, const TextRange& range)
{
    std::size_t start = positionToOffset(text, range.startLine, range.startColumn);
    std::size_t end = positionToOffset(text, range.endLine, range.endColumn);
    if(start >= text.size() || end > text.size() || start >= end)
        return {};
    return text.substr(start, end - start);
}

static std::optional<Location> resolveAttributeConnection(const DocumentSymbols& syms,
                                                          const std::string& connectionPath,
                                                          bool allowPrimFallback = true)
{
    std::string primPart = connectionPath;
    std::string attrPart;
    // Extract attribute name from connection path
    auto dot = primPart.rfind('.');
    if(dot != std::string::npos)
    {
        attrPart = primPart.substr(dot + 1);
        primPart = primPart.substr(0, dot);
    }
    // Strip any trailing > from attribute name
    while(!attrPart.empty() && attrPart.back() == '>')
        attrPart.pop_back();

    // Validate inputs
    if(primPart.empty())
        return std::nullopt;

    std::string path = normalizePrimPath(primPart);
    if(path.empty())
        return std::nullopt;

    // If there's an attribute part, try to find the attribute
    if(!attrPart.empty())
    {
        // Find the prim
        const PrimSymbol* targetPrim = nullptr;
        for(const PrimSymbol& prim : syms.prims)
        {
            if(prim.primPath() == path)
            {
                targetPrim = &prim;
                break;
            }
        }
        if(!targetPrim)
        {
            // Prim not found
            return std::nullopt;
        }

        // Find the attribute on that prim
        for(const PropertySymbol& prop : syms.properties)
        {
            if(prop.primPath() == path && prop.propertyName() == attrPart)
            {
                Location loc;
                loc.file = prop.file();
                loc.range = prop.range();
                return loc;
            }
        }

        // If attribute not found, fall back to prim if allowed
        if(allowPrimFallback)
        {
            Location loc;
            loc.file = targetPrim->file();
            loc.range = targetPrim->range();
            return loc;
        }
        return std::nullopt;
    }

    // No attribute part - go to prim
    for(const PrimSymbol& prim : syms.prims)
    {
        if(prim.primPath() == path)
        {
            Location loc;
            loc.file = prim.file();
            loc.range = prim.range();
            return loc;
        }
    }
    return std::nullopt;
}

std::optional<Location> resolveDefinition(const Document& doc, int line, int column)
{
    const std::string& text = doc.text();
    std::size_t offset = positionToOffset(text, line, column);
    NodeAtOffset node = getNodeAtOffset(doc.getParseResult(), text, offset);
    if(!node.valid())
        return std::nullopt;
    DocumentSymbols syms = doc.getSymbols();

    // Check attribute connection paths FIRST - before node type checks
    // because connection paths can be parsed as prim_path nodes by tree-sitter
    for(const ConnectionSymbol& conn : syms.connections)
    {
        if(positionInRange(line, column, conn.pathRange()))
        {
            std::string connectionPath = conn.connectionPath();
            if(connectionPath.empty())
                return std::nullopt;
            return resolveAttributeConnection(syms, connectionPath, true);
        }
    }

    if(node.nodeType == "asset_path")
    {
        std::string pathStr = nodeTextAtRange(text, node.range);
        if(pathStr.size() >= 2 && pathStr.front() == '@' && pathStr.back() == '@')
            pathStr = pathStr.substr(1, pathStr.size() - 2);
        if(pathStr.empty())
            return std::nullopt;
        std::optional<std::string> resolved = resolveAssetPath(pathStr, doc.path());
        if(!resolved.has_value())
            return std::nullopt;
        Location loc;
        loc.file = *resolved;
        loc.range.startLine = 0;
        loc.range.startColumn = 0;
        loc.range.endLine = 0;
        loc.range.endColumn = 0;
        return loc;
    }
    {
        std::vector<std::pair<TextRange, std::string>> assetNodes =
            getAssetPathNodes(doc.getParseResult(), text);
        for(const auto& np : assetNodes)
        {
            if(positionInRange(line, column, np.first))
            {
                std::string pathStr = np.second;
                if(pathStr.empty())
                    return std::nullopt;
                std::optional<std::string> resolved = resolveAssetPath(pathStr, doc.path());
                if(!resolved.has_value())
                    return std::nullopt;
                Location loc;
                loc.file = *resolved;
                loc.range.startLine = 0;
                loc.range.startColumn = 0;
                loc.range.endLine = 0;
                loc.range.endColumn = 0;
                return loc;
            }
        }
    }
    if(node.nodeType == "prim_path")
    {
        std::string pathStr = nodeTextAtRange(text, node.range);
        std::string path = normalizePrimPath(pathStr);
        if(path.empty())
            return std::nullopt;
        // Phase 5: cross-file resolve_prim may use resolveAssetPath() for @path@ references.
        for(const PrimSymbol& prim : syms.prims)
        {
            if(prim.primPath() == path)
            {
                Location loc;
                loc.file = prim.file();
                loc.range = prim.range();
                return loc;
            }
        }
        return std::nullopt;
    }
    for(const PropertySymbol& prop : syms.properties)
    {
        if(positionInRange(line, column, prop.range()))
        {
            Location loc;
            loc.file = prop.file();
            loc.range = prop.range();
            return loc;
        }
    }
    for(const RelationshipSymbol& rel : syms.relationships)
    {
        if(positionInRange(line, column, rel.range()))
        {
            Location loc;
            loc.file = rel.file();
            loc.range = rel.range();
            return loc;
        }
    }
    // Check relationship target paths
    for(const RelationshipSymbol& rel : syms.relationships)
    {
        const std::vector<TextRange>& targetRanges = rel.targetRanges();
        const std::vector<std::string>& targets = rel.targets();
        for(std::size_t i = 0; i < targetRanges.size(); ++i)
        {
            if(positionInRange(line, column, targetRanges[i]))
            {
                std::string path = normalizePrimPath(targets[i]);
                if(path.empty())
                    return std::nullopt;
                for(const PrimSymbol& prim : syms.prims)
                {
                    if(prim.primPath() == path)
                    {
                        Location loc;
                        loc.file = prim.file();
                        loc.range = prim.range();
                        return loc;
                    }
                }
                return std::nullopt;
            }
        }
    }
    for(const PrimSymbol& prim : syms.prims)
    {
        if(positionInRange(line, column, prim.range()))
        {
            Location loc;
            loc.file = prim.file();
            loc.range = prim.range();
            return loc;
        }
    }
    return std::nullopt;
}

std::optional<Location> resolveTypeDefinition(const Document& doc, int line, int column)
{
    const std::string& text = doc.text();
    std::size_t offset = positionToOffset(text, line, column);
    NodeAtOffset node = getNodeAtOffset(doc.getParseResult(), text, offset);
    if(!node.valid())
        return std::nullopt;
    DocumentSymbols syms = doc.getSymbols();

    // Check relationship target paths - navigate to relationship declaration
    for(const RelationshipSymbol& rel : syms.relationships)
    {
        const std::vector<TextRange>& targetRanges = rel.targetRanges();
        for(std::size_t i = 0; i < targetRanges.size(); ++i)
        {
            if(positionInRange(line, column, targetRanges[i]))
            {
                Location loc;
                loc.file = rel.file();
                loc.range = rel.range();
                return loc;
            }
        }
    }

    // Check attribute connection paths - navigate to attribute definition
    for(const ConnectionSymbol& conn : syms.connections)
    {
        if(positionInRange(line, column, conn.pathRange()))
        {
            std::string connectionPath = conn.connectionPath();
            if(connectionPath.empty())
                return std::nullopt;
            return resolveAttributeConnection(syms, connectionPath, false);
        }
    }

    return std::nullopt;
}

std::optional<HoverInfo> getHover(const Document& doc, int line, int column)
{
    const std::string& text = doc.text();
    std::size_t offset = positionToOffset(text, line, column);
    NodeAtOffset node = getNodeAtOffset(doc.getParseResult(), text, offset);
    if(!node.valid())
        return std::nullopt;
    if(node.nodeType == "asset_path")
    {
        std::string pathStr = nodeTextAtRange(text, node.range);
        if(pathStr.size() >= 2 && pathStr.front() == '@' && pathStr.back() == '@')
            pathStr = pathStr.substr(1, pathStr.size() - 2);
        if(!pathStr.empty())
        {
            std::optional<std::string> info = getAssetInfo(pathStr, doc.path());
            if(info.has_value() && !info->empty())
            {
                HoverInfo h;
                h.range = node.range;
                h.contents = "**Asset** `" + pathStr + "`\n\n" + *info;
                return h;
            }
        }
        HoverInfo h;
        h.range = node.range;
        h.contents = "**Asset** `" + pathStr + "`";
        return h;
    }
    /* Fallback: getNodeAtOffset may return a child of an asset_path (e.g. string content)
     * rather than the asset_path node itself. Search all asset path nodes and show hover
     * when the cursor is inside any of them, so behavior matches resolveDefinition. */
    {
        std::vector<std::pair<TextRange, std::string>> assetNodes =
            getAssetPathNodes(doc.getParseResult(), text);
        for(const auto& np : assetNodes)
        {
            if(positionInRange(line, column, np.first))
            {
                std::string pathStr = np.second;
                if(!pathStr.empty())
                {
                    std::optional<std::string> info = getAssetInfo(pathStr, doc.path());
                    if(info.has_value() && !info->empty())
                    {
                        HoverInfo h;
                        h.range = np.first;
                        h.contents = "**Asset** `" + pathStr + "`\n\n" + *info;
                        return h;
                    }
                }
                HoverInfo h;
                h.range = np.first;
                h.contents = "**Asset** `" + pathStr + "`";
                return h;
            }
        }
    }
    DocumentSymbols syms = doc.getSymbols();
    if(node.nodeType == "prim_path")
    {
        std::string pathStr = nodeTextAtRange(text, node.range);
        std::string path = normalizePrimPath(pathStr);
        for(const PrimSymbol& prim : syms.prims)
        {
            if(prim.primPath() == path)
            {
                HoverInfo h;
                h.range = node.range;
                h.contents = "**Prim** " + prim.primPath();
                if(!prim.specifier().empty() || !prim.typeName().empty())
                {
                    h.contents.clear();
                    h.contents = "**Prim** ";
                    if(!prim.specifier().empty())
                        h.contents += prim.specifier() + " ";
                    if(!prim.typeName().empty())
                        h.contents += "**" + prim.typeName() + "** ";
                    h.contents += "`" + prim.primPath() + "`";
                }
                std::optional<std::string> schemaDocs = getSchemaDocs(prim.typeName());
                if(schemaDocs.has_value() && !schemaDocs->empty())
                {
                    if(!h.contents.empty())
                        h.contents += "\n\n---\n\n";
                    h.contents += *schemaDocs;
                }
                return h;
            }
        }
        HoverInfo h;
        h.range = node.range;
        h.contents = "**Path** `" + path + "`";
        return h;
    }
    for(const PropertySymbol& prop : syms.properties)
    {
        if(positionInRange(line, column, prop.range()))
        {
            HoverInfo h;
            h.range = node.range;
            if(prop.propertyType().empty())
                h.contents = "**" + prop.propertyName() + "**";
            else
                h.contents = "`" + prop.propertyType() + "` **" + prop.propertyName() + "**";
            const PrimSymbol* owningPrim = nullptr;
            for(const PrimSymbol& prim : syms.prims)
            {
                if(prim.primPath() == prop.primPath())
                {
                    owningPrim = &prim;
                    break;
                }
            }
            if(owningPrim)
            {
                std::string primType = owningPrim->typeName();
                std::optional<std::string> schemaDefault =
                    getAttributeSchemaDefault(primType, prop.propertyName());
                if(!schemaDefault.has_value() || schemaDefault->empty())
                {
                    for(const std::string& schemaName : owningPrim->appliedAPISchemas())
                    {
                        schemaDefault = getAttributeSchemaDefault(schemaName, prop.propertyName());
                        if(schemaDefault.has_value() && !schemaDefault->empty())
                            break;
                    }
                }
                if(schemaDefault.has_value() && !schemaDefault->empty())
                {
                    if(!h.contents.empty())
                        h.contents += "\n\n";
                    h.contents += "**Default:** `" + *schemaDefault + "`";
                }
                if(prop.propertyType() == "token")
                {
                    std::optional<std::vector<std::string>> allowed =
                        getAttributeAllowedTokens(primType, prop.propertyName());
                    if(!allowed.has_value() || allowed->empty())
                    {
                        for(const std::string& schemaName : owningPrim->appliedAPISchemas())
                        {
                            allowed = getAttributeAllowedTokens(schemaName, prop.propertyName());
                            if(allowed.has_value() && !allowed->empty())
                                break;
                        }
                    }
                    if(allowed.has_value() && !allowed->empty())
                    {
                        if(!h.contents.empty())
                            h.contents += "\n\n";
                        h.contents += "**Allowed:** ";
                        for(std::size_t i = 0; i < allowed->size(); ++i)
                        {
                            if(i > 0)
                                h.contents += ", ";
                            h.contents += "`" + (*allowed)[i] + "`";
                        }
                    }
                }
                std::optional<std::string> attrDocs =
                    getAttributeDocs(primType, prop.propertyName());
                std::string definingSchema;
                if(attrDocs.has_value() && !attrDocs->empty())
                    definingSchema = primType;
                else
                {
                    for(const std::string& schemaName : owningPrim->appliedAPISchemas())
                    {
                        attrDocs = getAttributeDocs(schemaName, prop.propertyName());
                        if(attrDocs.has_value() && !attrDocs->empty())
                        {
                            definingSchema = schemaName;
                            break;
                        }
                    }
                }
                if(definingSchema.empty())
                {
                    if(getAttributeExpectedType(primType, prop.propertyName()).has_value())
                        definingSchema = primType;
                    else
                    {
                        for(const std::string& schemaName : owningPrim->appliedAPISchemas())
                        {
                            if(getAttributeExpectedType(schemaName, prop.propertyName()).has_value())
                            {
                                definingSchema = schemaName;
                                break;
                            }
                        }
                    }
                }
                if(!definingSchema.empty())
                {
                    if(!h.contents.empty())
                        h.contents += "\n\n";
                    h.contents += "**Schema:** " + definingSchema;
                }
                if(attrDocs.has_value() && !attrDocs->empty())
                {
                    if(!h.contents.empty())
                        h.contents += "\n\n---\n\n";
                    h.contents += *attrDocs;
                }
                // Shader input/output attributes: show SDR docs and default (adapter strips
                // inputs:/outputs: prefix).
                if(primType == "Shader")
                {
                    std::optional<std::string> shaderId = owningPrim->shaderId();
                    if(shaderId.has_value())
                    {
                        std::optional<std::string> sdrDefault =
                            getShaderAttributeDefault(*shaderId, prop.propertyName());
                        std::optional<std::vector<std::string>> sdrAllowed =
                            getShaderAttributeAllowedTokens(*shaderId, prop.propertyName());
                        std::optional<std::string> sdrDocs =
                            getShaderAttributeDocs(*shaderId, prop.propertyName());
                        bool hasDefault = sdrDefault.has_value() && !sdrDefault->empty();
                        bool hasAllowed = sdrAllowed.has_value() && !sdrAllowed->empty();
                        bool hasDocs = sdrDocs.has_value() && !sdrDocs->empty();
                        if(hasDefault || hasAllowed || hasDocs)
                        {
                            if(!h.contents.empty())
                                h.contents += "\n\n---\n\n";
                            h.contents += "**Shader (SDR)**\n\n";
                            if(hasDefault)
                                h.contents += "**Default:** `" + *sdrDefault + "`\n\n";
                            if(hasAllowed)
                            {
                                h.contents += "**Allowed:** ";
                                for(std::size_t i = 0; i < sdrAllowed->size(); ++i)
                                {
                                    if(i > 0)
                                        h.contents += ", ";
                                    h.contents += "`" + (*sdrAllowed)[i] + "`";
                                }
                                h.contents += "\n\n";
                            }
                            if(hasDocs)
                                h.contents += *sdrDocs;
                        }
                    }
                }
            }
            return h;
        }
    }
    for(const RelationshipSymbol& rel : syms.relationships)
    {
        if(positionInRange(line, column, rel.range()))
        {
            HoverInfo h;
            h.range = node.range;
            h.contents = "**rel** `" + rel.name() + "`";
            if(!rel.targets().empty())
            {
                h.contents += " → ";
                for(std::size_t i = 0; i < rel.targets().size(); ++i)
                {
                    if(i > 0)
                        h.contents += ", ";
                    h.contents += "`" + rel.targets()[i] + "`";
                }
            }
            const PrimSymbol* owningPrim = nullptr;
            for(const PrimSymbol& prim : syms.prims)
            {
                if(prim.primPath() == rel.primPath())
                {
                    owningPrim = &prim;
                    break;
                }
            }
            if(owningPrim)
            {
                std::optional<std::string> relDocs =
                    getAttributeDocs(owningPrim->typeName(), rel.name());
                std::string definingSchema;
                if(relDocs.has_value() && !relDocs->empty())
                    definingSchema = owningPrim->typeName();
                else
                {
                    for(const std::string& schemaName : owningPrim->appliedAPISchemas())
                    {
                        relDocs = getAttributeDocs(schemaName, rel.name());
                        if(relDocs.has_value() && !relDocs->empty())
                        {
                            definingSchema = schemaName;
                            break;
                        }
                    }
                }
                if(!definingSchema.empty())
                {
                    if(!h.contents.empty())
                        h.contents += "\n\n";
                    h.contents += "**Schema:** " + definingSchema;
                }
                if(relDocs.has_value() && !relDocs->empty())
                {
                    if(!h.contents.empty())
                        h.contents += "\n\n---\n\n";
                    h.contents += *relDocs;
                }
            }
            return h;
        }
    }
    for(const PrimSymbol& prim : syms.prims)
    {
        if(positionInRange(line, column, prim.range()))
        {
            HoverInfo h;
            h.range = node.range;
            h.contents = "**Prim** " + prim.primPath();
            if(!prim.specifier().empty() || !prim.typeName().empty())
            {
                h.contents.clear();
                h.contents = "**Prim** ";
                if(!prim.specifier().empty())
                    h.contents += prim.specifier() + " ";
                if(!prim.typeName().empty())
                    h.contents += "**" + prim.typeName() + "** ";
                h.contents += "`" + prim.primPath() + "`";
            }
            std::optional<std::string> schemaDocs = getSchemaDocs(prim.typeName());
            if(schemaDocs.has_value() && !schemaDocs->empty())
            {
                if(!h.contents.empty())
                    h.contents += "\n\n---\n\n";
                h.contents += *schemaDocs;
            }
            // Shader prims with info:id: show SDR documentation for the shader node.
            if(prim.typeName() == "Shader")
            {
                std::optional<std::string> shaderId = prim.shaderId();
                if(shaderId.has_value() && !shaderId->empty())
                {
                    std::optional<std::string> shaderDocs = getShaderPrimSdrDocs(*shaderId);
                    if(shaderDocs.has_value() && !shaderDocs->empty())
                    {
                        if(!h.contents.empty())
                            h.contents += "\n\n---\n\n";
                        h.contents += *shaderDocs;
                    }
                    else
                    {
                        if(!h.contents.empty())
                            h.contents += "\n\n---\n\n";
                        h.contents +=
                            "Shader `info:id` = `" + *shaderId + "` (no Sdr documentation found)";
                    }
                }
            }
            return h;
        }
    }
    return std::nullopt;
}

std::vector<Location>
resolveReferences(const std::vector<std::pair<std::string, const Document*>>& documents,
                  const std::string& currentDocPath,
                  int line,
                  int column)
{
    std::vector<Location> out;
    const Document* currentDoc = nullptr;
    for(const auto& p : documents)
    {
        if(p.first == currentDocPath)
        {
            currentDoc = p.second;
            break;
        }
    }
    if(!currentDoc)
        return out;
    const std::string& text = currentDoc->text();
    std::string pathStr;
    std::size_t offset = positionToOffset(text, line, column);
    NodeAtOffset node = getNodeAtOffset(currentDoc->getParseResult(), text, offset);
    if(node.valid() && node.nodeType == "asset_path")
    {
        std::string raw = nodeTextAtRange(text, node.range);
        if(raw.size() >= 2 && raw.front() == '@' && raw.back() == '@')
            pathStr = raw.substr(1, raw.size() - 2);
    }
    if(pathStr.empty())
    {
        std::vector<std::pair<TextRange, std::string>> assetNodes =
            getAssetPathNodes(currentDoc->getParseResult(), text);
        for(const auto& np : assetNodes)
        {
            if(positionInRange(line, column, np.first))
            {
                pathStr = np.second;
                break;
            }
        }
    }
    if(pathStr.empty())
        return out;
    std::optional<std::string> targetResolved = resolveAssetPath(pathStr, currentDocPath);
    if(!targetResolved.has_value())
        return out;
    const std::string& target = *targetResolved;
    for(const auto& p : documents)
    {
        const std::string& docPath = p.first;
        const Document* doc = p.second;
        if(!doc)
            continue;
        std::vector<std::pair<TextRange, std::string>> nodes =
            getAssetPathNodes(doc->getParseResult(), doc->text());
        for(const auto& np : nodes)
        {
            std::optional<std::string> resolved = resolveAssetPath(np.second, docPath);
            if(resolved.has_value() && *resolved == target)
            {
                Location loc;
                loc.file = docPath;
                loc.range = np.first;
                out.push_back(loc);
            }
        }
    }
    return out;
}
