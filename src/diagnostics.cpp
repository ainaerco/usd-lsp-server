#include "diagnostics.hpp"
#include "adapter.hpp"
#include "document.hpp"
#include "syntax.hpp"
#include <algorithm>

std::vector<LspDiagnostic> getDocumentDiagnostics(const Document& doc)
{
    std::vector<LspDiagnostic> out;

    const UsdParseResult& parseResult = doc.getParseResult();
    const std::string& text = doc.text();

    /* Syntax diagnostics from parse errors. */
    std::vector<UsdDiagnostic> syntaxDiags = getDiagnostics(parseResult, text);
    for(const UsdDiagnostic& d : syntaxDiags)
    {
        LspDiagnostic lsp;
        lsp.range = d.range;
        lsp.message = d.message;
        lsp.severity = (d.severity > 0) ? d.severity : 1;
        out.push_back(std::move(lsp));
    }

    /* Schema diagnostics: unknown prim type. */
    DocumentSymbols syms = doc.getSymbols();
    for(const PrimSymbol& prim : syms.prims)
    {
        const std::string& typeName = prim.typeName();
        if(typeName.empty())
            continue;
        if(isRegisteredPrimType(typeName))
            continue;
        LspDiagnostic lsp;
        lsp.range = prim.typeNameRange().value_or(prim.range());
        lsp.message = "'" + typeName + "' is not a registered prim type in USD";
        lsp.severity = 2; /* Warning */
        out.push_back(std::move(lsp));
    }

    /* Schema diagnostics: attribute type mismatch with prim class definition (concrete + applied
     * API). */
    for(const PropertySymbol& prop : syms.properties)
    {
        const std::string& primPath = prop.primPath();
        const std::string& propertyName = prop.propertyName();
        const std::string& declaredType = prop.propertyType();

        const PrimSymbol* owningPrim = nullptr;
        for(const PrimSymbol& prim : syms.prims)
        {
            if(prim.primPath() == primPath)
            {
                owningPrim = &prim;
                break;
            }
        }
        if(!owningPrim)
            continue;

        std::optional<std::string> expected =
            getAttributeExpectedType(owningPrim->typeName(), propertyName);
        if(!expected.has_value())
        {
            for(const std::string& schemaName : owningPrim->appliedAPISchemas())
            {
                expected = getAttributeExpectedType(schemaName, propertyName);
                if(expected.has_value())
                    break;
            }
        }
        if(!expected.has_value() || *expected == declaredType)
            continue;

        LspDiagnostic lsp;
        lsp.range = prop.typeRange().value_or(prop.range());
        lsp.message = "Attribute '" + propertyName + "' expects type '" + *expected +
                      "' according to schema, not '" + declaredType + "'";
        lsp.severity = 2; /* Warning */
        out.push_back(std::move(lsp));
    }

    /* Token attributes: check assigned value is in schema allowedTokens (concrete + applied API). */
    for(const PropertySymbol& prop : syms.properties)
    {
        const std::string& primPath = prop.primPath();
        const std::string& propertyName = prop.propertyName();
        const std::string& declaredType = prop.propertyType();
        if(declaredType != "token")
            continue;

        std::optional<std::string> assigned = prop.defaultValue();
        if(!assigned.has_value())
            continue;

        const PrimSymbol* owningPrim = nullptr;
        for(const PrimSymbol& prim : syms.prims)
        {
            if(prim.primPath() == primPath)
            {
                owningPrim = &prim;
                break;
            }
        }
        if(!owningPrim)
            continue;

        std::optional<std::vector<std::string>> allowed =
            getAttributeAllowedTokens(owningPrim->typeName(), propertyName);
        if(!allowed.has_value() || allowed->empty())
        {
            for(const std::string& schemaName : owningPrim->appliedAPISchemas())
            {
                allowed = getAttributeAllowedTokens(schemaName, propertyName);
                if(allowed.has_value() && !allowed->empty())
                    break;
            }
        }
        if(!allowed.has_value() || allowed->empty())
            continue;

        auto it = std::find(allowed->begin(), allowed->end(), *assigned);
        if(it != allowed->end())
            continue;

        std::string allowedList;
        for(size_t i = 0; i < allowed->size(); ++i)
        {
            if(i > 0)
                allowedList += ", ";
            allowedList += "\"" + (*allowed)[i] + "\"";
        }
        LspDiagnostic lsp;
        lsp.range = prop.valueRange().value_or(prop.range());
        lsp.message = "Token attribute '" + propertyName + "' value \"" + *assigned +
                      "\" is not in schema allowedTokens: [" + allowedList + "]";
        lsp.severity = 2; /* Warning */
        out.push_back(std::move(lsp));
    }

    /* Applied API schemas: report unknown applied API schema names (squiggly on the entry only). */
    for(const PrimSymbol& prim : syms.prims)
    {
        const std::vector<std::string>& schemas = prim.appliedAPISchemas();
        for(std::size_t i = 0; i < schemas.size(); ++i)
        {
            std::optional<bool> valid = isValidAppliedAPISchema(schemas[i]);
            if(valid.has_value() && !*valid)
            {
                LspDiagnostic lsp;
                lsp.range = prim.appliedAPISchemaRange(i).value_or(prim.range());
                lsp.message =
                    "Applied API schema '" + schemas[i] + "' is not a known applied API schema";
                lsp.severity = 2; /* Warning */
                out.push_back(std::move(lsp));
            }
        }
    }

    return out;
}
