// Copyright (c) 2016-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <bitcoin-build-config.h> // IWYU pragma: keep

#include <chainparams.h>
#include <chainparamsbase.h>
#include <clientversion.h>
#include <common/args.h>
#include <common/license_info.h>
#include <common/system.h>
#include <compat/compat.h>
#include <crypto/sha256.h>
#include <interfaces/init.h>
#include <key.h>
#include <logging.h>
#include <pubkey.h>
#include <tinyformat.h>
#include <util/exception.h>
#include <util/translation.h>
#include <wallet/wallettool.h>

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>

using util::Join;

const TranslateFn G_TRANSLATION_FUN{nullptr};

static void SetupWalletToolArgs(ArgsManager& argsman)
{
    SetupHelpOptions(argsman);
    SetupChainParamsBaseOptions(argsman);

    argsman.AddArg("-version", "Print version and exit", ArgsManager::ALLOW_ANY, OptionsCategory::OPTIONS);
    argsman.AddArg("-datadir=<dir>", "Specify data directory", ArgsManager::ALLOW_ANY | ArgsManager::DISALLOW_NEGATION, OptionsCategory::OPTIONS);
    argsman.AddArg("-wallet=<wallet-name>", "Specify wallet name", ArgsManager::ALLOW_ANY | ArgsManager::NETWORK_ONLY, OptionsCategory::OPTIONS);
    argsman.AddArg("-dumpfile=<file name>", "When used with 'dump', writes out the records to this file. When used with 'createfromdump', loads the records into a new wallet.", ArgsManager::ALLOW_ANY | ArgsManager::DISALLOW_NEGATION, OptionsCategory::COMMAND_OPTIONS);
    argsman.AddArg("-debug=<category>", "Output debugging information (default: 0).", ArgsManager::ALLOW_ANY, OptionsCategory::DEBUG_TEST);
    argsman.AddArg("-printtoconsole", "Send trace/debug info to console (default: 1 when no -debug is true, 0 otherwise).", ArgsManager::ALLOW_ANY, OptionsCategory::DEBUG_TEST);

    argsman.AddCommand("info", "Get wallet info");
    argsman.AddCommand("create", "Create a new descriptor wallet file");
    argsman.AddCommand("dump", "Print out all of the wallet key-value records", {"-dumpfile"});
    argsman.AddCommand("createfromdump", "Create new wallet file from dumped records", {"-dumpfile"});
}

static std::optional<int> WalletAppInit(ArgsManager& args, int argc, char* argv[])
{
    SetupWalletToolArgs(args);
    std::string error_message;
    if (!args.ParseParameters(argc, argv, error_message)) {
        tfm::format(std::cerr, "Error parsing command line arguments: %s\n", error_message);
        return EXIT_FAILURE;
    }
    const bool missing_args{argc < 2};
    if (missing_args || HelpRequested(args) || args.GetBoolArg("-version", false)) {
        std::string strUsage = strprintf("%s factorn-wallet utility version", CLIENT_NAME) + " " + FormatFullVersion() + "\n";

        if (args.GetBoolArg("-version", false)) {
            strUsage += FormatParagraph(LicenseInfo());
        } else {
            strUsage += "\n"
                "factorn-wallet is an offline tool for creating and interacting with " CLIENT_NAME " wallet files.\n\n"
                "By default factorn-wallet acts on wallets in the mainnet wallet directory under the data directory.\n\n"
                "To change the target wallet, use the -datadir, -wallet and (test)chain selection arguments.\n"
                "\n"
                "Usage: factorn-wallet [options] <command>\n"
                "\n";
            strUsage += "\n" + args.GetHelpMessage();
        }
        tfm::format(std::cout, "%s", strUsage);
        if (missing_args) {
            tfm::format(std::cerr, "Error: too few parameters\n");
            return EXIT_FAILURE;
        }
        return EXIT_SUCCESS;
    }

    // check for printtoconsole, allow -debug
    LogInstance().m_print_to_console = args.GetBoolArg("-printtoconsole", args.GetBoolArg("-debug", false));

    if (!CheckDataDirOption(args)) {
        tfm::format(std::cerr, "Error: Specified data directory \"%s\" does not exist.\n", args.GetArg("-datadir", ""));
        return EXIT_FAILURE;
    }
    // Check for chain settings (Params() calls are only valid after this clause)
    SelectParams(args.GetChainType());

    return std::nullopt;
}

MAIN_FUNCTION
{
#if defined(FACTOR_WALLET_VALIDATION)
    const char* root_text{std::getenv("FACTOR_VALIDATION_ROOT")};
    std::optional<std::filesystem::path> datadir;
    std::optional<std::filesystem::path> dumpfile;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        const std::string_view normalized{arg.starts_with("--") ? arg.substr(1) : arg};
        if (normalized.starts_with("-datadir=")) {
            if (datadir) {
                tfm::format(std::cerr, "factorn-wallet-validation: duplicate -datadir options are not allowed.\n");
                return EXIT_FAILURE;
            }
            datadir = std::filesystem::path{normalized.substr(9)};
        }
        if (normalized.starts_with("-dumpfile=")) dumpfile = std::filesystem::path{normalized.substr(10)};
        if (normalized.starts_with("-wallet=")) {
            const std::filesystem::path name{normalized.substr(8)};
            if (name.is_absolute()) {
                tfm::format(std::cerr, "factorn-wallet-validation: absolute wallet names are not allowed.\n");
                return EXIT_FAILURE;
            }
            for (const auto& part : name) {
                if (part == "..") {
                    tfm::format(std::cerr, "factorn-wallet-validation: parent components in wallet names are not allowed.\n");
                    return EXIT_FAILURE;
                }
            }
        }
    }
    std::error_code path_error;
    if (!root_text || !*root_text || !datadir || !datadir->is_absolute() || (dumpfile && !dumpfile->is_absolute())) {
        tfm::format(std::cerr, "factorn-wallet-validation requires FACTOR_VALIDATION_ROOT and absolute paths inside it.\n");
        return EXIT_FAILURE;
    }
    const std::filesystem::path root{std::filesystem::weakly_canonical(root_text, path_error)};
    if (path_error || !std::filesystem::is_directory(root)) {
        tfm::format(std::cerr, "factorn-wallet-validation: invalid isolated data root.\n");
        return EXIT_FAILURE;
    }
    const auto inside_root = [&](const std::filesystem::path& candidate) {
        const std::filesystem::path resolved{std::filesystem::weakly_canonical(candidate, path_error)};
        if (path_error) return false;
        auto part{resolved.begin()};
        for (const auto& root_part : root) {
            if (part == resolved.end() || *part != root_part) return false;
            ++part;
        }
        return part != resolved.end();
    };
    if (!inside_root(*datadir) || (dumpfile && !inside_root(*dumpfile))) {
        tfm::format(std::cerr, "factorn-wallet-validation: selected path is outside FACTOR_VALIDATION_ROOT.\n");
        return EXIT_FAILURE;
    }
#else
    // Refuse wallet operations until data compatibility gates are complete.
    constexpr bool FACTOR_RELEASE_APPROVED{false};
    if (!FACTOR_RELEASE_APPROVED) {
        const std::string_view command{argc == 2 ? argv[1] : ""};
        if (command == "-version" || command == "--version" ||
            command == "-help" || command == "--help" ||
            command == "-h" || command == "-?") {
            tfm::format(std::cout, "FACTOR v32.1 pre-release validation build (%s). Wallet operations are disabled.\n", FormatFullVersion());
            return EXIT_SUCCESS;
        }
        tfm::format(std::cerr, "factorn-wallet: FACTOR v32.1 release validation is incomplete; wallet operations are disabled.\n");
        return EXIT_FAILURE;
    }
#endif

    ArgsManager& args = gArgs;

    int exit_status;
    std::unique_ptr<interfaces::Init> init = interfaces::MakeWalletInit(argc, argv, exit_status);
    if (!init) {
        return exit_status;
    }

    SetupEnvironment();
    SHA256AutoDetect();
    RandomInit();
    try {
        if (const auto maybe_exit{WalletAppInit(args, argc, argv)}) return *maybe_exit;
    } catch (const std::exception& e) {
        PrintExceptionContinue(&e, "WalletAppInit()");
        return EXIT_FAILURE;
    } catch (...) {
        PrintExceptionContinue(nullptr, "WalletAppInit()");
        return EXIT_FAILURE;
    }

    const auto command = args.GetCommand();
    if (!command) {
        tfm::format(std::cerr, "No method provided. Run `factorn-wallet -help` for valid methods.\n");
        return EXIT_FAILURE;
    }
    if (command->args.size() != 0) {
        tfm::format(std::cerr, "Error: Additional arguments provided (%s). Methods do not take arguments. Please refer to `-help`.\n", Join(command->args, ", "));
        return EXIT_FAILURE;
    }

    ECC_Context ecc_context{};
    if (!wallet::WalletTool::ExecuteWalletToolFunc(args, command->command)) {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
