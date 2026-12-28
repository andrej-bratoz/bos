// The runner each test program is linked with.
//   ./fat                runs every test
//   ./fat rename         only those with "rename" in their name
// Exit code 0 if all passed.
#include "test.h"
#include <vector>

namespace {
    struct Test {
        const char*    name;
        test::Function function;
    };

    // A function, so it exists before the Registrars, which run in any order.
    std::vector<Test>& all_tests() {
        static std::vector<Test> tests;
        return tests;
    }

    int g_failures;                 // checks that failed in the current test
}

namespace test {
    Registrar::Registrar(const char* name, Function function) { all_tests().push_back({ name, function }); }

    void fail(const char* file, int line, const std::string& message) {
        if (g_failures++ == 0)
            printf("\n");
        printf("    %s:%d: %s\n", file, line, message.c_str());
    }
}

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0, failed = 0, skipped = 0;
    for (const Test& t : all_tests()) {
        if (filter && !strstr(t.name, filter))
            continue;
        printf("  %-60s", t.name);
        fflush(stdout);
        g_failures = 0;
        try {
            t.function();
        } catch (const test::Stop&) {
        } catch (const test::Skip& s) {
            if (!g_failures) {
                printf("skipped: %s\n", s.reason.c_str());
                skipped++;
                continue;
            }
        }
        run++;
        if (g_failures) {
            failed++;
            printf("  FAIL\n");
        } else {
            printf("ok\n");
        }
    }
    printf("  %d of %d passed", run - failed, run);
    if (skipped)
        printf(", %d skipped", skipped);
    printf("\n");
    return failed || run + skipped == 0 ? 1 : 0;
}
