#pragma once

#include "analysis.hpp"
#include <algorithm>
#include <optional>

namespace navigation {

// The resolver already separates homonyms and records each use with its access.
inline const semantics::Symbol* symbolAt(const Analysis& a, const Location& cursor) {
    if (cursor.file != a.file() || cursor.offset >= a.source().size()) return nullptr;
    for (const auto& s : a.resolver().symbols()) {
        auto matches = [&](const Location& start) {
            return start.file == cursor.file && cursor.offset >= start.offset &&
                   cursor.offset - start.offset < s.name.size();
        };
        for (const auto* decl : s.declarations)
            if (matches(decl->token.location)) return &s;
        for (const auto& ref : s.references)
            if (matches(ref.location)) return &s;
    }
    return nullptr;
}

inline const Node& definition(const semantics::Symbol& symbol) {
    for (const auto& decl : symbol.signatures)
        if (decl.has_body) return *decl.node;
    return *symbol.declarations.front();
}

inline std::optional<Location> definitionAt(const Analysis& a, const Location& at) {
    if (const auto* s = symbolAt(a, at)) return definition(*s).token.location;
    return std::nullopt;
}

struct Usage {
    Location location;
    semantics::Access access;
};

inline std::optional<std::vector<Usage>> referencesAt(const Analysis& a, const Location& at) {
    const auto* s = symbolAt(a, at);
    if (!s) return std::nullopt;
    std::vector<Usage> uses;
    for (const auto& r : s->references) uses.push_back({r.location, r.access});
    std::sort(uses.begin(), uses.end(), [](const Usage& x, const Usage& y) {
        return x.location.offset < y.location.offset;
    });
    return uses;
}

} // namespace navigation
