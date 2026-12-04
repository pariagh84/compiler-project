#pragma once

#include "token.hpp"
#include <ostream>
#include <optional>

enum class Severity { Error, Warning, Info };

struct Diagnostic {
    Location location;
    std::string stage;
    std::string message;
    Severity severity = Severity::Error;
    std::optional<std::size_t> length = std::nullopt;
    bool has_location = true;
};

inline std::ostream& operator<<(std::ostream& out, const Diagnostic& error) {
    if (!error.has_location) return out << "<unknown>: " << error.stage << ": " << error.message;
    return out << error.location.file << ':' << error.location.line << ':'
               << error.location.column << ": " << error.stage << ": " << error.message;
}
