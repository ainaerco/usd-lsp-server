#pragma once

#include "symbol.hpp"
#include <string>
#include <vector>

class Document;

/** A single LSP-style diagnostic (range, message, severity). No JSON/LSP types. */
struct LspDiagnostic
{
    TextRange range;
    std::string message;
    int severity = 1; /* 1 = Error, 2 = Warning, 3 = Information */
};

/**
 * Collect all diagnostics for a document: syntax (parse) errors and schema attribute
 * type mismatches when the adapter provides expected types.
 */
std::vector<LspDiagnostic> getDocumentDiagnostics(const Document& doc);
