#pragma once

#include "symbol.hpp"
#include <optional>
#include <string>
#include <vector>

class Document;

struct CompletionItem
{
    std::string label;
    std::string insertText;
    TextRange replaceRange;
};

std::vector<CompletionItem> getCompletions(const Document& doc, int line, int column);
