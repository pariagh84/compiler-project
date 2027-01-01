#pragma once
#include "analysis.hpp"

namespace navigation {

// A preview owns its snapshot. It remains valid after Analysis is destroyed.
class RenamePlan {
public:
    const std::string& diff() const { return patch; }
    const std::string& result() const { return after; }
    void apply() const;
private:
    RenamePlan() = default;
    std::string file, before, after, patch;
    friend RenamePlan planRename(const Analysis&, const Location&, const std::string&);
};

// Throws std::runtime_error before changing the file if the edit is unsafe.
RenamePlan planRename(const Analysis&, const Location&, const std::string& newName);

} // namespace navigation
