// common/compat and common/fix_catalog: every row of the catalog can be
// switched.
//
// C1_NATIVE_ROWS is read once, when the first row is looked up, so it is set
// before anything else: all rows native but the last one.
#include "common/compat.hpp"
#include "common/fix_catalog.hpp"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace common = creatures1::common;

namespace {

void check(bool ok, const char* what, int row) {
    if (!ok) {
        std::printf("FAILED: %s (row %d)\n", what, row);
        std::exit(1);
    }
}

} // namespace

int main() {
    const int last = common::kFixCatalog[common::kFixCatalogSize - 1].row;
    const std::string setting = "all,-" + std::to_string(last);
    setenv("C1_NATIVE_ROWS", setting.c_str(), 1);

    int previous = 0;
    for (std::size_t i = 0; i < common::kFixCatalogSize; ++i) {
        const int row = common::kFixCatalog[i].row;
        check(row > previous, "the catalog is sorted and has a row once", row);
        check(row < common::kRowLimit, "the row has a place in the table", row);
        check(common::compat_fixed(row) == (row == last),
              "C1_NATIVE_ROWS switches it", row);
        previous = row;
    }
#if defined(LC_COMPAT_RUNTIME)
    check(common::compat_summary() == setting, "and the log names it", last);
    for (std::size_t i = 0; i < common::kFixCatalogSize; ++i) {
        const int row = common::kFixCatalog[i].row;
        common::set_compat_fixed(row, true);
        check(common::compat_fixed(row), "switched on while running", row);
        common::set_compat_fixed(row, false);
        check(!common::compat_fixed(row), "and off", row);
    }
#endif
    std::printf("%zu rows, PASS\n", common::kFixCatalogSize);
}
