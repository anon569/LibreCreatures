// The path check of File > Import and File > Export (PromptForExpFilePath
// @ 0x00417d70): a path of 256 characters or more is refused; otherwise the
// spaces just before the last '.' (with no '.', at the end) are dropped.

#include "application/application.hpp"

#include <cassert>
#include <cstdio>
#include <string>

namespace app = creatures1::application;

namespace {

std::string accepted(const std::string& chosen) {
    std::string path = "unchanged";
    const bool ok = app::accept_exp_file_path(chosen, path);
    assert(ok);
    return path;
}

void test_spaces_before_the_extension() {
    assert(accepted("C:\\Creatures\\Alice.exp") == "C:\\Creatures\\Alice.exp");
    assert(accepted("C:\\Creatures\\Alice .exp") == "C:\\Creatures\\Alice.exp");
    assert(accepted("C:\\Creatures\\Alice   .exp") == "C:\\Creatures\\Alice.exp");
    // Only the spaces next to the last '.' go; others stay.
    assert(accepted("C:\\My Creatures\\ Alice B .exp") == "C:\\My Creatures\\ Alice B.exp");
    assert(accepted("C:\\Creatures\\Alice. exp") == "C:\\Creatures\\Alice. exp");
    assert(accepted("C:\\Creatures\\a .b .exp") == "C:\\Creatures\\a .b.exp");
    assert(accepted("C:\\Creatures\\   .exp") == "C:\\Creatures\\.exp");
    // Tabs are not spaces.
    assert(accepted("C:\\Creatures\\Alice\t.exp") == "C:\\Creatures\\Alice\t.exp");
}

void test_no_extension() {
    // With no '.', the spaces at the end go.
    assert(accepted("C:\\Creatures\\Alice  ") == "C:\\Creatures\\Alice");
    assert(accepted("C:\\Creatures\\Alice") == "C:\\Creatures\\Alice");
    assert(accepted("") == "");
    // The last '.' may be in a folder name; the spaces before it go.
    assert(accepted("C:\\Old .Creatures\\Alice  ") == "C:\\Old.Creatures\\Alice  ");
}

void test_length_limit() {
    const std::string folder = "C:\\";
    std::string longest = folder + std::string(255 - folder.size() - 4, 'a') + ".exp";
    assert(longest.size() == 255);
    assert(accepted(longest) == longest);

    std::string too_long = longest;
    too_long.insert(folder.size(), "a");
    assert(too_long.size() == 256);
    std::string path = "unchanged";
    assert(!app::accept_exp_file_path(too_long, path));
    assert(path == "unchanged");

    // The limit is on the path as chosen, before the spaces go.
    std::string spaced = longest;
    spaced.insert(spaced.size() - 4, " ");
    assert(spaced.size() == 256);
    assert(!app::accept_exp_file_path(spaced, path));
}

}  // namespace

int main() {
    test_spaces_before_the_extension();
    test_no_extension();
    test_length_limit();
    std::puts("c1_exp_file_path_test: ok");
    return 0;
}
