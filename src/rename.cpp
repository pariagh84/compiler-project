#include "rename.hpp"
#include "navigation.hpp"
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace navigation {
namespace {
using namespace semantics;

void requireValid(const Analysis& a) {
    for (const auto& d : a.diagnostics())
        if (d.severity == Severity::Error)
            throw std::runtime_error("Unsafe rename: " + d.message);
}

bool ancestor(const Resolver& r, ScopeId outer, ScopeId inner) {
    while (r.scopes().at(inner).parent) {
        inner = *r.scopes().at(inner).parent;
        if (inner == outer) return true;
    }
    return false;
}

void checkName(const Analysis& a, const Symbol& s, const std::string& name) {
    Lexer lexer(name, a.file());
    auto tokens = lexer.scan();
    if (tokens.size() != 2 || tokens.front().kind != TokenKind::Identifier)
        throw std::runtime_error("Expected one non-reserved B-Minor identifier");
    if (name == s.name) throw std::runtime_error("Name is unchanged");
    // The program entry point is selected by name, outside the resolver's use sites.
    if (s.kind == SymbolKind::Function && !a.resolver().scopes().at(s.scope).parent &&
        (s.name == "main" || name == "main"))
        throw std::runtime_error("Rename would change the program entry point");
    for (const auto& other : a.resolver().symbols()) {
        if (other.name != name) continue;
        if (other.scope == s.scope) throw std::runtime_error("Conflict in the same scope");
        if ((ancestor(a.resolver(), other.scope, s.scope) &&
             other.visible_from <= s.definition_loc.offset) ||
            (ancestor(a.resolver(), s.scope, other.scope) &&
             s.visible_from <= other.definition_loc.offset))
            throw std::runtime_error("Rename would introduce shadowing");
    }
}

// With identifier-only edits, token indices and declaration order must be stable.
// Verify all bindings, including uses of other symbols that might be captured.
using Binding = std::pair<SymbolId, int>;
std::map<std::size_t, Binding> bindings(const Analysis& a) {
    std::map<std::size_t, Binding> index;
    for (const auto& s : a.resolver().symbols()) {
        for (auto* d : s.declarations) index[d->token.location.offset] = {s.id, -1};
        for (const auto& ref : s.references)
            index[ref.location.offset] = {s.id, static_cast<int>(ref.access)};
    }
    return index;
}

void verify(const Analysis& original, const std::string& source, SymbolId id,
            const std::string& name) {
    Analysis updated(source, original.file());
    requireValid(updated);
    const auto before = bindings(original), after = bindings(updated);
    if (original.tokens().size() != updated.tokens().size() || before.size() != after.size())
        throw std::runtime_error("Token or reference count changed");
    for (std::size_t i = 0; i < original.tokens().size(); ++i) {
        const auto& x = original.tokens()[i];
        const auto& y = updated.tokens()[i];
        auto old = before.find(x.location.offset);
        bool edited = old != before.end() && old->second.first == id;
        if (x.kind != y.kind || y.lexeme != (edited ? name : x.lexeme))
            throw std::runtime_error("Unexpected token change");
        if (x.kind == TokenKind::Identifier) {
            auto now = after.find(y.location.offset);
            if (old == before.end() || now == after.end() || old->second != now->second)
                throw std::runtime_error("Rename would change identifier binding");
        }
    }
}

std::vector<std::string_view> splitLines(std::string_view text) {
    std::vector<std::string_view> rows;
    while (!text.empty()) {
        auto end = text.find('\n');
        auto size = end == text.npos ? text.size() : end + 1;
        rows.push_back(text.substr(0, size));
        text.remove_prefix(size);
    }
    return rows;
}

// Identifiers cannot add or remove lines. Merge overlapping three-line contexts.
std::string unified(const std::string& file, const std::string& oldText,
                    const std::string& newText) {
    const auto x = splitLines(oldText), y = splitLines(newText);
    const auto base = std::filesystem::path(file).filename().string();
    if (base.find_first_of("\r\n\t") != std::string::npos)
        throw std::runtime_error("Unsupported diff filename");
    std::ostringstream out;
    out << "--- a/" << base << "\t\n+++ b/" << base << "\t\n";
    auto row = [&](char prefix, std::string_view line) {
        out << prefix << line;
        if (line.back() != '\n') out << "\n\\ No newline at end of file\n";
    };
    std::size_t i = 0;
    while (i < x.size()) {
        if (x[i] == y[i]) { ++i; continue; }
        const auto start = i > 3 ? i - 3 : 0;
        auto end = std::min(x.size(), i + 4);
        for (auto j = i + 1; j < x.size() && j <= end + 3; ++j)
            if (x[j] != y[j]) end = std::min(x.size(), j + 4);
        out << "@@ -" << start + 1 << ',' << end - start << " +" << start + 1
            << ',' << end - start << " @@\n";
        i = start;
        while (i < end) {
            if (x[i] == y[i]) { row(' ', x[i++]); continue; }
            auto from = i;
            while (i < end && x[i] != y[i]) row('-', x[i++]);
            while (from < i) row('+', y[from++]);
        }
    }
    return out.str();
}
} // namespace

RenamePlan planRename(const Analysis& a, const Location& at, const std::string& name) {
    const auto* s = symbolAt(a, at);
    if (!s) throw std::runtime_error("No bound identifier at this position");
    requireValid(a);
    checkName(a, *s, name);
    RenamePlan plan;
    plan.file = std::filesystem::absolute(a.file()).string();
    plan.before = a.source();
    std::vector<std::size_t> offsets;
    for (auto* decl : s->declarations) offsets.push_back(decl->token.location.offset);
    for (const auto& ref : s->references) offsets.push_back(ref.location.offset);
    std::sort(offsets.begin(), offsets.end());
    std::size_t copied = 0;
    for (auto offset : offsets) {
        if (offset < copied || plan.before.compare(offset, s->name.size(), s->name) != 0)
            throw std::runtime_error("Inconsistent source locations");
        plan.after.append(plan.before, copied, offset - copied);
        plan.after += name;
        copied = offset + s->name.size();
    }
    plan.after.append(plan.before, copied);
    verify(a, plan.after, s->id, name);
    plan.patch = unified(plan.file, plan.before, plan.after);
    return plan;
}
} // namespace navigation
