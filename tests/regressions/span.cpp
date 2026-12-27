#include <span>
int main(int argc, char** argv) {
    std::span<const char* const> args(argv, argc);
    return args.size() != static_cast<unsigned>(argc);
}
