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
     * API). For Shader prims with info:id, use SDR expected type for inputs:/outputs:. */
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

        std::optional<std::string> expected;
        const bool isShaderIO =
            (propertyName.size() > 7 && propertyName.compare(0, 7, "inputs:") == 0) ||
            (propertyName.size() > 8 && propertyName.compare(0, 8, "outputs:") == 0);
        if(isShaderIO && owningPrim->shaderId().has_value())
        {
            expected = getShaderAttributeExpectedType(*owningPrim->shaderId(), propertyName);
        }
        if(!expected.has_value())
        {
            expected = getAttributeExpectedType(owningPrim->typeName(), propertyName);
            if(!expected.has_value())
            {
                for(const std::string& schemaName : owningPrim->appliedAPISchemas())
                {
                    expected = getAttributeExpectedType(schemaName, propertyName);
                    if(expected.has_value())
                        break;
                }
            }
        }
        if(!expected.has_value() || declaredType.empty() || *expected == declaredType)
            continue;

        LspDiagnostic lsp;
        lsp.range = prop.typeRange().value_or(prop.range());
        const bool fromShader = isShaderIO && owningPrim->shaderId().has_value();
        lsp.message = "Attribute '" + propertyName + "' expects type '" + *expected +
                      "' according to " + (fromShader ? "shader definition" : "schema") +
                      ", not '" + declaredType + "'";
        lsp.severity = 2; /* Warning */
        out.push_back(std::move(lsp));
    }

    /* Token attributes: check assigned value is in allowedTokens (shader SDR or schema). */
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

        std::optional<std::vector<std::string>> allowed;
        bool fromShader = false;
        if(owningPrim->typeName() == "Shader" && owningPrim->shaderId().has_value() &&
           propertyName.size() > 7 && propertyName.compare(0, 7, "inputs:") == 0)
        {
            allowed = getShaderAttributeAllowedTokens(*owningPrim->shaderId(), propertyName);
            fromShader = allowed.has_value() && !allowed->empty();
        }
        if(!allowed.has_value() || allowed->empty())
        {
            allowed = getAttributeAllowedTokens(owningPrim->typeName(), propertyName);
            if(!allowed.has_value() || allowed->empty())
            {
                for(const std::string& schemaName : owningPrim->appliedAPISchemas())
                {
                    allowed = getAttributeAllowedTokens(schemaName, propertyName);
                    if(allowed.has_value() && !allowed->empty())
                        break;
                }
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
                      "\" is not in " + (fromShader ? "shader" : "schema") + " allowedTokens: [" +
                      allowedList + "]";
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
