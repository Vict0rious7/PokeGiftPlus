// Runs every TEST in this executable, or those whose name contains argv[1].
#include "Harness.hpp"

#include <cstring>
#include <iostream>

namespace th {

namespace {
int g_failures = 0;
bool g_currentFailed = false;
}  // namespace

std::vector<Case>& registry()
{
    static std::vector<Case> r;
    return r;
}

void reportFailure(const char* file, int line, const std::string& what)
{
    ++g_failures;
    g_currentFailed = true;
    std::cout << "    FAIL " << file << ":" << line << ": " << what << std::endl;
}

}  // namespace th

int main(int argc, char** argv)
{
    int run = 0, failed = 0;
    for (const auto& c : th::registry()) {
        if (argc > 1 && std::strstr(c.name, argv[1]) == nullptr)
            continue;
        th::g_currentFailed = false;
        std::cout << "[ RUN  ] " << c.name << std::endl;
        c.fn();
        ++run;
        if (th::g_currentFailed)
            ++failed;
        std::cout << (th::g_currentFailed ? "[ FAIL ] " : "[  OK  ] ") << c.name << std::endl;
    }
    std::cout << run - failed << "/" << run << " tests passed" << std::endl;
    return failed == 0 && run > 0 ? 0 : 1;
}
