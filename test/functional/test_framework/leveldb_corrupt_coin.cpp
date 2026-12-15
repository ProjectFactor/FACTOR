// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

// Test-only helper for feature_utxo_abort_on_error.py. It replaces one
// chainstate coin with a single byte while the node is stopped.

#include <leveldb/db.h>

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>

namespace fs = std::filesystem;

static bool IsDescendant(const fs::path& path, const fs::path& root)
{
    const fs::path relative = path.lexically_relative(root);
    return !relative.empty() && relative != "." && *relative.begin() != "..";
}

static int HexDigit(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

int main(int argc, char* argv[])
{
    if (argc != 4) return 2;
    const fs::path test_root = fs::weakly_canonical(argv[1]);
    const fs::path chainstate = fs::weakly_canonical(argv[2]);
    if (!fs::is_directory(test_root) || !fs::is_directory(chainstate) ||
        chainstate.filename() != "chainstate" || !IsDescendant(chainstate, test_root)) {
        return 2;
    }
    if (const char* validation_root = std::getenv("FACTOR_VALIDATION_ROOT")) {
        if (!IsDescendant(test_root, fs::weakly_canonical(validation_root))) return 2;
    }

    const std::string hex_key{argv[3]};
    if (hex_key.size() != 68) return 2;
    std::string key;
    key.reserve(34);
    for (size_t i = 0; i < hex_key.size(); i += 2) {
        const int high = HexDigit(hex_key[i]);
        const int low = HexDigit(hex_key[i + 1]);
        if (high < 0 || low < 0) return 2;
        key.push_back(static_cast<char>((high << 4) | low));
    }
    if (key.front() != 'C' || key.back() != '\0') return 2;

    leveldb::Options options;
    options.create_if_missing = false;
    options.compression = leveldb::kNoCompression;
    leveldb::DB* raw_db = nullptr;
    leveldb::Status status = leveldb::DB::Open(options, chainstate.string(), &raw_db);
    if (!status.ok()) {
        std::cerr << status.ToString() << '\n';
        return 1;
    }
    const std::unique_ptr<leveldb::DB> db{raw_db};
    std::string existing_value;
    status = db->Get(leveldb::ReadOptions{}, key, &existing_value);
    if (!status.ok()) {
        std::cerr << status.ToString() << '\n';
        return 1;
    }
    status = db->Put(leveldb::WriteOptions{}, key, std::string(1, '\0'));
    if (!status.ok()) {
        std::cerr << status.ToString() << '\n';
        return 1;
    }
    return 0;
}
