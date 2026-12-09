#include "kv_store.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

static void cleanup_files() {
    std::filesystem::remove("data.txt");
    std::filesystem::remove("data.txt.compact");
}

static void test_persistence_overwrites_deletes_and_special_chars() {
    cleanup_files();

    {
        KVStore db;
        db.put("name", "Harsh Hudda");
        db.put("bio", "Line 1\nLine 2\nLine 3");
        db.put("role", "intern");
        db.put("role", "SDE");
        db.put("temp key", "to delete");
        db.remove("temp key");

        assert(db.get("name") == "Harsh Hudda");
        assert(db.get("bio") == "Line 1\nLine 2\nLine 3");
        assert(db.get("role") == "SDE");
        assert(!db.get("temp key").has_value());
        assert(!db.get("missing").has_value());
    }

    // Reopen store to verify WAL recovery from disk
    {
        KVStore db;
        assert(db.get("name") == "Harsh Hudda");
        assert(db.get("bio") == "Line 1\nLine 2\nLine 3");
        assert(db.get("role") == "SDE");
        assert(!db.get("temp key").has_value());
    }

    cleanup_files();
    std::cout << "[PASS] test_persistence_overwrites_deletes_and_special_chars\n";
}

static void test_crash_recovery_truncated_put() {
    cleanup_files();

    {
        KVStore db;
        db.put("user", "alice");
        db.put("city", "gurugram");
    }

    // Simulate a crash mid-write: append an incomplete PUT record
    {
        std::ofstream corrupt("data.txt", std::ios::app | std::ios::binary);
        assert(corrupt.is_open());
        corrupt << "PUT 4 20\n";
        corrupt << "cras";       // 4-byte key
        corrupt << "partial_val"; // only 11 of 20 promised value bytes
        corrupt.flush();
    }

    // Store should ignore the truncated tail and recover all valid prior records
    {
        KVStore db;
        assert(db.get("user") == "alice");
        assert(db.get("city") == "gurugram");
        assert(!db.get("cras").has_value());
    }

    cleanup_files();
    std::cout << "[PASS] test_crash_recovery_truncated_put\n";
}

static void test_atomic_compaction() {
    cleanup_files();

    {
        KVStore db;
        for (int i = 0; i < 50; ++i) {
            db.put("counter", std::to_string(i));
        }
        db.put("keep_1", "hello world");
        db.put("keep_2", "multi\nline\nvalue");
        db.put("ephemeral", "to_be_deleted");
        db.remove("ephemeral");

        const auto size_before = std::filesystem::file_size("data.txt");
        db.compact();
        const auto size_after = std::filesystem::file_size("data.txt");

        assert(size_after < size_before);
        assert(!std::filesystem::exists("data.txt.compact"));
        assert(db.get("counter") == "49");
        assert(db.get("keep_1") == "hello world");
        assert(db.get("keep_2") == "multi\nline\nvalue");
        assert(!db.get("ephemeral").has_value());
    }

    // Verify compacted data file recovers cleanly on restart
    {
        KVStore db;
        assert(db.get("counter") == "49");
        assert(db.get("keep_1") == "hello world");
        assert(db.get("keep_2") == "multi\nline\nvalue");
        assert(!db.get("ephemeral").has_value());
    }

    cleanup_files();
    std::cout << "[PASS] test_atomic_compaction\n";
}

int main() {
    cleanup_files();

    test_persistence_overwrites_deletes_and_special_chars();
    test_crash_recovery_truncated_put();
    test_atomic_compaction();

    cleanup_files();
    std::cout << "All tests passed!\n";
    return 0;
}
