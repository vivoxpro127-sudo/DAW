#include "Check.h"

int failures = 0;
std::vector<Test>& tests() { static std::vector<Test> t; return t; }
std::string readText(const std::filesystem::path& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
double toDb(double r) { return 20 * std::log10(r + 1e-30); }

// With a word, only tests whose name contains it are run.
int main(int count, char** words) {
    int ran = 0;
    for (auto& t : tests()) {
        if (count > 1 && std::string(t.name).find(words[1]) == std::string::npos) continue;
        const int before = failures; const auto start = std::chrono::steady_clock::now();
        std::printf("%s\n", t.name); std::fflush(stdout);
        try { t.run(); } catch (const std::exception& e) { failures++; std::printf("    FAILED with an error: %s\n", e.what()); }
        std::printf("    %s (%.1f s)\n", failures == before ? "ok" : "NOT OK", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()); ran++;
    }
    std::printf("\n%d tests run, %d checks failed\n", ran, failures);
    return failures ? 1 : ran ? 0 : 2;
}
