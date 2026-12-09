#pragma once

#include <cassert>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>

class KVStore {
    struct ValueLoc {
        std::streamoff offset;
        std::size_t size;
    };

    std::unordered_map<std::string, ValueLoc> keydir;
    std::ofstream log_file;

    void recover() {
        std::filesystem::remove("data.txt.compact");
        std::ifstream file("data.txt", std::ios::binary);

        if (!file) {
            return;
        }

        std::string line;
        while (std::getline(file, line)) {
            std::stringstream ss(line);
            std::string op;
            ss >> op;

            if (op == "PUT") {
                std::size_t key_len, val_len;
                if (!(ss >> key_len >> val_len)) break;

                std::string key(key_len, '\0');
                file.read(key.data(), static_cast<std::streamsize>(key_len));

                if (file.gcount() != static_cast<std::streamsize>(key_len)) break;

                std::streamoff offset = file.tellg();

                file.ignore(static_cast<std::streamsize>(val_len));

                if (file.gcount() != static_cast<std::streamsize>(val_len)) break;

                file.ignore(1);

                keydir[key] = {offset, val_len};

            } else if (op == "DEL") {
                std::size_t key_len;

                if (!(ss >> key_len)) break;

                std::string key(key_len, '\0');
                file.read(key.data(), static_cast<std::streamsize>(key_len));

                if (file.gcount() != static_cast<std::streamsize>(key_len)) break;

                file.ignore(1);

                keydir.erase(key);
            }
        }
    }

public:
    KVStore() {
        recover();
        log_file.open("data.txt", std::ios::app | std::ios::binary);
        log_file.seekp(0, std::ios::end);
    }

    void put(const std::string& key, const std::string& val) {
        log_file << "PUT " << key.size() << ' ' << val.size() << "\n";

        log_file.write(key.data(), static_cast<std::streamsize>(key.size()));

        std::streamoff offset = log_file.tellp();

        log_file.write(val.data(), static_cast<std::streamsize>(val.size()));

        log_file << "\n";

        log_file.flush();

        if (log_file) {
            keydir[key] = {offset, val.size()};
        }
    }

    void remove(const std::string& key) {
        log_file << "DEL " << key.size() << "\n";

        log_file.write(key.data(), static_cast<std::streamsize>(key.size()));

        log_file << "\n";

        log_file.flush();

        if (log_file) {
            keydir.erase(key);
        }
    }

    std::optional<std::string> get(std::string key) {
        auto it = keydir.find(key);
        if (it == keydir.end()) {
            return std::nullopt;
        }

        auto loc = it->second;

        std::ifstream read_file("data.txt", std::ios::binary);

        read_file.seekg(loc.offset);

        std::string val(loc.size, '\0');
        read_file.read(val.data(), static_cast<std::streamsize>(loc.size));

        if (read_file.gcount() != static_cast<std::streamsize>(loc.size)) return std::nullopt;

        return val;
    }

    void compact() {
        std::ofstream temp_file("data.txt.compact", std::ios::binary);
        if (!temp_file) {
            return;
        }

        std::unordered_map<std::string, ValueLoc> new_keydir;

        for (const auto& [key, loc] : keydir) {
            auto res = get(key);

            if (!res) continue;

            auto val = *res;

            temp_file << "PUT " << key.size() << " " << val.size() << "\n";

            temp_file.write(key.data(), static_cast<std::streamsize>(key.size()));

            std::streamoff offset = temp_file.tellp();

            temp_file.write(val.data(), static_cast<std::streamsize>(val.size()));

            temp_file << "\n";

            new_keydir[key] = {offset, val.size()};
        }

        temp_file.flush();
        temp_file.close();
        if (!temp_file) {
            return;
        }

        log_file.close();

        std::filesystem::rename("data.txt.compact", "data.txt");
        keydir = std::move(new_keydir);
        log_file.open("data.txt", std::ios::app | std::ios::binary);
        log_file.seekp(0, std::ios::end);
    }
};
