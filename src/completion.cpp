#include "completion.hpp"

#include "adapter.hpp"
#include "document.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

static bool positionInRange(int line, int column, const TextRange& r)
{
    if(line < r.startLine || (line == r.startLine && column < r.startColumn))
        return false;
    if(line > r.endLine || (line == r.endLine && column >= r.endColumn))
        return false;
    return true;
}

static std::pair<std::size_t, std::size_t> lineStartEndOffsets(const std::string& text, int line)
{
    std::size_t start = 0;
    int currentLine = 0;
    for(std::size_t i = 0; i < text.size(); ++i)
    {
        if(currentLine == line)
        {
            start = i;
            break;
        }
        if(text[i] == '\n')
            ++currentLine;
    }
    if(currentLine < line)
        return {text.size(), text.size()};

    std::size_t end = start;
    while(end < text.size() && text[end] != '\n')
        ++end;
    return {start, end};
}

static bool isIdentChar(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == ':';
}

static TextRange wordReplaceRangeInLine(
    const std::string& lineText, int line, int columnInLine, int minCol, int maxCol)
{
    int left = columnInLine;
    if(left < minCol)
        left = minCol;
    if(left > maxCol)
        left = maxCol;

    int right = left;

    while(left > minCol && left > 0)
    {
        char c = lineText[static_cast<std::size_t>(left - 1)];
        if(!isIdentChar(c))
            break;
        --left;
    }
    while(right < maxCol)
    {
        char c = lineText[static_cast<std::size_t>(right)];
        if(!isIdentChar(c))
            break;
        ++right;
    }

    TextRange r;
    r.startLine = line;
    r.endLine = line;
    r.startColumn = left;
    r.endColumn = right;
    return r;
}

static std::optional<PrimSymbol> findOwningPrim(const DocumentSymbols& syms, int line, int column)
{
    for(const PrimSymbol& prim : syms.prims)
    {
        if(positionInRange(line, column, prim.range()))
            return prim;
    }
    return std::nullopt;
}

static bool containsTokenBeforeCursor(const std::string& lineText,
                                      int cursorCol,
                                      const char* token,
                                      std::size_t* outTokenStart)
{
    if(cursorCol < 0)
        return false;
    std::size_t limit =
        static_cast<std::size_t>(std::min<int>(cursorCol, static_cast<int>(lineText.size())));
    std::string prefix = lineText.substr(0, limit);
    std::size_t pos = prefix.rfind(token);
    if(pos == std::string::npos)
        return false;
    if(outTokenStart)
        *outTokenStart = pos;
    return true;
}

static std::string trimLeft(std::string s)
{
    while(!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
        s.erase(0, 1);
    return s;
}

static std::optional<std::vector<std::string>> listShaderPortNames(const std::string& shaderId,
                                                                   bool outputs)
{
    if(outputs)
        return getShaderOutputNames(shaderId);
    return getShaderInputNames(shaderId);
}

static std::vector<std::string> collectDefinedShaderPorts(const DocumentSymbols& syms,
                                                          const PrimSymbol& prim,
                                                          bool outputs)
{
    std::vector<std::string> names;
    for(const PropertySymbol& prop : syms.properties)
    {
        if(prop.primPath() != prim.primPath())
            continue;
        const std::string& n = prop.propertyName();
        if(outputs)
        {
            if(n.size() > 8 && n.compare(0, 8, "outputs:") == 0)
                names.push_back(n.substr(8));
        }
        else
        {
            if(n.size() > 7 && n.compare(0, 7, "inputs:") == 0)
                names.push_back(n.substr(7));
        }
    }
    return names;
}

static void addShaderInfoIdCompletions(std::vector<CompletionItem>& out,
                                       const Document& doc,
                                       const DocumentSymbols& syms,
                                       int line,
                                       int column,
                                       const std::string& lineText)
{
    std::optional<PrimSymbol> owning = findOwningPrim(syms, line, column);
    if(!owning.has_value() || owning->typeName() != "Shader")
        return;

    // Find the info:id property on this shader prim.
    const PropertySymbol* infoIdProp = nullptr;
    for(const PropertySymbol& prop : syms.properties)
    {
        if(prop.primPath() == owning->primPath() && prop.propertyName() == "info:id")
        {
            infoIdProp = &prop;
            break;
        }
    }

    // When the assignment is incomplete (e.g. `token info:id =`), symbol extraction may not
    // produce a PropertySymbol. Fall back to a simple text check on the current line.
    const bool isInfoIdLine = (lineText.find("info:id") != std::string::npos);
    if(!infoIdProp && !isInfoIdLine)
        return;

    if(infoIdProp)
    {
        // PropertySymbol::range() may not include the '=' or trailing whitespace in some parses.
        // For completion, allow any cursor position on the same line that contains the info:id
        // declaration.
        if(line != infoIdProp->range().startLine)
            return;
        if(column < infoIdProp->range().startColumn)
            return;
    }

    std::optional<std::vector<std::string>> namesOpt = listShaderNodeNames();
    if(!namesOpt.has_value() || namesOpt->empty())
        return;

    TextRange replace;

    if(infoIdProp && infoIdProp->valueRange().has_value() &&
       positionInRange(line, column, *infoIdProp->valueRange()))
    {
        // Replace identifier fragment inside the quotes.
        int contentStart = infoIdProp->valueRange()->startColumn + 1;
        int contentEnd = infoIdProp->valueRange()->endColumn - 1;
        if(contentEnd < contentStart)
            return;
        replace = wordReplaceRangeInLine(lineText, line, column, contentStart, contentEnd);
    }
    else
    {
        // After '=' insertion: only if cursor is after '=' and before any non-space.
        std::size_t eqPos = lineText.find('=');
        if(eqPos == std::string::npos)
            return;
        if(column < static_cast<int>(eqPos) + 1)
            return;
        bool onlySpace = true;
        for(int i = static_cast<int>(eqPos) + 1;
            i < column && i < static_cast<int>(lineText.size());
            ++i)
        {
            if(!std::isspace(static_cast<unsigned char>(lineText[static_cast<std::size_t>(i)])))
            {
                onlySpace = false;
                break;
            }
        }
        if(!onlySpace)
            return;
        replace.startLine = line;
        replace.endLine = line;
        replace.startColumn = column;
        replace.endColumn = column;
    }

    // Current prefix for filtering.
    std::string prefix;
    if(replace.startColumn >= 0 && replace.endColumn >= replace.startColumn &&
       replace.endColumn <= static_cast<int>(lineText.size()))
    {
        prefix = lineText.substr(static_cast<std::size_t>(replace.startColumn),
                                 static_cast<std::size_t>(replace.endColumn - replace.startColumn));
    }

    for(const std::string& shaderName : *namesOpt)
    {
        if(!prefix.empty() && shaderName.rfind(prefix, 0) != 0)
            continue;
        CompletionItem item;
        item.label = shaderName;
        const bool insideQuotes = (infoIdProp && infoIdProp->valueRange().has_value());
        item.insertText = (insideQuotes ? shaderName : ("\"" + shaderName + "\""));
        item.replaceRange = replace;
        out.push_back(std::move(item));
    }

    (void)doc;
}

static void addPrimTypeCompletions(std::vector<CompletionItem>& out,
                                   int line,
                                   int column,
                                   const std::string& lineText)
{
    // Check if cursor is after def, over, or class keyword
    std::size_t tokenStart = 0;
    const char* foundKeyword = nullptr;
    const char* keywords[] = {"def", "over", "class"};

    for(const char* keyword : keywords)
    {
        if(containsTokenBeforeCursor(lineText, column, keyword, &tokenStart))
        {
            foundKeyword = keyword;
            break;
        }
    }

    if(!foundKeyword)
        return;

    // Cursor must be after the keyword
    int afterKeyword = static_cast<int>(tokenStart + std::strlen(foundKeyword));
    if(column < afterKeyword)
        return;

    // Get all concrete prim types
    std::optional<std::vector<std::string>> primTypesOpt = listConcretePrimTypes();
    if(!primTypesOpt.has_value() || primTypesOpt->empty())
        return;

    // Determine replace range: from after keyword to cursor or end of current word
    int minCol = afterKeyword;
    int maxCol = lineText.empty() ? 0 : static_cast<int>(lineText.size()) - 1;

    // Skip whitespace after keyword
    while(minCol < maxCol &&
          std::isspace(static_cast<unsigned char>(lineText[static_cast<std::size_t>(minCol)])))
        ++minCol;

    TextRange replace = wordReplaceRangeInLine(lineText, line, column, minCol, maxCol);

    // Get current prefix for filtering
    std::string prefix;
    if(replace.startColumn >= 0 && replace.endColumn >= replace.startColumn &&
       replace.endColumn <= static_cast<int>(lineText.size()))
    {
        prefix = lineText.substr(static_cast<std::size_t>(replace.startColumn),
                                 static_cast<std::size_t>(replace.endColumn - replace.startColumn));
    }

    // Add completion items for matching prim types
    for(const std::string& primType : *primTypesOpt)
    {
        if(!prefix.empty() && primType.rfind(prefix, 0) != 0)
            continue;

        CompletionItem item;
        item.label = primType;
        item.insertText = primType;
        item.replaceRange = replace;
        out.push_back(std::move(item));
    }
}

static void addShaderPortCompletions(std::vector<CompletionItem>& out,
                                     const DocumentSymbols& syms,
                                     int line,
                                     int column,
                                     const std::string& lineText,
                                     bool outputs)
{
    std::optional<PrimSymbol> owning = findOwningPrim(syms, line, column);
    if(!owning.has_value() || owning->typeName() != "Shader")
        return;

    std::optional<std::string> shaderId = owning->shaderId();
    if(!shaderId.has_value() || shaderId->empty())
        return;

    std::size_t tokenStart = 0;
    const char* token = outputs ? "outputs:" : "inputs:";
    if(!containsTokenBeforeCursor(lineText, column, token, &tokenStart))
        return;

    int afterColon = static_cast<int>(tokenStart + std::strlen(token));
    if(column < afterColon)
        return;

    int minCol = afterColon;
    int maxCol = lineText.empty() ? 0 : static_cast<int>(lineText.size()) - 1;
    TextRange replace = wordReplaceRangeInLine(lineText, line, column, minCol, maxCol);

    std::string prefix;
    if(replace.startColumn >= 0 && replace.endColumn >= replace.startColumn &&
       replace.endColumn <= static_cast<int>(lineText.size()))
    {
        prefix = lineText.substr(static_cast<std::size_t>(replace.startColumn),
                                 static_cast<std::size_t>(replace.endColumn - replace.startColumn));
    }

    std::optional<std::vector<std::string>> portNamesOpt = listShaderPortNames(*shaderId, outputs);
    if(!portNamesOpt.has_value() || portNamesOpt->empty())
        return;

    std::vector<std::string> already = collectDefinedShaderPorts(syms, *owning, outputs);

    // Determine if a type token exists before inputs:/outputs: on this line.
    bool hasTypeBefore = false;
    {
        std::string before = lineText.substr(0, static_cast<std::size_t>(tokenStart));
        before = trimLeft(before);
        if(!before.empty())
        {
            // If it starts with an identifier, assume it's a type.
            hasTypeBefore = std::isalpha(static_cast<unsigned char>(before.front()));
        }
    }

    for(const std::string& bare : *portNamesOpt)
    {
        if(!prefix.empty() && bare.rfind(prefix, 0) != 0)
            continue;
        if(std::find(already.begin(), already.end(), bare) != already.end())
            continue;

        std::string fullName = std::string(outputs ? "outputs:" : "inputs:") + bare;
        std::optional<std::string> typeName = getShaderAttributeExpectedType(*shaderId, fullName);
        std::optional<std::string> defVal = getShaderAttributeDefault(*shaderId, fullName);

        CompletionItem item;
        item.replaceRange = replace;

        item.insertText = fullName;
        if(!hasTypeBefore)
        {
            if(typeName.has_value() && !typeName->empty())
                item.insertText = *typeName + " " + item.insertText;
        }
        if(defVal.has_value() && !defVal->empty())
            item.insertText += " = " + *defVal;

        item.label = fullName;
        if(typeName.has_value() && !typeName->empty())
            item.label = *typeName + " " + item.label;
        if(defVal.has_value() && !defVal->empty())
            item.label += " = " + *defVal;

        out.push_back(std::move(item));
    }
}

static void addApiSchemaCompletions(std::vector<CompletionItem>& out,
                                    const DocumentSymbols& syms,
                                    int line,
                                    int column,
                                    const std::string& lineText)
{
    // Check if cursor is in an apiSchemas assignment line
    std::size_t apiSchemasPos = lineText.find("apiSchemas");
    if(apiSchemasPos == std::string::npos)
        return;

    // Check if cursor is after the apiSchemas identifier
    if(column < static_cast<int>(apiSchemasPos) + 9) // "apiSchemas" length is 9
        return;

    // Look for array assignment pattern: apiSchemas = [ or prepend apiSchemas = [
    std::size_t assignPos = lineText.find('=', apiSchemasPos);
    if(assignPos == std::string::npos)
        return;

    // Look for opening bracket after assignment
    std::size_t bracketPos = lineText.find('[', assignPos);
    if(bracketPos == std::string::npos)
        return;

    // Check if cursor is after the opening bracket
    if(column < static_cast<int>(bracketPos) + 1)
        return;

    // Look for closing bracket to determine array bounds
    std::size_t closeBracketPos = lineText.find(']', bracketPos);
    if(closeBracketPos == std::string::npos)
        closeBracketPos = lineText.length();

    // Check if cursor is within the array bounds
    if(column > static_cast<int>(closeBracketPos))
        return;

    // Find the owning prim to get its type for filtering
    std::string primTypeName;
    std::optional<PrimSymbol> owning = findOwningPrim(syms, line, column);
    if(owning.has_value())
    {
        primTypeName = owning->typeName();
    }

    // Get all applied API schema names, filtered by prim type if available
    std::optional<std::vector<std::string>> apiSchemasOpt = listAppliedAPISchemas(primTypeName);
    if(!apiSchemasOpt.has_value() || apiSchemasOpt->empty())
        return;

    // Determine replace range: find the current quoted string or create insertion point
    TextRange replace;
    replace.startLine = line;
    replace.endLine = line;

    // Find if cursor is within quotes
    std::size_t cursorPos = static_cast<std::size_t>(column);
    std::size_t lastQuotePos = lineText.rfind('"', cursorPos);
    std::size_t nextQuotePos = lineText.find('"', cursorPos);
    
    // If cursor is after closing quote, find the opening quote by searching from cursor position
    if(lastQuotePos == std::string::npos && cursorPos > 0)
    {
        lastQuotePos = lineText.rfind('"', cursorPos - 1);
    }

    if(lastQuotePos != std::string::npos && lastQuotePos > bracketPos &&
       (nextQuotePos == std::string::npos || nextQuotePos > cursorPos))
    {
        // Cursor is inside a quoted string - replace the content
        replace.startColumn = static_cast<int>(lastQuotePos + 1);
        replace.endColumn = nextQuotePos == std::string::npos ? static_cast<int>(closeBracketPos)
                                                              : static_cast<int>(nextQuotePos);
    }
    else
    {
        // Cursor is not in quotes - insert at cursor position
        replace.startColumn = column;
        replace.endColumn = column;
    }

    // Get current prefix for filtering
    std::string prefix;
    if(lastQuotePos != std::string::npos && lastQuotePos > bracketPos &&
       (nextQuotePos == std::string::npos || nextQuotePos >= cursorPos))
    {
        // Cursor is inside quotes or on closing quote - extract text from after opening quote to cursor
        std::size_t quoteContentStart = lastQuotePos + 1;
        if(cursorPos >= quoteContentStart)
        {
            // Include the character at cursor position in the prefix
            prefix = lineText.substr(quoteContentStart, cursorPos - quoteContentStart + 1);
        }
    }
    else if(replace.startColumn >= 0 && replace.endColumn >= replace.startColumn &&
            replace.endColumn <= static_cast<int>(lineText.size()))
    {
        prefix = lineText.substr(static_cast<std::size_t>(replace.startColumn),
                                 static_cast<std::size_t>(replace.endColumn - replace.startColumn));
    }
    
    // Debug: print prefix extraction info
    // std::cerr << "DEBUG: prefix='" << prefix << "' cursorPos=" << cursorPos 
    //           << " lastQuotePos=" << lastQuotePos << " nextQuotePos=" << nextQuotePos 
    //           << " bracketPos=" << bracketPos << std::endl;

    // Add completion items for matching API schemas
    for(const std::string& apiSchema : *apiSchemasOpt)
    {
        if(!prefix.empty() && apiSchema.rfind(prefix, 0) != 0)
            continue;

        CompletionItem item;
        item.label = apiSchema;
        // Only add quotes if we're not already inside quotes
        if(lastQuotePos == std::string::npos || lastQuotePos <= bracketPos)
            item.insertText = "\"" + apiSchema + "\"";
        else
            item.insertText = apiSchema;
        item.replaceRange = replace;
        out.push_back(std::move(item));
    }
}

std::vector<CompletionItem> getCompletions(const Document& doc, int line, int column)
{
    std::vector<CompletionItem> out;
    const std::string& text = doc.text();

    auto [lineStart, lineEnd] = lineStartEndOffsets(text, line);
    if(lineStart >= lineEnd || lineEnd > text.size())
        return out;
    std::string lineText = text.substr(lineStart, lineEnd - lineStart);

    DocumentSymbols syms = doc.getSymbols();

    addPrimTypeCompletions(out, line, column, lineText);
    addApiSchemaCompletions(out, syms, line, column, lineText);
    addShaderInfoIdCompletions(out, doc, syms, line, column, lineText);
    addShaderPortCompletions(out, syms, line, column, lineText, false);
    addShaderPortCompletions(out, syms, line, column, lineText, true);

    return out;
}
