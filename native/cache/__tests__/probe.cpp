#include "../card.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>

using namespace anatomia::cache;

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    const auto card = read_card({"state-machine",{argv[2]},argv[1]},[](std::string_view key)->CardBytes {
        // Disposable, private, quiescent fixture directory only.
        const auto path = std::string(key)+".json";
        std::error_code error;
        if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path,error)))
            return std::unexpected(CardError::miss);
        std::ifstream file(path,std::ios::binary);
        if (!file) return std::unexpected(CardError::miss);
        std::string bytes(65537,'\0');
        file.read(bytes.data(),bytes.size());
        if (file.bad()) return std::unexpected(CardError::miss);
        bytes.resize(file.gcount());
        return bytes;
    });
    if (!card) return card.error()==CardError::miss ? 1 : 2;
    std::cout << *card << '\n';
}
