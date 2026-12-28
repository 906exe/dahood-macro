#include "test_framework.h"
#include "../src/config_io.h"
#include <filesystem>
#include <fstream>

static std::filesystem::path tempDir() {
    auto dir = std::filesystem::temp_directory_path() / "dahood_macro_tests";
    std::filesystem::create_directories(dir);
    return dir;
}

TEST(config_file_missing_returns_defaults) {
    auto path = tempDir() / "does_not_exist.ini";
    std::filesystem::remove(path);
    CHECK(dh::loadConfigFile(path) == dh::Config{});
}

TEST(config_file_round_trip_and_persistence) {
    auto path = tempDir() / "round_trip.ini";
    dh::Config cfg;
    cfg.triggerOnce = 'G';
    cfg.onceKey1 = '8';
    cfg.onceKey2 = '1';
    cfg.triggerHold = dh::kMouseX2;
    CHECK(dh::saveConfigFile(path, cfg));
    CHECK(std::filesystem::exists(path));
    CHECK(dh::loadConfigFile(path) == cfg);
    std::filesystem::remove(path);
}

TEST(config_file_reads_valid_text) {
    auto path = tempDir() / "valid.ini";
    {
        std::ofstream out(path, std::ios::binary);
        out << "trigger_once=71\nonce_key1=55\nonce_key2=52\ntrigger_hold=258\n";
    }
    const dh::Config cfg = dh::loadConfigFile(path);
    CHECK_EQ(cfg.triggerOnce, (dh::KeyId)'G');
    CHECK_EQ(cfg.onceKey1, (dh::KeyId)'7');
    CHECK_EQ(cfg.onceKey2, (dh::KeyId)'4');
    CHECK_EQ(cfg.triggerHold, dh::kMouseLeft);
    std::filesystem::remove(path);
}

TEST(config_file_corrupt_falls_back_to_defaults) {
    auto path = tempDir() / "corrupt.ini";
    {
        std::ofstream out(path, std::ios::binary);
        out << "bonjour\ntrigger_once=999\nonce_key1=\n";
    }
    CHECK(dh::loadConfigFile(path) == dh::Config{});
    std::filesystem::remove(path);
}
