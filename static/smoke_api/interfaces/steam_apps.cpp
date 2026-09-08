#include <set>
#include <shared_mutex>

#include <koalabox/logger.hpp>
#include <koalabox/paths.hpp>
#include <koalabox/path.hpp>

#include "smoke_api/interfaces/steam_apps.hpp"
#include "smoke_api/api.hpp"
#include "smoke_api/cache.hpp"
#include "smoke_api/config.hpp"
#include "smoke_api/types.hpp"

namespace {
    /// Steamworks may max GetDLCCount value at 64, depending on how much unowned DLCs the user has.
    /// Despite this limit, some games with more than 64 DLCs still keep using this method.
    /// This means we have to get extra DLC IDs from local config, remote config, or cache.
    constexpr auto MAX_DLC = 64;

    auto& get_dlc_mutex() {
        static std::shared_mutex dlc_mutex;
        return dlc_mutex;
    }

    auto& get_attempted_apps() {
        static std::set<uint32_t> attempted_apps;
        return attempted_apps;
    }

    auto& get_app_dlc_map() {
        static std::map<uint32_t, std::vector<DLC>> app_dlc_map;
        return app_dlc_map;
    }

    std::string get_app_id_log(const uint32_t app_id) {
        return app_id ? std::format("App ID: {:>8}, ", app_id) : "";
    }

    /**
     * @param app_id
     * @return boolean indicating if the function was able to successfully fetch DLC IDs from all sources.
     */
    void fetch_and_cache_dlcs(AppId_t app_id) {
        if(app_id == 0) {
            LOG_ERROR("{} -> App ID is 0", __func__);
            std::unique_lock lock(get_dlc_mutex());
            get_app_dlc_map()[app_id] = {};
            return;
        }

        bool already_attempted = false;
        {
            std::shared_lock lock(get_dlc_mutex());
            already_attempted = get_attempted_apps().contains(app_id);
        }

        if(already_attempted) {
            return;
        }

        // Fast path: Immediately populate from local config and disk cache to avoid any thread stalls
        {
            std::vector<DLC> initial_dlcs;
            std::ranges::copy(smoke_api::config::get_extra_dlcs(app_id), std::back_inserter(initial_dlcs));
            std::ranges::copy(smoke_api::cache::get_dlcs(app_id), std::back_inserter(initial_dlcs));

            std::vector<DLC> unique_initial;
            std::set<AppId_t> seen;
            for(const auto& dlc : initial_dlcs) {
                try {
                    const auto dlc_id = dlc.get_id();
                    if(dlc_id != 0 && seen.insert(dlc_id).second) {
                        unique_initial.push_back(dlc);
                    }
                } catch(...) {}
            }

            std::unique_lock lock(get_dlc_mutex());
            get_attempted_apps().insert(app_id);
            get_app_dlc_map()[app_id] = std::move(unique_initial);
        }

        // Asynchronous background path: Fetch remote repositories without blocking game frame rendering
        try {
            std::thread([app_id] {
                try {
                    const auto github_dlcs_opt = smoke_api::api::fetch_dlcs_from_github(app_id);
                    const auto steam_dlcs_opt = smoke_api::api::fetch_dlcs_from_steam(app_id);

                    if(!github_dlcs_opt && !steam_dlcs_opt) {
                        return;
                    }

                    std::vector<DLC> aggregated_dlcs;
                    std::ranges::copy(smoke_api::config::get_extra_dlcs(app_id), std::back_inserter(aggregated_dlcs));
                    if(github_dlcs_opt) {
                        std::ranges::copy(*github_dlcs_opt, std::back_inserter(aggregated_dlcs));
                    }
                    if(steam_dlcs_opt) {
                        std::ranges::copy(*steam_dlcs_opt, std::back_inserter(aggregated_dlcs));
                    }
                    std::ranges::copy(smoke_api::cache::get_dlcs(app_id), std::back_inserter(aggregated_dlcs));

                    std::vector<DLC> unique_dlcs;
                    std::set<AppId_t> seen_ids;
                    for(const auto& dlc : aggregated_dlcs) {
                        try {
                            const auto dlc_id = dlc.get_id();
                            if(dlc_id != 0 && seen_ids.insert(dlc_id).second) {
                                unique_dlcs.push_back(dlc);
                            }
                        } catch(...) {}
                    }

                    {
                        std::unique_lock lock(get_dlc_mutex());
                        get_app_dlc_map()[app_id] = unique_dlcs;
                    }

                    smoke_api::cache::save_dlcs(app_id, unique_dlcs);
                } catch(...) {}
            }).detach();
        } catch(...) {}
    }
}

namespace smoke_api::steam_apps {
    bool IsDlcUnlocked(
        const std::string& function_name,
        const AppId_t app_id,
        const AppId_t dlc_id,
        const std::function<bool()>& original_function
    ) noexcept {
        try {
            const auto unlocked = config::is_dlc_unlocked(
                app_id,
                dlc_id,
                original_function
            );

            LOG_INFO(
                "{} -> {}DLC ID: {:>8}, Unlocked: {}",
                function_name,
                get_app_id_log(app_id),
                dlc_id,
                unlocked
            );

            return unlocked;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Uncaught exception: {}", function_name, e.what());
            return false;
        }
    }

    int GetDLCCount(
        const std::string& function_name,
        const AppId_t app_id,
        const std::function<int()>& original_function
    ) noexcept {
        try {
            const auto total_count = [&](int count) {
                LOG_INFO("{} -> Responding with DLC count: {}", function_name, count);
                return count;
            };

            if(app_id != 0) {
                LOG_DEBUG("{} -> App ID: {}", function_name, app_id);
                fetch_and_cache_dlcs(app_id);
            }

            const auto original_count = original_function();
            LOG_DEBUG("{} -> Original DLC count: {}", function_name, original_count);

            if(app_id != 0) {
                std::shared_lock lock(get_dlc_mutex());
                if(const auto it = get_app_dlc_map().find(app_id); it != get_app_dlc_map().end()) {
                    const auto cached_size = static_cast<int>(it->second.size());
                    if(cached_size > 0) {
                        return total_count(std::max(original_count, cached_size));
                    }
                }
            }

            return total_count(original_count);
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Uncaught exception: {}", function_name, e.what());
            return 0;
        }
    }

    bool GetDLCDataByIndex(
        const std::string& function_name,
        const AppId_t app_id,
        int iDLC,
        AppId_t* pDlcId,
        bool* pbAvailable,
        char* pchName,
        const int cchNameBufferSize,
        const std::function<bool()>& original_function,
        const std::function<bool()>& is_originally_unlocked
    ) noexcept {
        try {
            LOG_DEBUG("{} -> {}index: {:>3}", function_name, get_app_id_log(app_id), iDLC);

            const auto print_dlc_info = [&](const std::string& tag) {
                LOG_INFO(
                    R"({} -> [{:^12}] {}index: {:>3}, DLC ID: {:>8}, available: {:5}, name: "{}")",
                    function_name,
                    tag,
                    get_app_id_log(app_id),
                    iDLC,
                    pDlcId ? *pDlcId : 0,
                    pbAvailable ? *pbAvailable : false,
                    (pchName && cchNameBufferSize > 0) ? pchName : ""
                );
            };

            const auto output_dlc = [&](const DLC& dlc) {
                if(pDlcId) {
                    *pDlcId = dlc.get_id();
                }
                if(pbAvailable) {
                    const auto dlc_id = dlc.get_id();
                    *pbAvailable = config::is_dlc_unlocked(app_id, dlc_id, is_originally_unlocked);
                }

                if(pchName && cchNameBufferSize > 0) {
                    const auto& name = dlc.get_name();
                    const auto bytes_to_copy = std::min(static_cast<size_t>(cchNameBufferSize - 1), name.size());
                    std::memcpy(pchName, name.c_str(), bytes_to_copy);
                    pchName[bytes_to_copy] = '\0'; // Ensure null-termination
                }
            };

            {
                std::shared_lock lock(get_dlc_mutex());
                if(const auto it = get_app_dlc_map().find(app_id); it != get_app_dlc_map().end()) {
                    const auto& dlcs = it->second;

                    if(iDLC >= 0 && static_cast<size_t>(iDLC) < dlcs.size()) {
                        output_dlc(dlcs[iDLC]);
                        print_dlc_info("injected");
                        return true;
                    }
                }
            }

            const auto success = original_function();

            if(success) {
                if(pbAvailable && pDlcId) {
                    *pbAvailable = config::is_dlc_unlocked(
                        app_id,
                        *pDlcId,
                        [&] {
                            return *pbAvailable;
                        }
                    );
                }
                print_dlc_info("original");
            } else {
                LOG_WARN("{} -> original call failed for index: {}", function_name, iDLC);
            }

            return success;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Uncaught exception: {}", function_name, e.what());
            return false;
        }
    }

    bool BIsAppInstalled(
        const std::string& function_name,
        const AppId_t app_id,
        const AppId_t dlc_id,
        const std::function<bool()>& original_function
    ) noexcept {
        try {
            const auto unlocked = config::is_dlc_unlocked(
                app_id,
                dlc_id,
                original_function
            );

            LOG_INFO(
                "{} -> {}DLC ID: {:>8}, Installed: {}",
                function_name,
                get_app_id_log(app_id),
                dlc_id,
                unlocked
            );

            return unlocked;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Uncaught exception: {}", function_name, e.what());
            return false;
        }
    }

    uint32_t GetEarliestPurchaseUnixTime(
        const std::string& function_name,
        const AppId_t app_id,
        const AppId_t dlc_id,
        const std::function<uint32_t()>& original_function
    ) noexcept {
        try {
            auto purchase_time = original_function();
            if(purchase_time == 0) {
                const auto unlocked = config::is_dlc_unlocked(
                    app_id,
                    dlc_id,
                    [&] { return false; }
                );
                if(unlocked) {
                    purchase_time = 1609459200; // 2021-01-01 00:00:00 UTC
                }
            }

            LOG_DEBUG(
                "{} -> {}DLC ID: {:>8}, PurchaseTime: {}",
                function_name,
                get_app_id_log(app_id),
                dlc_id,
                purchase_time
            );

            return purchase_time;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Uncaught exception: {}", function_name, e.what());
            return 0;
        }
    }

    bool BIsTimedTrial(
        const std::string& function_name,
        uint32_t* punSecondsAllowed,
        uint32_t* punSecondsPlayed,
        const std::function<bool()>& original_function
    ) noexcept {
        try {
            if(punSecondsAllowed) *punSecondsAllowed = 0;
            if(punSecondsPlayed) *punSecondsPlayed = 0;
            LOG_DEBUG("{} -> returning false (not a timed trial)", function_name);
            return false;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Uncaught exception: {}", function_name, e.what());
            return false;
        }
    }

    bool GetDlcDownloadProgress(
        const std::string& function_name,
        const AppId_t app_id,
        const AppId_t dlc_id,
        uint64_t* punBytesDownloaded,
        uint64_t* punBytesTotal,
        const std::function<bool()>& original_function
    ) noexcept {
        try {
            const auto unlocked = config::is_dlc_unlocked(
                app_id,
                dlc_id,
                [&] { return original_function(); }
            );

            if(unlocked) {
                if(punBytesDownloaded) *punBytesDownloaded = 1000;
                if(punBytesTotal) *punBytesTotal = 1000;
                LOG_DEBUG(
                    "{} -> {}DLC ID: {:>8}, download progress simulated complete",
                    function_name,
                    get_app_id_log(app_id),
                    dlc_id
                );
                return true;
            }

            return original_function();
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Uncaught exception: {}", function_name, e.what());
            return false;
        }
    }

    uint32_t GetAppInstallDir(
        const std::string& function_name,
        const AppId_t app_id,
        const AppId_t target_app_id,
        char* pchFolder,
        const uint32_t cchFolderBufferSize,
        const std::function<uint32_t()>& original_function
    ) noexcept {
        try {
            const auto res = original_function();
            if(res > 0 && pchFolder && pchFolder[0] != '\0') {
                return res;
            }

            if(pchFolder && cchFolderBufferSize > 0) {
                const auto self_dir = koalabox::path::to_str(koalabox::paths::get_self_dir());
                const auto bytes = std::min(static_cast<size_t>(cchFolderBufferSize - 1), self_dir.size());
                std::memcpy(pchFolder, self_dir.c_str(), bytes);
                pchFolder[bytes] = '\0';
                LOG_DEBUG("{} -> Fallback install dir for App {}: {}", function_name, target_app_id, pchFolder);
                return static_cast<uint32_t>(bytes);
            }

            return res;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Uncaught exception: {}", function_name, e.what());
            return 0;
        }
    }

    bool BIsSubscribedFromFreeWeekend(
        const std::string& function_name,
        const std::function<bool()>& original_function
    ) noexcept {
        LOG_DEBUG("{} -> returning false", function_name);
        return false;
    }

    void InstallDLC(
        const std::string& function_name,
        const AppId_t app_id,
        const AppId_t dlc_id,
        const std::function<void()>& original_function
    ) noexcept {
        try {
            LOG_INFO("{} -> {}InstallDLC for DLC ID: {:>8}", function_name, get_app_id_log(app_id), dlc_id);
            original_function();
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Uncaught exception: {}", function_name, e.what());
        }
    }

    void UninstallDLC(
        const std::string& function_name,
        const AppId_t app_id,
        const AppId_t dlc_id,
        const std::function<void()>& original_function
    ) noexcept {
        try {
            LOG_INFO("{} -> {}UninstallDLC for DLC ID: {:>8}", function_name, get_app_id_log(app_id), dlc_id);
            original_function();
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Uncaught exception: {}", function_name, e.what());
        }
    }
}
