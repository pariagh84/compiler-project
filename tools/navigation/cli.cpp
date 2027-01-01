#include "hover.hpp"
#include "navigation.hpp"
#include "rename.hpp"
#include <charconv>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
void printLocation(const Location& l) {
    std::cout << l.file << ':' << l.line << ':' << l.column << '\n';
}
std::size_t coordinate(const std::string& text) {
    std::size_t n = 0;
    const auto end = text.data() + text.size();
    auto parsed = std::from_chars(text.data(), end, n);
    if (parsed.ec != std::errc{} || parsed.ptr != end || !n)
        throw std::runtime_error("Expected a positive line and column");
    return n;
}
void execute(const std::string& file, const std::vector<std::string>& args, bool interactive) {
    const bool rename = !args.empty() && args[0] == "rename";
    if (args.size() != (rename ? 4u : 3u))
        throw std::runtime_error("Expected COMMAND LINE COLUMN [NEW_NAME]");
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open source");
    std::string text{std::istreambuf_iterator<char>(input), {}};
    input.close();
    Analysis a(std::move(text), file);
    auto at = semantics::positionInSource(a.source(), file, coordinate(args[1]), coordinate(args[2]));
    if (!at) throw std::runtime_error("Position outside source");
    if (rename) {
        auto plan = navigation::planRename(a, *at, args[3]);
        std::cout << plan.diff() << std::flush;
        if (!interactive) return; // One-shot mode is always a preview.
        std::cout << "Type apply to confirm, anything else to cancel: " << std::flush;
        std::string answer;
        if (std::getline(std::cin, answer) && answer == "apply") {
            plan.apply();
            std::cout << "Applied\n";
        } else std::cout << "Cancelled\n";
        return;
    }
    if (args[0] == "goto-def") {
        if (auto def = navigation::definitionAt(a, *at)) return printLocation(*def);
    } else if (args[0] == "find-refs") {
        if (auto refs = navigation::referencesAt(a, *at)) {
            for (const auto& r : *refs) {
                using semantics::Access;
                std::cout << (r.access == Access::Read ? "read " :
                              r.access == Access::Write ? "write " : "read/write ");
                printLocation(r.location);
            }
            if (refs->empty()) std::cout << "No references\n";
            return;
        }
    } else if (args[0] == "hover") {
        if (auto h = hoverAt(a, *at)) {
            std::cout << h->name << " (" << h->kind << ")\n"
                      << (h->signature.empty() ? h->type : h->signature)
                      << "\nScope: " << h->scope << "\nDeclared at: ";
            printLocation(h->location);
            if (!h->documentation.empty()) std::cout << h->documentation << '\n';
            return;
        }
    } else throw std::runtime_error("Unknown command");
    throw std::runtime_error("No bound identifier at this position");
}
} // namespace

int main(int argc, char** argv) {
    const char* help = "bminor-nav FILE [COMMAND LINE COLUMN [NEW_NAME]]\n"
        "Commands: goto-def, find-refs, hover, rename, help, quit\n"
        "Run with FILE alone to confirm edits interactively.\n";
    if (argc < 2 || std::string(argv[1]) == "--help") {
        std::cout << help;
        return argc < 2;
    }
    if (argc > 2) {
        try { execute(argv[1], {argv + 2, argv + argc}, false); }
        catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
        return 0;
    }
    std::cout << help;
    std::string line;
    while (std::cout << "> " && std::getline(std::cin, line)) {
        std::istringstream stream(line);
        std::vector<std::string> args;
        for (std::string arg; stream >> arg;) args.push_back(arg);
        if (args.empty()) continue;
        if (args[0] == "quit" || args[0] == "exit") break;
        if (args[0] == "help") { std::cout << help; continue; }
        try { execute(argv[1], args, true); }
        catch (const std::exception& e) { std::cerr << e.what() << '\n'; }
    }
}
