// Catch2 v3 entry point, shared by every test executable (the amalgamated .cpp has no main).
#include <catch2/catch_amalgamated.hpp>

int main(int argc, char* argv[]) {
    return Catch::Session().run(argc, argv);
}
