#include "hover.hpp"
#include "navigation.hpp"
#include "rename.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
using namespace navigation;
namespace fs = std::filesystem;
int count = 0;
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
    ++count;
}
template<class F> void reject(F action, const char* message) {
    try { action(); }
    catch (const std::runtime_error&) { ++count; return; }
    throw std::runtime_error(message);
}
Location at(const Analysis& a, const std::string& needle, std::size_t skip = 0) {
    auto index = a.source().find(needle);
    if (index == std::string::npos) throw std::logic_error("bad fixture: " + needle);
    return {a.file(), index + skip, 1, 1};
}

void symbols() {
    Analysis a("/// outer\nx: integer = 9;\n"
               "f: function void(p: integer) = {\n"
               "    { x: integer; x = p; x++; print x; }\n"
               "    print x, \"x\"; // x\n}", "sample.bminor");
    auto inner = at(a,"x++"), outer = at(a,"x,");
    auto d = definitionAt(a,inner);
    check(d && d->line == 4 && d->column == 7 && d->file == a.file(), "inner definition");
    check(definitionAt(a,outer).value().line == 2, "outer definition");
    check(hoverAt(a,inner).value().scope.find("block") != std::string::npos, "block");
    check(hoverAt(a,outer).value().documentation == "outer", "line documentation");
    check(hoverAt(a,inner).value().documentation.empty(), "independent documentation");
    check(hoverAt(a,at(a,"p;")).value().scope.find("function f") != std::string::npos, "parameter scope");
    auto uses = referencesAt(a,at(a,"x: integer;")).value();
    using semantics::Access;
    check(uses.size() == 3 && uses[0].access == Access::Write &&
          uses[1].access == Access::ReadWrite && uses[2].access == Access::Read, "access modes");
    check(referencesAt(a,outer).value().size() == 1, "shadow excluded");
    check(!definitionAt(a,at(a,"\"x\"",1)) && !hoverAt(a,at(a,"// x",3)), "non-code");
    check(!definitionAt(a,{"other",inner.offset}) && !definitionAt(a,at(a,"x++",1)), "file and boundary");
    auto plan = planRename(a,inner,"counter");
    check(plan.result().find("counter: integer; counter = p; counter++; print counter;") != std::string::npos,
          "all edits on one line");
    check(plan.result().find("print x, \"x\"; // x") != std::string::npos, "unrelated text");
    check(plan.diff().find("@@ -") != std::string::npos && plan.diff().find("No newline") != std::string::npos,
          "unified diff without final newline");
    check(planRename(a,at(a,"x: integer;"),"counter").result() == plan.result(), "declaration or use");
    for (const auto& name : {"x","p","print","false","1name","a b","x;","x ",""})
        reject([&]{ planRename(a,inner,name); }, "bad name or shadow");
    reject([&]{ planRename(a,outer,"p"); }, "inner capture");
    reject([&]{ planRename(a,outer,"f"); }, "same scope");
    reject([&]{ planRename(a,inner,std::string(257,'z')); }, "identifier length");
    Analysis other("f: function void() = { {a: integer;} {b: integer;} }","s.bminor");
    check(planRename(other,at(other,"a:"),"b").result().find("{b: integer;} {b: integer;}") != std::string::npos,
          "sibling scopes are independent");
    Analysis broken("x: integer; bad: integer = ;","s.bminor");
    reject([&]{ planRename(broken,at(broken,"x:"),"y"); }, "incomplete source");
}

void functions() {
    Analysis a("/** Compute\n * a value.\n */\ncalc: function integer(n: integer);\n"
               "calc: function integer(n: integer) = { if(n == 0) return 1; return calc(n-1); }\n"
               "main: function integer() = { return calc(3); }\n","s.bminor");
    reject([&]{ planRename(a, at(a, "main:"), "start"); }, "preserve entry point");
    Analysis library("helper: function void() = { value: integer = 1; print value; }", "lib.bminor");
    reject([&]{ planRename(library, at(library, "helper:"), "main"); }, "avoid new entry point");
    check(planRename(library, at(library, "value:"), "main").result().find("print main;") !=
          std::string::npos, "ordinary local name is not an entry point");
    auto pos = at(a,"calc(3)",3);
    check(definitionAt(a,pos).value().line == 5, "prefer body");
    check(referencesAt(a,pos).value().size() == 2, "recursive and external call");
    auto h = hoverAt(a,pos).value();
    check(h.scope == "global" && h.signature == "calc(integer) -> integer", "signature");
    check(h.documentation == "Compute\na value.", "prototype docs");
    auto edit = planRename(a,pos,"compute");
    check(edit.result().find("calc") == std::string::npos, "both declarations and calls");
    Analysis param("g: function void(/** input */ p: integer) = { print p; }","param.bminor");
    check(hoverAt(param,at(param,"p;")).value().documentation == "input", "parameter documentation");
    Analysis b("ext: function void(); // unrelated\nunused: integer;\n","t.bminor");
    check(definitionAt(b,at(b,"ext")).value().column == 1, "prototype fallback");
    check(hoverAt(b,at(b,"unused")).value().documentation.empty(), "trailing comment");
    check(referencesAt(b,at(b,"unused")).value().empty(), "no uses");
}

void disk() {
    const auto dir = fs::temp_directory_path() / ("nav-test-" + std::to_string(std::random_device{}()));
    check(fs::create_directory(dir), "private test directory");
    const auto path = dir / "test file.bminor";
    const std::string source = "x: integer = 3;\r\nf: function integer() = { return x; }";
    auto write = [&](const std::string& data){ std::ofstream(path,std::ios::binary) << data; };
    auto read = [&]{
        std::ifstream f(path,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f),{});
    };
    write(source);
    Analysis a(source,path.string());
    auto plan = planRename(a,at(a,"x:"),"value");
    check(read() == source, "preview only");
    std::string changed = source;
    changed[changed.find('3')] = '4';
    write(changed);
    reject([&]{ plan.apply(); }, "same-size external change");
    check(read() == changed, "preserve external change");
    write(source);
#ifndef _WIN32
    fs::permissions(path,fs::perms::owner_read);
    reject([&]{ plan.apply(); }, "read-only source");
    check(read() == source, "preserve read-only file");
    fs::permissions(path,fs::perms::owner_read | fs::perms::owner_write);
    auto link = dir / "alias";
    fs::create_symlink(path,link);
    Analysis linked(source,link.string());
    reject([&]{ planRename(linked,at(linked,"x:"),"y").apply(); }, "symbolic link");
    check(fs::is_symlink(link) && read() == source, "preserve link and target");
    fs::remove(link);
#endif
    plan.apply();
    check(read() == "value: integer = 3;\r\nf: function integer() = { return value; }", "atomic CRLF");
    reject([&]{ plan.apply(); }, "stale replay");
    fs::remove(path);
    check(fs::remove(dir), "no staging files left");
}
} // namespace

int main() {
    try {
        symbols(); functions(); disk();
        std::cout << count << " navigation checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
