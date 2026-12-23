// Evaluates launcher calculator queries with SoulverCore (the engine behind Raycast's calculator) in its own process,
// so its Swift runtime, Foundation and ICU (~46 MB) are only in memory while the launcher is in use. The shell starts
// it on demand and closes stdin when idle.
//
// Protocol: argv[1] is the SoulverCore resources dir. Each stdin line is an expression, answered by one stdout line
// holding SoulverCore's JSON ({ "value": ..., "type": ... }). Exits on stdin EOF, or with 1 if SoulverCore can't load.

#include <dlfcn.h>

#include <cstdlib>
#include <iostream>
#include <string>

// NOLINTNEXTLINE(misc-const-correctness): standard signature
int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: caelestia-soulver <resources dir>\n";
        return 2;
    }

    void* lib = dlopen("libSoulverWrapper.so", RTLD_LAZY);
    if (!lib) {
        std::cerr << "caelestia-soulver: unable to load libSoulverWrapper.so: " << dlerror() << '\n';
        return 1;
    }

    // SoulverCore asserts it is on the main dispatch queue, so everything stays on this thread
    const auto init = reinterpret_cast<bool (*)(const char*)>(dlsym(lib, "soulver_initialize"));
    const auto evaluate = reinterpret_cast<char* (*)(const char*)>(dlsym(lib, "soulver_evaluate"));
    if (!init || !evaluate || !init(argv[1])) {
        std::cerr << "caelestia-soulver: unable to initialise SoulverCore\n";
        return 1;
    }

    std::free(evaluate("1+1")); // The first evaluation is slow, so get it out of the way before the first query

    std::string line;
    while (std::getline(std::cin, line)) {
        char* answer = evaluate(line.c_str());
        std::string json = answer ? answer : "{}";
        std::free(answer);
        for (char& c : json)
            if (c == '\n' || c == '\r')
                c = ' ';
        std::cout << json << '\n' << std::flush; // The shell waits for each reply
    }
    return 0;
}
