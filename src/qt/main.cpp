// Copyright (c) 2018-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <qt/bitcoin.h>

#include <clientversion.h>
#include <compat/compat.h>
#include <util/translation.h>

#include <QCoreApplication>
#include <QSettings>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

/** Translate string to current locale using Qt. */
extern const TranslateFn G_TRANSLATION_FUN = [](const char* psz) {
    return QCoreApplication::translate("bitcoin-core", psz).toStdString();
};

const std::function<std::string()> G_TEST_GET_FULL_NAME{};

#if defined(FACTOR_VALIDATION_RUNTIME)
static bool CheckGuiValidationPaths(int argc, char* argv[])
{
    const char* root_text{std::getenv("FACTOR_VALIDATION_ROOT")};
    if (!root_text || !*root_text) return false;

    std::error_code error;
    const std::filesystem::path root{std::filesystem::weakly_canonical(root_text, error)};
    if (error || !std::filesystem::is_directory(root, error) || error) return false;

    std::optional<std::filesystem::path> datadir;
    constexpr std::array<std::string_view, 8> path_overrides{
        "-blocksdir=", "-walletdir=", "-debuglogfile=", "-pid=",
        "-rpccookiefile=", "-settings=", "-conf=", "-wallet="};
    for (int i = 1; i < argc; ++i) {
        const std::string_view raw{argv[i]};
        const std::string_view arg{raw.starts_with("--") ? raw.substr(1) : raw};
        if (arg.starts_with("-datadir=")) {
            if (datadir) return false;
            datadir = std::filesystem::path{arg.substr(9)};
        }
        for (const auto option : path_overrides) {
            if (arg.starts_with(option)) return false;
        }
        if (arg == "-choosedatadir" ||
            (arg.starts_with("-choosedatadir=") && arg != "-choosedatadir=0")) return false;
    }
    if (!datadir || !datadir->is_absolute()) return false;
    const std::filesystem::path selected{std::filesystem::weakly_canonical(*datadir, error)};
    if (error) return false;
    auto part{selected.begin()};
    for (const auto& root_part : root) {
        if (part == selected.end() || *part != root_part) return false;
        ++part;
    }
    if (part == selected.end()) return false;

    const auto settings_dir{root / "gui-settings"};
    std::filesystem::create_directories(settings_dir, error);
    if (error) return false;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    const QString settings_path{QString::fromStdString(settings_dir.string())};
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings_path);
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, settings_path);
    return true;
}
#endif

MAIN_FUNCTION
{
#if defined(FACTOR_VALIDATION_RUNTIME)
    if (!CheckGuiValidationPaths(argc, argv)) {
        std::cerr << "factorn-qt-validation requires FACTOR_VALIDATION_ROOT and an absolute "
                     "-datadir inside that root, without external path overrides.\n";
        return EXIT_FAILURE;
    }
#else
    // Keep the GUI away from real wallet and chain data until release
    // validation is approved. Qt unit tests use their own entry point.
    constexpr bool FACTOR_RELEASE_APPROVED{false};
    if (!FACTOR_RELEASE_APPROVED) {
        const std::string_view command{argc == 2 ? argv[1] : ""};
        if (command == "-version" || command == "--version" ||
            command == "-help" || command == "--help" ||
            command == "-h" || command == "-?") {
            std::cout << "FACTOR v32.1 pre-release validation build (" << FormatFullVersion()
                      << "). GUI startup is disabled.\n";
            return EXIT_SUCCESS;
        }
        std::cerr << "FACTOR v32.1 release validation is incomplete; GUI startup is disabled.\n";
        return EXIT_FAILURE;
    }
#endif
    return GuiMain(argc, argv);
}
