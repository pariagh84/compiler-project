#include "hover.hpp"
#include "navigation.hpp"
#include <sstream>

namespace {

const char* symbolKindName(semantics::SymbolKind kind) {
    switch (kind) {
        case semantics::SymbolKind::Variable:
            return "variable";
        case semantics::SymbolKind::Function:
            return "function";
        case semantics::SymbolKind::Parameter:
            return "parameter";
    }

    return "unknown";
}

std::string signatureOf(const semantics::Symbol& symbol) {
    const auto& type = symbol.type.resolved;
    if (!type || type->kind != semantics::TypeKind::Function) {
        return "";
    }

    std::string result = symbol.name + "(";
    for (std::size_t i = 0; i < type->parameters.size(); ++i) {
        if (i > 0) result += ", ";
        result += semantics::typeName(type->parameters[i]);
    }
    return result + ") -> " + semantics::typeName(type->result);
}

std::string scopePath(const Analysis& a, semantics::ScopeId id) {
    std::string path;
    const auto& scopes = a.resolver().scopes();
    while (scopes.at(id).parent) {
        const auto& scope = scopes.at(id);
        const auto& node = *scope.owner;
        std::string label = node.kind == "FuncDecl" ? "function " + node.token.lexeme :
            node.kind == "Type" ? "signature" : "block";
        path = " / " + label + "@" + std::to_string(node.location.line) + ":" +
               std::to_string(node.location.column) + path;
        id = *scope.parent;
    }
    return "global" + path;
}

std::string trim(const std::string& line) {
    const auto first = line.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return line.substr(first, line.find_last_not_of(" \t\r\n") - first + 1);
}

// Accept adjacent comments and inline documentation on parameters.
std::string documentation(const Analysis& a, const Node& decl) {
    const auto& tokens = a.tokens();
    auto it = std::lower_bound(tokens.begin(), tokens.end(), decl.token.location.offset,
        [](const Token& t, std::size_t offset) { return t.location.offset < offset; });
    std::string result;
    while (it != tokens.begin()) {
        const auto nextLine = it->location.line;
        if ((it - 1)->kind == TokenKind::Whitespace) {
            --it;
            if (nextLine > it->location.line + 1 || it == tokens.begin()) break;
        }
        --it;
        if (it->kind != TokenKind::Comment) break;
        const auto start = it->location.offset;
        if (start) {
            auto prev = a.source().find_last_of("\r\n", start - 1);
            auto begin = prev == std::string::npos ? 0 : prev + 1;
            const bool inlineDoc = it->lexeme.compare(0, 3, "/**") == 0 &&
                                   decl.kind == "ParamDecl";
            if (!inlineDoc && !trim(a.source().substr(begin, start - begin)).empty()) break;
        }
        const auto& raw = it->lexeme;
        const bool block = raw.compare(0, 2, "/*") == 0;
        std::string body = block ? raw.substr(2, raw.size() - 4) : raw.substr(2);
        if (!block && !body.empty() && (body.front() == '/' || body.front() == '!'))
            body.erase(0, 1);
        std::istringstream lines(body);
        std::string line, part;
        while (std::getline(lines, line)) {
            line = trim(line);
            if (block && !line.empty() && line.front() == '*') line = trim(line.substr(1));
            if (!part.empty()) part += '\n';
            part += line;
        }
        result = trim(part + "\n" + result);
        if (block) break;
    }
    return result;
}
} // namespace

std::optional<HoverInfo> hoverAt(const Analysis& a, const Location& at) {
    const auto* s = navigation::symbolAt(a, at);
    if (!s) return std::nullopt;
    const auto& def = navigation::definition(*s);
    auto doc = documentation(a, def);
    for (auto* decl : s->declarations) {
        if (!doc.empty()) break;
        if (decl != &def) doc = documentation(a, *decl);
    }
    return HoverInfo{s->name, symbolKindName(s->kind), s->definition_loc.file,
                     s->definition_loc, semantics::typeName(s->type.resolved),
                     signatureOf(*s), scopePath(a, s->scope), doc};
}
