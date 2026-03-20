// prim_index_demo.cpp
//
// Standalone demonstration of PrimIndex building and Go-To-Definition
// resolution for .usda (USD ASCII) files.
//
// Compile:  g++ -std=c++17 prim_index_demo.cpp -o prim_index_demo
// Run:      ./prim_index_demo
//
// No dependencies beyond the C++17 standard library.
//
// ── Architecture note ────────────────────────────────────────────────────────
// In the real LSP server the "Tokenizer / Parser" section below is replaced
// by an incremental Tree-sitter parse.  Everything from PrimIndex onward —
// the data model, the PrimIndexBuilder, and the GotoDefinitionProvider —
// would be structurally identical; only the node-walking API changes.
// ─────────────────────────────────────────────────────────────────────────────

#include <algorithm>
#include <cassert>
#include <functional>
#include <iostream>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

// ═══════════════════════════════════════════════════════════════════════════
// §1  LSP primitive types
// ═══════════════════════════════════════════════════════════════════════════

struct Position {
    int line;       // 0-based
    int character;  // 0-based, UTF-16 code units (matches LSP spec)
};

struct Range {
    Position start;
    Position end;

    bool contains(Position p) const {
        if (p.line < start.line || p.line > end.line) return false;
        if (p.line == start.line && p.character < start.character) return false;
        if (p.line == end.line   && p.character > end.character)   return false;
        return true;
    }
};

struct Location {
    std::string uri;   // "file:///abs/path/to/scene.usda" or "self"
    Range range;
};

// ═══════════════════════════════════════════════════════════════════════════
// §2  Prim Index data model
//     Mirrors what the Tree-sitter PrimIndexBuilder would populate.
// ═══════════════════════════════════════════════════════════════════════════

// A single composition arc (references, payload, inherits, specializes)
struct ArcRecord {
    std::string assetPath;   // raw asset path string, e.g. "./geo/car.usda"
                             // empty for same-file arcs (inherits/specializes)
    std::string primPath;    // SdfPath string, e.g. "/World/Car"
    Range       sourceRange; // range of the entire arc value in the source text
    Range       pathRange;   // range of just the primPath token (jump target)
};

// A relationship target (rel foo = </Path>)
struct RelTargetRecord {
    std::string path;
    Range       pathRange;
};

// An attribute connection (float foo.connect = </Prim.attr>)
struct ConnectionRecord {
    std::string path;        // full connection path "/Prim.attr"
    Range       pathRange;
};

struct AttrRecord {
    std::string name;
    std::string typeName;    // "float", "color3f", "token", "float[]", ...
    bool        isArray      = false;
    Range       nameRange;
    Range       valueRange;
    std::vector<ConnectionRecord> connections;
};

struct RelRecord {
    std::string name;
    Range       nameRange;
    std::vector<RelTargetRecord> targets;
};

struct PrimRecord {
    std::string path;        // absolute SdfPath, e.g. "/World/Car/Body"
    std::string specifier;   // "def" | "over" | "class"
    std::string typeName;    // schema type, e.g. "Xform", "Mesh", ""
    Range       headerRange; // range of the "def Xform "Name"" line
    Range       bodyRange;   // full { } block including braces

    std::vector<ArcRecord>   references;
    std::vector<ArcRecord>   inherits;
    std::vector<ArcRecord>   specializes;
    std::vector<AttrRecord>  attributes;
    std::vector<RelRecord>   relationships;
};

// The index for one file — a flat map from SdfPath → PrimRecord
// plus a positional index for efficient "what's at this cursor?" lookup.
struct PrimIndex {
    std::string uri;  // canonical file URI this index belongs to

    // Primary lookup: path → record
    std::unordered_map<std::string, PrimRecord> byPath;

    // All records in document order (for range searches)
    std::vector<PrimRecord*> byOrder;

    void insert(PrimRecord rec) {
        auto [it, ok] = byPath.emplace(rec.path, std::move(rec));
        byOrder.push_back(&it->second);
    }

    // Find the deepest prim whose bodyRange contains the position
    const PrimRecord* primAt(Position pos) const {
        const PrimRecord* best = nullptr;
        for (const auto* r : byOrder)
            if (r->bodyRange.contains(pos))
                best = r;   // later (deeper) wins
        return best;
    }
};

// ═══════════════════════════════════════════════════════════════════════════
// §3  Minimal .usda tokenizer  (Tree-sitter replacement for this demo)
//
//     Recognises enough syntax to extract:
//       • def / over / class blocks
//       • references / inherits / specializes arcs
//       • rel declarations with targets
//       • attribute declarations with .connect syntax
//
//     Real server: delete this section; feed ts_node_t from tree-sitter.
// ═══════════════════════════════════════════════════════════════════════════

namespace parser {

// Split source into lines (preserves empty lines so line numbers stay correct)
static std::vector<std::string> splitLines(const std::string& src) {
    std::vector<std::string> lines;
    std::istringstream ss(src);
    std::string line;
    while (std::getline(ss, line))
        lines.push_back(line);
    return lines;
}

// Find the column of a substring in a line (returns -1 if not found)
static int col(const std::string& line, const std::string& token, int offset = 0) {
    auto pos = line.find(token, offset);
    return pos == std::string::npos ? -1 : static_cast<int>(pos);
}

static Range lineRange(int lineNo, const std::string& line,
                       const std::string& token, int colOffset = 0) {
    int c = col(line, token, colOffset);
    if (c < 0) return {{lineNo,0},{lineNo,0}};
    return {{lineNo, c}, {lineNo, c + (int)token.size()}};
}

// Patterns used by the builder
static const std::regex kPrimHeader(
    R"(^\s*(def|over|class)\s+(\w+)?\s*\"([^\"]+)\"\s*(\(.*\))?\s*\{?\s*$)");
static const std::regex kRefLine(
    R"(references\s*=\s*@([^@]*)@(<([^>]*)>)?)");
static const std::regex kInheritsLine(
    R"(inherits\s*=\s*(<([^>]*)>)?)");
static const std::regex kRelLine(
    R"(^\s*rel\s+(\S+)\s*=\s*(<([^>]*)>)?)");
static const std::regex kConnectLine(
    R"(^\s*(\w[\w\[\]:]*)\s+([\w:]+)\.connect\s*=\s*<([^>]*)>)");
static const std::regex kAttrLine(
    R"(^\s*(uniform\s+|varying\s+)?([\w\[\]]+)\s+([\w:]+)\s*=)");

} // namespace parser

// ═══════════════════════════════════════════════════════════════════════════
// §4  PrimIndexBuilder
//     Walks lines, maintains a path stack, populates PrimIndex.
// ═══════════════════════════════════════════════════════════════════════════

PrimIndex buildIndex(const std::string& uri, const std::string& source) {
    PrimIndex index;
    index.uri = uri;

    auto lines = parser::splitLines(source);
    int  nLines = (int)lines.size();

    // Stack tracks open prim scopes: (path, opening-line, brace-depth-at-open)
    struct StackEntry {
        std::string path;
        int         openLine;
        int         braceDepth; // depth *before* this prim's opening brace
    };
    std::vector<StackEntry> stack;
    int braceDepth = 0;

    // We do two passes:
    // Pass 1 – identify all prim headers + their body ranges
    // Pass 2 – scan attribute / arc lines within each prim's body range
    //
    // For this demo we merge into one forward pass with deferred body-close.

    // We accumulate prims then close them when their closing brace is found.
    // "open prims" tracks records not yet finalised.
    std::unordered_map<std::string, PrimRecord> open; // path → partial record

    std::smatch m;

    for (int i = 0; i < nLines; ++i) {
        const std::string& line = lines[i];

        // ── Count brace deltas ────────────────────────────────────────────
        int openBraces  = (int)std::count(line.begin(), line.end(), '{');
        int closeBraces = (int)std::count(line.begin(), line.end(), '}');

        // ── Prim header ───────────────────────────────────────────────────
        if (std::regex_search(line, m, parser::kPrimHeader)) {
            std::string spec     = m[1];
            std::string typeName = m[2].matched ? std::string(m[2]) : "";
            std::string name     = m[3];

            // Build absolute path
            std::string parentPath = stack.empty() ? "" : stack.back().path;
            std::string path = parentPath + "/" + name;

            PrimRecord rec;
            rec.path        = path;
            rec.specifier   = spec;
            rec.typeName    = typeName;
            rec.headerRange = {{i, 0}, {i, (int)line.size()}};
            rec.bodyRange   = {{i, 0}, {i, (int)line.size()}}; // close updated later

            open[path] = std::move(rec);
            stack.push_back({path, i, braceDepth});
        }

        // ── Update brace depth ────────────────────────────────────────────
        braceDepth += openBraces - closeBraces;

        // ── Close prim scopes ─────────────────────────────────────────────
        while (!stack.empty() && braceDepth <= stack.back().braceDepth) {
            auto& entry = stack.back();
            if (open.count(entry.path)) {
                auto& rec = open[entry.path];
                rec.bodyRange.end = {i, (int)line.size()};
                index.insert(std::move(rec));
                open.erase(entry.path);
            }
            stack.pop_back();
        }

        // ── Arcs & attributes (only inside an open prim) ─────────────────
        if (stack.empty()) continue;
        const std::string& currentPath = stack.back().path;
        if (!open.count(currentPath)) continue;
        PrimRecord& cur = open[currentPath];

        // references = @./file.usda@</Path>
        if (std::regex_search(line, m, parser::kRefLine)) {
            ArcRecord arc;
            arc.assetPath   = m[1];
            arc.primPath    = m[3].matched ? std::string(m[3]) : "";
            arc.sourceRange = {{i,0},{i,(int)line.size()}};
            // pathRange: position of the </Path> token
            if (m[3].matched) {
                int c = parser::col(line, "<" + arc.primPath + ">");
                arc.pathRange = {{i,c},{i,c+(int)arc.primPath.size()+2}};
            }
            cur.references.push_back(arc);
        }

        // inherits = </Path>
        if (std::regex_search(line, m, parser::kInheritsLine)) {
            ArcRecord arc;
            arc.primPath    = m[2].matched ? std::string(m[2]) : "";
            arc.sourceRange = {{i,0},{i,(int)line.size()}};
            if (m[2].matched) {
                int c = parser::col(line, "<" + arc.primPath + ">");
                arc.pathRange = {{i,c},{i,c+(int)arc.primPath.size()+2}};
            }
            cur.inherits.push_back(arc);
        }

        // rel name = </Path>
        if (std::regex_search(line, m, parser::kRelLine)) {
            RelRecord rel;
            rel.name      = m[1];
            rel.nameRange = parser::lineRange(i, line, std::string(m[1]));
            if (m[3].matched) {
                RelTargetRecord tgt;
                tgt.path = m[3];
                int c = parser::col(line, "<" + tgt.path + ">");
                tgt.pathRange = {{i,c},{i,c+(int)tgt.path.size()+2}};
                rel.targets.push_back(tgt);
            }
            cur.relationships.push_back(rel);
        }

        // float inputs:roughness.connect = </Mat/PBR.outputs:roughness>
        if (std::regex_search(line, m, parser::kConnectLine)) {
            AttrRecord attr;
            attr.typeName   = m[2];
            attr.name       = m[3];
            attr.nameRange  = parser::lineRange(i, line, std::string(m[3]));
            attr.valueRange = {{i,0},{i,(int)line.size()}};

            ConnectionRecord conn;
            conn.path = m[4].matched ? std::string(m[4]) : "";
            if (!conn.path.empty()) {
                int c = parser::col(line, "<" + conn.path + ">");
                conn.pathRange = {{i,c},{i,c+(int)conn.path.size()+2}};
                attr.connections.push_back(conn);
            }
            cur.attributes.push_back(attr);
        }
        // plain attribute (no connect)
        else if (std::regex_search(line, m, parser::kAttrLine)) {
            AttrRecord attr;
            attr.typeName   = m[2];
            attr.name       = m[3];
            attr.nameRange  = parser::lineRange(i, line, std::string(m[3]));
            attr.valueRange = {{i,0},{i,(int)line.size()}};
            attr.isArray    = attr.typeName.find("[]") != std::string::npos;
            cur.attributes.push_back(attr);
        }
    }

    return index;
}

// ═══════════════════════════════════════════════════════════════════════════
// §5  Go-To-Definition provider
// ═══════════════════════════════════════════════════════════════════════════

// Result of a go-to-definition request
struct GotoResult {
    enum class Kind { SameFile, CrossFile, Unresolved };
    Kind        kind       = Kind::Unresolved;
    std::string targetUri;
    std::string targetPath; // SdfPath of the target prim/attr
    Range       originRange;
    Range       targetRange;
    std::string reason;     // human-readable for diagnostics
};

// In the real server this calls SdfLayerCache::Get(assetPath) instead.
// Here we accept a lookup lambda so tests can inject a second index.
using LayerLookup = std::function<const PrimIndex*(const std::string& assetPath)>;

class GotoDefinitionProvider {
public:
    GotoDefinitionProvider(const PrimIndex& index, LayerLookup lookup)
        : index_(index), lookup_(std::move(lookup)) {}

    std::optional<GotoResult> resolve(Position cursor) const {
        // Find which prim the cursor is inside
        const PrimRecord* prim = index_.primAt(cursor);
        if (!prim) return std::nullopt;

        // Check references arcs
        for (const auto& arc : prim->references) {
            if (arc.pathRange.contains(cursor))
                return resolveArc(arc, arc.pathRange);
        }

        // Check inherits arcs
        for (const auto& arc : prim->inherits) {
            if (arc.pathRange.contains(cursor))
                return resolveArc(arc, arc.pathRange);
        }

        // Check relationship targets
        for (const auto& rel : prim->relationships) {
            for (const auto& tgt : rel.targets) {
                if (tgt.pathRange.contains(cursor))
                    return resolvePath(tgt.path, tgt.pathRange,
                                       "" /*same file*/);
            }
        }

        // Check attribute connections
        for (const auto& attr : prim->attributes) {
            for (const auto& conn : attr.connections) {
                if (conn.pathRange.contains(cursor)) {
                    // Connection paths may include a property name: /Prim.attr
                    // Strip the property suffix to find the prim path.
                    std::string primPart = conn.path;
                    auto dot = primPart.rfind('.');
                    if (dot != std::string::npos)
                        primPart = primPart.substr(0, dot);
                    return resolvePath(primPart, conn.pathRange, "" /*same file*/);
                }
            }
        }

        return std::nullopt;
    }

private:
    const PrimIndex& index_;
    LayerLookup      lookup_;

    GotoResult resolveArc(const ArcRecord& arc, Range origin) const {
        if (arc.assetPath.empty()) {
            // Same-file arc (inherits/specializes)
            return resolvePath(arc.primPath, origin, "");
        }
        // Cross-file: delegate to the layer cache (SdfLayer in production)
        const PrimIndex* other = lookup_(arc.assetPath);
        if (!other) {
            GotoResult r;
            r.kind        = GotoResult::Kind::Unresolved;
            r.originRange = origin;
            r.reason      = "asset not found: " + arc.assetPath;
            return r;
        }
        return resolvePathIn(*other, arc.primPath, origin, other->uri);
    }

    GotoResult resolvePath(const std::string& path, Range origin,
                           const std::string& assetHint) const {
        if (assetHint.empty())
            return resolvePathIn(index_, path, origin, index_.uri);
        const PrimIndex* other = lookup_(assetHint);
        if (!other) {
            GotoResult r;
            r.kind        = GotoResult::Kind::Unresolved;
            r.originRange = origin;
            r.reason      = "asset not found: " + assetHint;
            return r;
        }
        return resolvePathIn(*other, path, origin, other->uri);
    }

    static GotoResult resolvePathIn(const PrimIndex& target,
                                    const std::string& path,
                                    Range origin,
                                    const std::string& uri) {
        auto it = target.byPath.find(path);
        GotoResult r;
        r.originRange = origin;
        if (it == target.byPath.end()) {
            r.kind   = GotoResult::Kind::Unresolved;
            r.reason = "prim not found: " + path;
            return r;
        }
        r.kind        = (uri == "self") ? GotoResult::Kind::SameFile
                                        : GotoResult::Kind::CrossFile;
        r.targetUri   = uri;
        r.targetPath  = path;
        r.targetRange = it->second.headerRange;
        return r;
    }
};

// ═══════════════════════════════════════════════════════════════════════════
// §6  Pretty-print helpers
// ═══════════════════════════════════════════════════════════════════════════

static std::string rangeStr(Range r) {
    return std::to_string(r.start.line) + ":" + std::to_string(r.start.character)
         + "–" + std::to_string(r.end.line) + ":" + std::to_string(r.end.character);
}

static void printIndex(const PrimIndex& idx) {
    std::cout << "── PrimIndex: " << idx.uri << " ──\n";
    for (const auto* p : idx.byOrder) {
        std::cout << "  " << p->specifier << " " << p->typeName
                  << " \"" << p->path << "\""
                  << "  body=" << rangeStr(p->bodyRange) << "\n";
        for (const auto& arc : p->references)
            std::cout << "    references  @" << arc.assetPath << "@"
                      << "<" << arc.primPath << ">"
                      << "  pathRange=" << rangeStr(arc.pathRange) << "\n";
        for (const auto& arc : p->inherits)
            std::cout << "    inherits    <" << arc.primPath << ">"
                      << "  pathRange=" << rangeStr(arc.pathRange) << "\n";
        for (const auto& rel : p->relationships)
            for (const auto& t : rel.targets)
                std::cout << "    rel " << rel.name << " → <" << t.path << ">"
                          << "  pathRange=" << rangeStr(t.pathRange) << "\n";
        for (const auto& attr : p->attributes)
            for (const auto& c : attr.connections)
                std::cout << "    " << attr.name << ".connect → <" << c.path << ">"
                          << "  pathRange=" << rangeStr(c.pathRange) << "\n";
    }
    std::cout << "\n";
}

static void printGoto(const std::string& label, Position cursor,
                      std::optional<GotoResult> result) {
    std::cout << "goto(" << cursor.line << ":" << cursor.character
              << ")  [" << label << "]\n";
    if (!result) {
        std::cout << "  → no symbol at cursor\n\n";
        return;
    }
    switch (result->kind) {
    case GotoResult::Kind::SameFile:
        std::cout << "  → same-file  path=" << result->targetPath
                  << "  at " << rangeStr(result->targetRange) << "\n\n";
        break;
    case GotoResult::Kind::CrossFile:
        std::cout << "  → cross-file  uri=" << result->targetUri
                  << "  path=" << result->targetPath
                  << "  at " << rangeStr(result->targetRange) << "\n\n";
        break;
    case GotoResult::Kind::Unresolved:
        std::cout << "  → unresolved: " << result->reason << "\n\n";
        break;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// §7  Demo
// ═══════════════════════════════════════════════════════════════════════════

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    // ── Scene A: the file being edited ────────────────────────────────────
    const std::string sourceA = R"(
#usda 1.0

def Xform "World" {

    def Mesh "Ground" (
        references = @./geo/terrain.usda@</Terrain/Mesh>
    ) {
        float[] points = [0, 1, 2]
    }

    def Material "BaseMat" {
        token outputs:surface.connect = </World/BaseMat/PBRShader.outputs:surface>

        def Shader "PBRShader" {
            uniform token info:id = "UsdPreviewSurface"
            float inputs:roughness = 0.4
        }
    }

    def Xform "Props" (
        inherits = </World/BaseMat>
    ) {
        rel material:binding = </World/BaseMat>
    }
}

class Xform "_BaseAsset" {
    float myProp = 1.0
}
)";

    // ── Scene B: a referenced file (simulates what SdfLayer returns) ──────
    const std::string sourceB = R"(
#usda 1.0

def Xform "Terrain" {
    def Mesh "Mesh" {
        float[] points = [0,0,0, 1,0,0]
    }
}
)";

    PrimIndex indexA = buildIndex("file:///scene/scene.usda", sourceA);
    PrimIndex indexB = buildIndex("file:///scene/geo/terrain.usda", sourceB);

    printIndex(indexA);
    printIndex(indexB);

    // Layer lookup: in production this calls SdfLayerCache::Get(assetPath)
    LayerLookup lookup = [&](const std::string& asset) -> const PrimIndex* {
        if (asset == "./geo/terrain.usda") return &indexB;
        return nullptr;
    };

    GotoDefinitionProvider provider(indexA, lookup);

    std::cout << "═══ Go-To-Definition Results ═══\n\n";

    // ── Test 1: cursor on the primPath inside a references arc
    //    Line 8 (0-based), somewhere on "<Terrain/Mesh>"
    printGoto("references arc primPath",
              {7, 44},   // line 7 = "        references = @./geo/terrain.usda@</Terrain/Mesh>"
              provider.resolve({7, 44}));

    // ── Test 2: cursor on an inherits path
    //    Line 22 (0-based): "        inherits = </World/BaseMat>"
    printGoto("inherits arc",
              {22, 24},
              provider.resolve({22, 24}));

    // ── Test 3: cursor on a relationship target
    //    "        rel material:binding = </World/BaseMat>"
    printGoto("relationship target",
              {25, 38},
              provider.resolve({25, 38}));

    // ── Test 4: cursor on an attribute connection
    //    "        token outputs:surface.connect = </World/BaseMat/PBRShader..."
    printGoto("attribute connection",
              {14, 55},
              provider.resolve({14, 55}));

    // ── Test 5: cursor in whitespace (no symbol)
    printGoto("whitespace (no symbol)",
              {3, 0},
              provider.resolve({3, 0}));

    // ── Test 6: unresolved cross-file reference
    const std::string sourceC = R"(
#usda 1.0
def Xform "Shot" {
    def Mesh "Hero" (
        references = @./missing.usda@</Props/Hero>
    ) {
    }
}
)";
    PrimIndex indexC = buildIndex("file:///scene/shot.usda", sourceC);
    GotoDefinitionProvider providerC(indexC, [](const std::string&) -> const PrimIndex* {
        return nullptr; // nothing cached — would trigger SdfLayer load + size guard
    });
    printGoto("unresolved asset",
              {4, 38},
              providerC.resolve({4, 38}));

    return 0;
}