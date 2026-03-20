#include <gtest/gtest.h>
#include "document.hpp"
#include "syntax.hpp"
#include "text_utils.hpp"
#include <fstream>

std::string readFile(const std::string& path)
{
    std::ifstream file(path);
    if(!file.is_open())
        return "";
    std::string content((std::istreambuf_iterator<char>(file)),
                        std::istreambuf_iterator<char>());
    return content;
}

TEST(DebugConnections, ExtractConnections)
{
    std::string text = readFile("fixtures/attribute_connections.usda");
    ASSERT_FALSE(text.empty()) << "fixture file not found";
    
    Document doc(text, "fixtures/attribute_connections.usda");
    doc.getParseResult();
    DocumentSymbols symbols = doc.getSymbols();
    
    std::cout << "Number of prims: " << symbols.prims.size() << std::endl;
    for(const auto& prim : symbols.prims)
    {
        std::cout << "Prim: " << prim.primPath() << " at (" << prim.range().startLine << ", " << prim.range().startColumn << ")" << std::endl;
    }
    
    std::cout << "Number of connections: " << symbols.connections.size() << std::endl;
    
    for(const auto& conn : symbols.connections)
    {
        std::cout << "Connection:" << std::endl;
        std::cout << "  PrimPath: " << conn.primPath() << std::endl;
        std::cout << "  AttrName: " << conn.attrName() << std::endl;
        std::cout << "  ConnectionPath: " << conn.connectionPath() << std::endl;
        std::cout << "  PathRange: (" << conn.pathRange().startLine << ", " << conn.pathRange().startColumn 
                  << ") to (" << conn.pathRange().endLine << ", " << conn.pathRange().endColumn << ")" << std::endl;
        std::cout << "  Range: (" << conn.range().startLine << ", " << conn.range().startColumn 
                  << ") to (" << conn.range().endLine << ", " << conn.range().endColumn << ")" << std::endl;
    }
    
    EXPECT_GT(symbols.connections.size(), 0) << "No connections found";
    
    // Test cursor position
    std::size_t pos = text.find("</World/BaseMat/PBRShader.outputs:surface>");
    ASSERT_NE(pos, std::string::npos) << "fixture should contain connection path";
    std::cout << "Connection path found at offset: " << pos << std::endl;
    auto [line, col] = offsetToPoint(text, pos + 2);
    std::cout << "Cursor position at offset " << (pos + 2) << ": line " << line << ", column " << col << std::endl;
    
    // Check if cursor is within path range
    for(const auto& conn : symbols.connections)
    {
        bool inPathRange = (line >= conn.pathRange().startLine && line <= conn.pathRange().endLine &&
                           col >= conn.pathRange().startColumn && col <= conn.pathRange().endColumn);
        std::cout << "Cursor in path range: " << (inPathRange ? "YES" : "NO") << std::endl;
        
        if(inPathRange)
        {
            std::string connectionPath = conn.connectionPath();
            std::string primPart = connectionPath;
            auto dot = primPart.rfind('.');
            if(dot != std::string::npos)
                primPart = primPart.substr(0, dot);
            std::cout << "Prim part after stripping suffix: " << primPart << std::endl;
            
            // Simulate normalizePrimPath
            std::string path = primPart;
            while(!path.empty() && (path.front() == '<' || std::isspace(static_cast<unsigned char>(path.front()))))
                path.erase(0, 1);
            while(!path.empty() && (path.back() == '>' || std::isspace(static_cast<unsigned char>(path.back()))))
                path.pop_back();
            if(!path.empty() && path.front() != '/')
                path = "/" + path;
            std::cout << "Normalized path: " << path << std::endl;
            
            // Check if any prim matches
            bool found = false;
            for(const auto& prim : symbols.prims)
            {
                if(prim.primPath() == path)
                {
                    std::cout << "Found matching prim: " << prim.primPath() << " at line " << prim.range().startLine << std::endl;
                    found = true;
                }
            }
            if(!found)
                std::cout << "No matching prim found for path: " << path << std::endl;
        }
    }
}
