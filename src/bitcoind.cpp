// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <bitcoin-build-config.h> // IWYU pragma: keep

#include <chainparams.h>
#include <clientversion.h>
#include <common/args.h>
#include <common/init.h>
#include <common/license_info.h>
#include <common/system.h>
#include <compat/compat.h>
#include <init.h>
#include <interfaces/chain.h>
#include <interfaces/init.h>
#include <kernel/context.h>
#include <logging.h>
#include <node/context.h>
#include <node/interface_ui.h>
#include <node/warnings.h>
#include <noui.h>
#include <util/check.h>
#include <util/exception.h>
#include <util/fs.h>
#include <util/signalinterrupt.h>
#include <util/strencodings.h>
#include <util/syserror.h>
#include <util/threadnames.h>
#include <util/tokenpipe.h>
#include <util/translation.h>

#include <any>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

using node::NodeContext;

const TranslateFn G_TRANSLATION_FUN{nullptr};

#if HAVE_DECL_FORK

/** Custom implementation of daemon(). This implements the same order of operations as glibc.
 * Opens a pipe to the child process to be able to wait for an event to occur.
 *
 * @returns 0 if successful, and in child process.
 *          >0 if successful, and in parent process.
 *          -1 in case of error (in parent process).
 *
 *          In case of success, endpoint will be one end of a pipe from the child to parent process,
 *          which can be used with TokenWrite (in the child) or TokenRead (in the parent).
 */
int fork_daemon(bool nochdir, bool noclose, TokenPipeEnd& endpoint)
{
    // communication pipe with child process
    std::optional<TokenPipe> umbilical = TokenPipe::Make();
    if (!umbilical) {
        return -1; // pipe or pipe2 failed.
    }

    int pid = fork();
    if (pid < 0) {
        return -1; // fork failed.
    }
    if (pid != 0) {
        // Parent process gets read end, closes write end.
        endpoint = umbilical->TakeReadEnd();
        umbilical->TakeWriteEnd().Close();

        int status = endpoint.TokenRead();
        if (status != 0) { // Something went wrong while setting up child process.
            endpoint.Close();
            return -1;
        }

        return pid;
    }
    // Child process gets write end, closes read end.
    endpoint = umbilical->TakeWriteEnd();
    umbilical->TakeReadEnd().Close();

#if HAVE_DECL_SETSID
    if (setsid() < 0) {
        exit(1); // setsid failed.
    }
#endif

    if (!nochdir) {
        if (chdir("/") != 0) {
            exit(1); // chdir failed.
        }
    }
    if (!noclose) {
        // Open /dev/null, and clone it into STDIN, STDOUT and STDERR to detach
        // from terminal.
        int fd = open("/dev/null", O_RDWR);
        if (fd >= 0) {
            bool err = dup2(fd, STDIN_FILENO) < 0 || dup2(fd, STDOUT_FILENO) < 0 || dup2(fd, STDERR_FILENO) < 0;
            // Don't close if fd<=2 to try to handle the case where the program was invoked without any file descriptors open.
            if (fd > 2) close(fd);
            if (err) {
                exit(1); // dup2 failed.
            }
        } else {
            exit(1); // open /dev/null failed.
        }
    }
    endpoint.TokenWrite(0); // Success
    return 0;
}

#endif

static bool ParseArgs(NodeContext& node, int argc, char* argv[])
{
    ArgsManager& args{*Assert(node.args)};
    // If Qt is used, parameters/bitcoin.conf are parsed in qt/bitcoin.cpp's main()
    SetupServerArgs(args, node.init->canListenIpc());
    std::string error;
    if (!args.ParseParameters(argc, argv, error)) {
        return InitError(Untranslated(strprintf("Error parsing command line arguments: %s", error)));
    }

#if defined(FACTOR_VALIDATION_RUNTIME)
    const auto check_isolated_paths = [](ArgsManager& parsed_args) -> std::optional<std::string> {
        const char* root_text{std::getenv("FACTOR_VALIDATION_ROOT")};
        if (!root_text || !*root_text) return "factornd-validation: invalid isolated data root.";
        std::error_code path_error;
        const std::filesystem::path root{std::filesystem::weakly_canonical(root_text, path_error)};
        if (path_error || !std::filesystem::is_directory(root)) return "factornd-validation: invalid isolated data root.";
        const auto inside_root = [&](const std::filesystem::path& candidate) {
            if (candidate.empty()) return false;
            const std::filesystem::path resolved{std::filesystem::weakly_canonical(candidate, path_error)};
            if (path_error) return false;
            auto part{resolved.begin()};
            for (const auto& root_part : root) {
                if (part == resolved.end() || *part != root_part) return false;
                ++part;
            }
            return part != resolved.end();
        };
        const fs::path data_dir{parsed_args.GetDataDirBase()};
        if (!inside_root(data_dir.std_path()) || !inside_root(parsed_args.GetDataDirNet().std_path())) {
            return "factornd-validation: configured data directory is outside FACTOR_VALIDATION_ROOT.";
        }
        constexpr std::array<std::string_view, 7> path_options{
            "-blocksdir", "-walletdir", "-debuglogfile", "-pid",
            "-rpccookiefile", "-settings", "-conf"};
        for (const auto option : path_options) {
            const std::string key{option};
            if (!parsed_args.IsArgSet(key)) continue;
            const fs::path value{parsed_args.GetPathArg(key)};
            if (value.empty()) continue;
            if (value.is_absolute()) {
                if (!inside_root(value.std_path())) return "factornd-validation: configured path is outside FACTOR_VALIDATION_ROOT.";
            } else {
                for (const auto& part : value) {
                    if (part == "..") return "factornd-validation: configured path escapes FACTOR_VALIDATION_ROOT.";
                }
            }
        }
        for (const auto& name : parsed_args.GetArgs("-wallet")) {
            const fs::path wallet{fs::PathFromString(name)};
            if (wallet.is_absolute()) return "factornd-validation: absolute wallet paths are not allowed.";
            for (const auto& part : wallet) {
                if (part == "..") return "factornd-validation: parent components in wallet paths are not allowed.";
            }
        }
        return std::nullopt;
    };
    if (auto error = common::InitConfig(args, nullptr, check_isolated_paths)) {
#else
    if (auto error = common::InitConfig(args)) {
#endif
        return InitError(error->message, error->details);
    }

    // Error out when loose non-argument tokens are encountered on command line
    for (int i = 1; i < argc; i++) {
        if (!IsSwitchChar(argv[i][0])) {
            return InitError(Untranslated(strprintf("Command line contains unexpected token '%s', see factornd -h for a list of options.", argv[i])));
        }
    }
    return true;
}

static bool ProcessInitCommands(interfaces::Init& init, ArgsManager& args)
{
    // Process help and version before taking care about datadir
    if (HelpRequested(args) || args.GetBoolArg("-version", false)) {
        std::string strUsage = CLIENT_NAME " daemon version " + FormatFullVersion();
        if (const char* exe_name{init.exeName()}) {
            strUsage += " ";
            strUsage += exe_name;
        }
        strUsage += "\n";

        if (args.GetBoolArg("-version", false)) {
            strUsage += FormatParagraph(LicenseInfo());
        } else {
            strUsage += "\n"
                "This FACTOR v32.1 compatibility prototype has daemon startup disabled until its consensus, storage, and Deadpool rules are ported.\n"
                "\n"
                "Usage: factornd [options]\n"
                "\n";
            strUsage += args.GetHelpMessage();
        }

        tfm::format(std::cout, "%s", strUsage);
        return true;
    }

    return false;
}

static bool AppInit(NodeContext& node)
{
    bool fRet = false;
    ArgsManager& args = *Assert(node.args);

#if HAVE_DECL_FORK
    // Communication with parent after daemonizing. This is used for signalling in the following ways:
    // - a boolean token is sent when the initialization process (all the Init* functions) have finished to indicate
    // that the parent process can quit, and whether it was successful/unsuccessful.
    // - an unexpected shutdown of the child process creates an unexpected end of stream at the parent
    // end, which is interpreted as failure to start.
    TokenPipeEnd daemon_ep;
#endif
    std::any context{&node};
    try
    {
        // -server defaults to true for the daemon but not for the GUI so do this here
        args.SoftSetBoolArg("-server", true);
        // Set this early so that parameter interactions go to console
        InitLogging(args);
        InitParameterInteraction(args);
        if (!AppInitBasicSetup(args, node.exit_status)) {
            // InitError will have been called with detailed error, which ends up on console
            return false;
        }
        if (!AppInitParameterInteraction(args)) {
            // InitError will have been called with detailed error, which ends up on console
            return false;
        }

        node.warnings = std::make_unique<node::Warnings>();

        node.kernel = std::make_unique<kernel::Context>();
        node.ecc_context = std::make_unique<ECC_Context>();
        if (!AppInitSanityChecks(*node.kernel))
        {
            // InitError will have been called with detailed error, which ends up on console
            return false;
        }

        if (args.GetBoolArg("-daemon", DEFAULT_DAEMON) || args.GetBoolArg("-daemonwait", DEFAULT_DAEMONWAIT)) {
#if HAVE_DECL_FORK
            tfm::format(std::cout, CLIENT_NAME " starting\n");

            // Daemonize
            switch (fork_daemon(1, 0, daemon_ep)) { // don't chdir (1), do close FDs (0)
            case 0: // Child: continue.
                // If -daemonwait is not enabled, immediately send a success token the parent.
                if (!args.GetBoolArg("-daemonwait", DEFAULT_DAEMONWAIT)) {
                    daemon_ep.TokenWrite(1);
                    daemon_ep.Close();
                }
                break;
            case -1: // Error happened.
                return InitError(Untranslated(strprintf("fork_daemon() failed: %s", SysErrorString(errno))));
            default: { // Parent: wait and exit.
                int token = daemon_ep.TokenRead();
                if (token) { // Success
                    exit(EXIT_SUCCESS);
                } else { // fRet = false or token read error (premature exit).
                    tfm::format(std::cerr, "Error during initialization - check %s for details\n", fs::PathToString(LogInstance().m_file_path.filename()));
                    exit(EXIT_FAILURE);
                }
            }
            }
#else
            return InitError(Untranslated("-daemon is not supported on this operating system"));
#endif // HAVE_DECL_FORK
        }
        // Lock critical directories after daemonization
        if (!AppInitLockDirectories())
        {
            // If locking a directory failed, exit immediately
            return false;
        }
        fRet = AppInitInterfaces(node) && AppInitMain(node);
    }
    catch (const std::exception& e) {
        PrintExceptionContinue(&e, "AppInit()");
    } catch (...) {
        PrintExceptionContinue(nullptr, "AppInit()");
    }

#if HAVE_DECL_FORK
    if (daemon_ep.IsOpen()) {
        // Signal initialization status to parent, then close pipe.
        daemon_ep.TokenWrite(fRet);
        daemon_ep.Close();
    }
#endif
    return fRet;
}

/// \anchor main
MAIN_FUNCTION
{
#if defined(FACTOR_VALIDATION_RUNTIME)
    // This uninstalled test binary may only touch an explicit isolated tree.
    // Check raw arguments before InitConfig can create files or directories.
    const char* root_text{std::getenv("FACTOR_VALIDATION_ROOT")};
    std::optional<std::filesystem::path> datadir;
    std::vector<std::filesystem::path> path_overrides;
    constexpr std::array<std::string_view, 7> path_options{
        "-blocksdir=", "-walletdir=", "-debuglogfile=", "-pid=",
        "-rpccookiefile=", "-settings=", "-conf="};
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg.starts_with("-datadir=") || arg.starts_with("--datadir=")) {
            if (datadir) {
                tfm::format(std::cerr, "factornd-validation: duplicate -datadir options are not allowed.\n");
                return EXIT_FAILURE;
            }
            datadir = std::filesystem::path{arg.substr(arg[1] == '-' ? 10 : 9)};
        }
        const std::string_view normalized{arg.starts_with("--") ? arg.substr(1) : arg};
        for (const auto option : path_options) {
            if (normalized.starts_with(option)) {
                path_overrides.emplace_back(normalized.substr(option.size()));
            }
        }
        if (normalized.starts_with("-wallet=")) {
            const std::filesystem::path wallet{normalized.substr(8)};
            if (wallet.is_absolute()) {
                tfm::format(std::cerr, "factornd-validation: absolute -wallet paths are not allowed.\n");
                return EXIT_FAILURE;
            }
            for (const auto& part : wallet) {
                if (part == "..") {
                    tfm::format(std::cerr, "factornd-validation: parent components in -wallet are not allowed.\n");
                    return EXIT_FAILURE;
                }
            }
        }
    }
    std::error_code path_error;
    const char* allow_config_datadir{std::getenv("FACTOR_VALIDATION_ALLOW_CONFIG_DATADIR")};
    const bool config_datadir_allowed{allow_config_datadir && std::string_view{allow_config_datadir} == "1"};
    if (!root_text || !*root_text || (!datadir && !config_datadir_allowed) || (datadir && !datadir->is_absolute())) {
        tfm::format(std::cerr, "factornd-validation requires FACTOR_VALIDATION_ROOT and an absolute -datadir beneath it.\n");
        return EXIT_FAILURE;
    }
    const std::filesystem::path root{std::filesystem::weakly_canonical(root_text, path_error)};
    if (path_error || !std::filesystem::is_directory(root)) {
        tfm::format(std::cerr, "factornd-validation: invalid isolated data root.\n");
        return EXIT_FAILURE;
    }
    const std::filesystem::path selected{datadir ? std::filesystem::weakly_canonical(*datadir, path_error) : root};
    if (datadir) {
        auto selected_part{selected.begin()};
        for (const auto& root_part : root) {
            if (selected_part == selected.end() || *selected_part != root_part) {
                tfm::format(std::cerr, "factornd-validation: -datadir is outside FACTOR_VALIDATION_ROOT.\n");
                return EXIT_FAILURE;
            }
            ++selected_part;
        }
        if (path_error || selected_part == selected.end()) {
            tfm::format(std::cerr, "factornd-validation: -datadir must be a child of FACTOR_VALIDATION_ROOT.\n");
            return EXIT_FAILURE;
        }
    }
    for (const auto& path : path_overrides) {
        const std::filesystem::path resolved{std::filesystem::weakly_canonical(path.is_absolute() ? path : selected / path, path_error)};
        if (path_error) {
            tfm::format(std::cerr, "factornd-validation: invalid path override.\n");
            return EXIT_FAILURE;
        }
        auto resolved_part{resolved.begin()};
        for (const auto& root_part : root) {
            if (resolved_part == resolved.end() || *resolved_part != root_part) {
                tfm::format(std::cerr, "factornd-validation: path override is outside FACTOR_VALIDATION_ROOT.\n");
                return EXIT_FAILURE;
            }
            ++resolved_part;
        }
        if (resolved_part == resolved.end()) {
            tfm::format(std::cerr, "factornd-validation: path override must be inside FACTOR_VALIDATION_ROOT.\n");
            return EXIT_FAILURE;
        }
    }
#else
    // This gate must precede ParseArgs(): InitConfig() can create directories
    // and write settings in the selected data directory during argument setup.
    constexpr bool FACTOR_RUNTIME_PORT_COMPLETE{false};
    if (!FACTOR_RUNTIME_PORT_COMPLETE) {
        const std::string_view command{argc == 2 ? argv[1] : ""};
        if (command == "-version" || command == "--version" ||
            command == "-help" || command == "--help" ||
            command == "-h" || command == "-?") {
            tfm::format(std::cout, "FACTOR v32.1 compatibility prototype (%s). Daemon startup is disabled.\n", FormatFullVersion());
            return EXIT_SUCCESS;
        }
        tfm::format(std::cerr, "factornd: FACTOR v32.1 runtime is incomplete; daemon startup is disabled.\n");
        return EXIT_FAILURE;
    }
#endif

    NodeContext node;
    int exit_status;
    std::unique_ptr<interfaces::Init> init = interfaces::MakeNodeInit(node, argc, argv, exit_status);
    if (!init) {
        return exit_status;
    }

    SetupEnvironment();

    // Connect bitcoind signal handlers
    noui_connect();

    util::ThreadSetInternalName("init");

    // Interpret command line arguments
    ArgsManager& args = *Assert(node.args);
    if (!ParseArgs(node, argc, argv)) return EXIT_FAILURE;
    // Process early info return commands such as -help or -version
    if (ProcessInitCommands(*init, args)) return EXIT_SUCCESS;

    // Start application
    if (!AppInit(node) || !Assert(node.shutdown_signal)->wait()) {
        node.exit_status = EXIT_FAILURE;
    }
    Interrupt(node);
    Shutdown(node);

    return node.exit_status;
}
