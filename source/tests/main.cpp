#include "check.h"
#include <iostream>
int main(int argc, char** argv) {
    int total = 0, failed = 0;
    for (const auto& test : checks::all()) {
        if (argc > 1 && std::string(argv[1]) != test.name)
            continue;
        ++total;
        try {
            test.run();
            std::cout << "OK  " << test.name << '\n';
        } catch (const std::exception& e) {
            ++failed;
            std::cerr << "FAIL " << test.name << " " << e.what() << '\n';
        }
    }
    std::cout << total - failed << "/" << total << " passed\n";
    return failed || !total ? 1 : 0;
}
