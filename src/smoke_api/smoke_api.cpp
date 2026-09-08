#include <regex>
#include <set>
#include <filesystem>
#include <polyhook2/MemProtector.hpp>

#include <koalabox/config.hpp>
#include <koalabox/globals.hpp>
#include <koalabox/hook.hpp>
#include <koalabox/http_client.hpp>
#include <koalabox/lib.hpp>
#include <koalabox/lib_monitor.hpp>
#include <koalabox/logger.hpp>
#include <koalabox/path.hpp>
#include <koalabox/paths.hpp>
#include <koalabox/platform.hpp>
#include <koalabox/util.hpp>

// static
#include "smoke_api/config.hpp"
#include "smoke_api/steamclient/steamclient.hpp"

#include "smoke_api.hpp"
#include "steam_api/steam_interfaces.hpp"
#include "steam_api/virtuals/steam_api_virtuals.hpp"

#include "build_config.h"

#ifdef KB_WIN
#include "koalabox/win.hpp"
#include <psapi.h>
#elif defined(KB_LINUX) && defined(KB_32)
#include "generated/32/proxy_exports.hpp"
#elif defined(KB_LINUX) && defined(KB_64)
#include "generated/64/proxy_exports.hpp"
#endif

// Hooking steam_api has shown itself to be less desirable than steamclient
// for the reasons outlined below:
//
// Calling original in flat functions will actually call the hooked functions
// because the original function redirects the execution to a function taken
// from self pointer, which would have been hooked by SteamInternal_*Interface
// functions.
//
// Furthermore, turns out that many flat functions share the same body,
// which looks like the following snippet:
//
//   mov rax, qword ptr ds:[rcx]
//   jmp qword ptr ds:[rax+immediate]
//
// This means that we end up inadvertently hooking unintended functions.
// Given that hooking steam_api has no apparent benefits, but has inherent flaws,
// the support for it has been dropped from this project.

namespace {
    namespace kb = koalabox;

    void* original_steamapi_handle = nullptr;
    void* g_steamclient_handle = nullptr;
    bool is_hook_mode;

    void check_for_updates() {
        try {
            const auto latest_release_url = std::format(
                "https://api.github.com/repos/acidicoala/{}/releases/latest",
                PROJECT_NAME
            );
            const auto res = kb::http_client::get_json(latest_release_url);
            const auto latest_tag = res["tag_name"].get<std::string>();
            const auto current_tag = std::format("v{}", PROJECT_VERSION);

            if(current_tag == latest_tag) {
                LOG_DEBUG("Running the latest version");
            } else {
                const auto release_page = std::format(
                    "https://github.com/acidicoala/{}/releases/{}",
                    PROJECT_NAME, latest_tag
                );

                LOG_WARN("New version {} available: {}", latest_tag, release_page);
            }
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Unexpected error: {}", __func__, e.what());
        }
    }

    std::set<std::string> find_steamclient_versions(void* steamapi_handle) {
        if(!steamapi_handle) {
            kb::util::panic("Invalid state. steamapi_handle is null.");
        }

        std::set<std::string> versions;

        // On Linux the section name depends on individual lib file, so we can't use generic constants
        // ReSharper disable once CppDFAUnreachableCode
        const std::string str_section_name = kb::platform::is_windows ? ".rdata" : ".rodata";
        const auto str_section = kb::lib::get_section_or_throw(steamapi_handle, str_section_name);
        const auto str_section_str = str_section.to_string();

        const std::regex pattern(R"(SteamClient\d{3})");
        const auto matches_begin = std::sregex_iterator(str_section_str.begin(), str_section_str.end(), pattern);
        const auto matches_end = std::sregex_iterator();

        for(std::sregex_iterator i = matches_begin; i != matches_end; ++i) {
            versions.insert(i->str());
        }

        LOG_DEBUG("Found {} steamclient version(s) in read-only section", versions.size());

        return versions;
    }

#ifdef KB_WIN
    void warn_if_late_injection(const std::string& steamclient_version) {
        if(kb::util::is_wine_env()) {
            return;
        }

        LOG_WARN(
            "'{}' was already initialized. SmokeAPI might not work as expected.", steamclient_version
        );
        LOG_WARN(
            "Probable cause: SmokeAPI was injected too late. If possible, try injecting it earlier."
        );
        LOG_WARN("NOTE: You can safely ignore this warning if running under Proton or native Linux");
    }
#endif

    // ReSharper disable once CppDFAConstantFunctionResult
    bool on_steamclient_loaded(void* steamclient_handle) {
        g_steamclient_handle = steamclient_handle;

        KB_HOOK_DETOUR_MODULE(CreateInterface, steamclient_handle);

        // Check for late hooking

        static const auto CreateInterface$ = KB_LIB_GET_FUNC(steamclient_handle, CreateInterface);

        if(auto* steamapi_handle = kb::lib::get_lib_handle(STEAM_API_MODULE)) {
            if(original_steamapi_handle == nullptr) { // hook mode on Windows
                original_steamapi_handle = steamapi_handle;
            } else if(steamapi_handle != original_steamapi_handle) {
                LOG_WARN(
                    "{} -> steamapi_handle ({}) != original_steamapi_handle ({})",
                    __func__, steamapi_handle, original_steamapi_handle
                );
            }

            // SteamAPI might have been initialized.
            // Hence, we need to query SteamClient interfaces and hook them if needed.
            const auto steamclient_versions = find_steamclient_versions(steamapi_handle);
            for(const auto& steamclient_version : steamclient_versions) {
                if(CreateInterface$(steamclient_version.c_str(), nullptr)) {
#ifdef KB_WIN
                    warn_if_late_injection(steamclient_version);
#endif

                    steam_interfaces::hook_steamclient_interface(steamclient_handle, steamclient_version);
                } else {
                    LOG_INFO("'{}' has not been initialized. Waiting for initialization.", steamclient_version);
                }
            }
        } else {
            LOG_ERROR("{} -> steamapi_handle is null", __func__);
        }

        return true;
    }

    void init_lib_monitor() {
        kb::lib_monitor::init_listener({{STEAMCLIENT_DLL, on_steamclient_loaded}});
    }

    std::optional<AppId_t> get_app_id_from_env() noexcept {
        if(const auto app_id_str = kb::util::get_env("SteamAppId")) {
            try {
                const auto app_id = std::stoi(*app_id_str);

                LOG_DEBUG("Found AppID from environment: {}", app_id);
                return app_id;
            } catch(const std::exception& e) {
                LOG_ERROR("Failed to parse AppID '{}' from environment: {}", *app_id_str, e.what());
            }
        }

        return std::nullopt;
    }

    std::optional<AppId_t> get_app_id_from_steam_client() noexcept {
        try {
            const DECLARE_ARGS();

            const auto& version_map = steam_interfaces::get_interface_name_to_version_map();
            THIS = CreateInterface(version_map.at("ISteamClient").c_str(), nullptr);
            if(THIS) {
                if(const auto get_steam_utils = SMK_FIND_INTERFACE_FUNC(THIS, ISteamClient, GetISteamUtils)) {
                    const auto steam_pipe = smoke_api::get_active_steam_pipe();
                    const auto& utils_version = version_map.at("ISteamUtils");
                    THIS = get_steam_utils(ARGS(steam_pipe, utils_version.c_str()));
                    if(THIS) {
                        if(const auto get_app_id = SMK_FIND_INTERFACE_FUNC(THIS, ISteamUtils, GetAppID)) {
                            if(const auto app_id = get_app_id(ARGS())) {
                                LOG_DEBUG("Found AppID from ISteamUtils: {}", app_id);
                                return app_id;
                            }
                            LOG_ERROR("ISteamUtils::GetAppID returned 0");
                        }
                    }
                }
            } else {
                LOG_ERROR("Failed to create interface '{}'", version_map.at("ISteamClient"))
            }
        } catch(const std::exception& e) {
            LOG_ERROR("Failed to get app id. Unhandled exception: {}", e.what());
        }

        return std::nullopt;
    }

    void hook_flat_apis(void* steam_api_handle);

    void init_hook_mode([[maybe_unused]] void* self_module_handle) {
        is_hook_mode = true;
#ifdef KB_LINUX
        // Because we got injected via LD_PRELOAD,
        // Linux loader will resolve all SteamAPI exports in unlocker instead of original library.
        // Hence, we need to patch the stubs even in hook mode.

        const std::string lib_name = STEAM_API_MODULE ".so";
        std::vector<std::filesystem::path> candidate_paths;

        if (std::filesystem::exists("./" + lib_name)) {
            candidate_paths.push_back("./" + lib_name);
        }

        try {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(".", std::filesystem::directory_options::skip_permission_denied)) {
                if (entry.is_regular_file() && entry.path().filename() == lib_name) {
                    candidate_paths.push_back(entry.path());
                }
            }
        } catch (const std::exception& e) {
            LOG_WARN("Failed to scan directory for {}: {}", lib_name, e.what());
        }

        for (const auto& lib_path : candidate_paths) {
            if(const auto lib_bitness = kb::lib::get_bitness(lib_path)) {
                if(static_cast<uint8_t>(*lib_bitness) == kb::platform::bitness) {
                    if(const auto lib_handle = kb::lib::load(lib_path)) {
                        LOG_INFO(
                            "Found & loaded original library '{}' @ {}",
                            kb::path::to_str(lib_path), *lib_handle
                        );

                        original_steamapi_handle = *lib_handle;
                        proxy_exports::init(self_module_handle, original_steamapi_handle);
                        hook_flat_apis(original_steamapi_handle);
                        return;
                    }
                }
            }
        }

        if(!original_steamapi_handle) {
            kb::util::panic("Failed to find original " + lib_name);
        }
#endif
    }

    void init_proxy_mode([[maybe_unused]] void* self_module_handle) {
        is_hook_mode = false;

        original_steamapi_handle = kb::lib::load_original_library(kb::paths::get_self_dir(), STEAM_API_MODULE);
#ifdef KB_LINUX
        proxy_exports::init(self_module_handle, original_steamapi_handle);
#endif
        hook_flat_apis(original_steamapi_handle);
    }
}

// Flat APIs
C_DECL(void*) SteamAPI_SteamApps_v008() {
    static const auto original = KB_HOOK_GET_HOOKED_FN(SteamAPI_SteamApps_v008);
    const auto ptr = original();
    steam_interfaces::hook_virtuals(ptr, "STEAMAPPS_INTERFACE_VERSION008");
    return ptr;
}

C_DECL(void*) SteamAPI_SteamApps_v009() {
    static const auto original = KB_HOOK_GET_HOOKED_FN(SteamAPI_SteamApps_v009);
    const auto ptr = original();
    steam_interfaces::hook_virtuals(ptr, "STEAMAPPS_INTERFACE_VERSION009");
    return ptr;
}

C_DECL(void*) SteamAPI_SteamHTTP_v003() {
    static const auto original = KB_HOOK_GET_HOOKED_FN(SteamAPI_SteamHTTP_v003);
    const auto ptr = original();
    steam_interfaces::hook_virtuals(ptr, "STEAMHTTP_INTERFACE_VERSION003");
    return ptr;
}

C_DECL(void*) SteamAPI_SteamGameServer_v015() {
    static const auto original = KB_HOOK_GET_HOOKED_FN(SteamAPI_SteamGameServer_v015);
    const auto ptr = original();
    steam_interfaces::hook_virtuals(ptr, "SteamGameServer015");
    return ptr;
}

C_DECL(void*) SteamAPI_SteamUser_v023() {
    static const auto original = KB_HOOK_GET_HOOKED_FN(SteamAPI_SteamUser_v023);
    const auto ptr = original();
    steam_interfaces::hook_virtuals(ptr, "SteamUser023");
    return ptr;
}

namespace {
    void hook_flat_apis(void* steam_api_handle) {
        if(!steam_api_handle) return;
        KB_HOOK_DETOUR_MODULE(SteamAPI_SteamApps_v008, steam_api_handle);
        KB_HOOK_DETOUR_MODULE(SteamAPI_SteamApps_v009, steam_api_handle);
        KB_HOOK_DETOUR_MODULE(SteamAPI_SteamHTTP_v003, steam_api_handle);
        KB_HOOK_DETOUR_MODULE(SteamAPI_SteamGameServer_v015, steam_api_handle);
        KB_HOOK_DETOUR_MODULE(SteamAPI_SteamUser_v023, steam_api_handle);
    }
#ifdef KB_WIN
    void patch_arma3_fade_scripts() {
        try {
            const auto exe_path = kb::lib::get_fs_path(nullptr);
            const auto exe_name = kb::path::to_str(exe_path.filename());
            std::string exe_lower = exe_name;
            std::transform(exe_lower.begin(), exe_lower.end(), exe_lower.begin(), ::tolower);

            if (exe_lower.find("arma3") == std::string::npos) {
                return;
            }

            LOG_INFO("SmokeAPI: Arma 3 process detected. Starting background memory scanner for FADE scripts...");

            // Give process time to load modules and PBO files into memory
            std::this_thread::sleep_for(std::chrono::seconds(3));

            SYSTEM_INFO sysInfo;
            GetSystemInfo(&sysInfo);

            uint8_t* p = reinterpret_cast<uint8_t*>(sysInfo.lpMinimumApplicationAddress);
            uint8_t* maxAddr = reinterpret_cast<uint8_t*>(sysInfo.lpMaximumApplicationAddress);

            const std::string target_pattern = "functions_f_tacops\\systems\\fn_enableDebugSystem.sqf";
            const std::string patch_pattern  = "functions_f_tacops\\systems\\fn_disabledDebugSys.sqf";

            const std::string target_pattern2 = "functions_f_tacops\\systems\\fn_debugCounter.sqf";
            const std::string patch_pattern2  = "functions_f_tacops\\systems\\fn_debugCounXX.sqf";

            size_t patched_count = 0;

            MEMORY_BASIC_INFORMATION mbi;
            while (p < maxAddr) {
                if (VirtualQuery(p, &mbi, sizeof(mbi)) == sizeof(mbi)) {
                    if ((mbi.State == MEM_COMMIT) && !(mbi.Protect & PAGE_GUARD) && !(mbi.Protect & PAGE_NOACCESS)) {
                        if (mbi.RegionSize >= target_pattern.size()) {
                            uint8_t* region_end = reinterpret_cast<uint8_t*>(mbi.BaseAddress) + mbi.RegionSize - target_pattern.size();
                            for (uint8_t* cur = reinterpret_cast<uint8_t*>(mbi.BaseAddress); cur <= region_end; ++cur) {
                                if (_strnicmp(reinterpret_cast<const char*>(cur), target_pattern.c_str(), target_pattern.size()) == 0) {
                                    DWORD oldProtect = 0;
                                    if (VirtualProtect(cur, patch_pattern.size(), PAGE_EXECUTE_READWRITE, &oldProtect)) {
                                        std::memcpy(cur, patch_pattern.c_str(), patch_pattern.size());
                                        VirtualProtect(cur, patch_pattern.size(), oldProtect, &oldProtect);
                                        LOG_INFO("SmokeAPI: Successfully neutralized fn_enableDebugSystem at {:p}", (void*)cur);
                                        patched_count++;
                                    }
                                }
                                if (_strnicmp(reinterpret_cast<const char*>(cur), target_pattern2.c_str(), target_pattern2.size()) == 0) {
                                    DWORD oldProtect = 0;
                                    if (VirtualProtect(cur, patch_pattern2.size(), PAGE_EXECUTE_READWRITE, &oldProtect)) {
                                        std::memcpy(cur, patch_pattern2.c_str(), patch_pattern2.size());
                                        VirtualProtect(cur, patch_pattern2.size(), oldProtect, &oldProtect);
                                        LOG_INFO("SmokeAPI: Successfully neutralized fn_debugCounter at {:p}", (void*)cur);
                                        patched_count++;
                                    }
                                }
                            }
                        }
                    }
                    p = reinterpret_cast<uint8_t*>(mbi.BaseAddress) + mbi.RegionSize;
                } else {
                    p += 4096;
                }
            }

            LOG_INFO("SmokeAPI: FADE scripts neutralization complete. Total patched instances: {}", patched_count);
        } catch (const std::exception& e) {
            LOG_ERROR("patch_arma3_fade_scripts error: {}", e.what());
        }
    }
#endif
}

namespace smoke_api {
    void init(void* self_module_handle) {
        try {
            static std::mutex section;
            const std::lock_guard lock(section);

            static bool init_complete = false;
            if(init_complete) {
                LOG_ERROR("{} is already initialized", PROJECT_NAME);
            }

            kb::globals::init_globals(self_module_handle, PROJECT_NAME);

            config::get() = kb::config::parse<config::Config>();

            kb::logger::init_file_logger(kb::paths::get_log_path());

            LOG_INFO("{} v{}{} | Built at '{}'", PROJECT_NAME, PROJECT_VERSION, VERSION_SUFFIX, __TIMESTAMP__);
            LOG_DEBUG("Parsed config:\n{}", nlohmann::ordered_json(config::get()).dump(2));

            const auto exe_path = kb::lib::get_fs_path(nullptr);
            const auto exe_name = kb::path::to_str(exe_path.filename());

            LOG_DEBUG("Process name: '{}' [{}-bit]", exe_name, kb::platform::bitness);
            LOG_DEBUG("Self name: '{}'", kb::path::to_str(kb::lib::get_fs_path(self_module_handle).filename()));

#ifdef KB_WIN
            kb::win::check_self_duplicates();
#endif

            // We need to hook functions in either mode
            kb::hook::init(true);

            if(kb::hook::is_hook_mode(self_module_handle, STEAM_API_MODULE)) {
                LOG_INFO("Detected hook mode");
                init_hook_mode(self_module_handle);
            } else {
                LOG_INFO("Detected proxy mode");
                init_proxy_mode(self_module_handle);
            }

            init_lib_monitor();

#ifdef KB_WIN
            std::thread(patch_arma3_fade_scripts).detach();
#endif

            init_complete = true;
            LOG_INFO("Initialization complete");
        } catch(const std::exception& e) {
            kb::util::panic(std::format("Initialization error: {}", e.what()));
        }
    }

    void post_init() {
#ifdef KB_DEBUG
        // TODO: Add config option to toggle this and show native OS notification
        // The real reason behind this is for automatic testing of HTTPs dependencies
        std::thread(check_for_updates).detach();
#endif
    }

    void shutdown() {
        try {
            static bool shutdown_complete = false;
            if(shutdown_complete) {
                LOG_ERROR("{} is already shut down", PROJECT_NAME);
            }

            if(original_steamapi_handle != nullptr) {
                kb::lib::unload(original_steamapi_handle);
                original_steamapi_handle = nullptr;
            }

            if(kb::lib_monitor::is_initialized()) {
                kb::lib_monitor::shutdown_listener();
            }

            // TODO: Unhook everything

            shutdown_complete = true;
            LOG_INFO("Shutdown complete");
        } catch(const std::exception& e) {
            LOG_ERROR("Shutdown error: {}", e.what());
        }

        kb::logger::shutdown();
    }

    AppId_t get_app_id() {
        static AppId_t cached_app_id = 0;
        if(cached_app_id) {
            return cached_app_id;
        }

        LOG_DEBUG("No cached App ID found. Searching in environment variables.");

        if(const auto opt_app_id = get_app_id_from_env()) {
            return cached_app_id = *opt_app_id;
        }

        LOG_WARN("Failed to find App ID in environment variables. Falling back to ISteamUtils::GetAppID.");

        // IDEA: Try to read steam_appid.txt here. SteamAppId env var is not available when it's present.
        //       But what if the ID specified in steam_appid.txt is invalid?

        if(const auto opt_app_id = get_app_id_from_steam_client()) {
            return cached_app_id = *opt_app_id;
        }

        LOG_ERROR("Failed to find App ID");

        return 0;
    }

    void* get_steamclient_handle() {
        if (!g_steamclient_handle) {
            g_steamclient_handle = kb::lib::get_lib_handle(STEAMCLIENT_DLL);
            if (!g_steamclient_handle) {
                if (auto opt_handle = kb::lib::load(STEAMCLIENT_DLL)) {
                    g_steamclient_handle = *opt_handle;
                }
            }
            if (g_steamclient_handle) {
                LOG_DEBUG("get_steamclient_handle: resolved to {}", g_steamclient_handle);
            }
        }
        return g_steamclient_handle;
    }

    static std::atomic<HSteamUser> g_active_user{1};
    static std::atomic<HSteamPipe> g_active_pipe{1};

    HSteamUser get_active_steam_user() {
        return g_active_user.load(std::memory_order_relaxed);
    }

    HSteamPipe get_active_steam_pipe() {
        return g_active_pipe.load(std::memory_order_relaxed);
    }

    void set_active_steam_user(HSteamUser user) {
        if(user) g_active_user.store(user, std::memory_order_relaxed);
    }

    void set_active_steam_pipe(HSteamPipe pipe) {
        if(pipe) g_active_pipe.store(pipe, std::memory_order_relaxed);
    }
}
