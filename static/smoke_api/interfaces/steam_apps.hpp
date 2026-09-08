#pragma once

#include "smoke_api/types.hpp"

namespace smoke_api::steam_apps {
    bool IsDlcUnlocked(
        const std::string& function_name,
        AppId_t app_id,
        AppId_t dlc_id,
        const std::function<bool()>& original_function
    ) noexcept;

    int GetDLCCount(
        const std::string& function_name,
        AppId_t app_id,
        const std::function<int()>& original_function
    ) noexcept;

    bool GetDLCDataByIndex(
        const std::string& function_name,
        AppId_t app_id,
        int iDLC,
        AppId_t* pDlcId,
        bool* pbAvailable,
        char* pchName,
        int cchNameBufferSize,
        const std::function<bool()>& original_function,
        const std::function<bool()>& is_originally_unlocked
    ) noexcept;

    bool BIsAppInstalled(
        const std::string& function_name,
        AppId_t app_id,
        AppId_t dlc_id,
        const std::function<bool()>& original_function
    ) noexcept;

    uint32_t GetEarliestPurchaseUnixTime(
        const std::string& function_name,
        AppId_t app_id,
        AppId_t dlc_id,
        const std::function<uint32_t()>& original_function
    ) noexcept;

    bool BIsTimedTrial(
        const std::string& function_name,
        uint32_t* punSecondsAllowed,
        uint32_t* punSecondsPlayed,
        const std::function<bool()>& original_function
    ) noexcept;

    bool GetDlcDownloadProgress(
        const std::string& function_name,
        AppId_t app_id,
        AppId_t dlc_id,
        uint64_t* punBytesDownloaded,
        uint64_t* punBytesTotal,
        const std::function<bool()>& original_function
    ) noexcept;

    uint32_t GetAppInstallDir(
        const std::string& function_name,
        AppId_t app_id,
        AppId_t target_app_id,
        char* pchFolder,
        uint32_t cchFolderBufferSize,
        const std::function<uint32_t()>& original_function
    ) noexcept;

    bool BIsSubscribedFromFreeWeekend(
        const std::string& function_name,
        const std::function<bool()>& original_function
    ) noexcept;

    void InstallDLC(
        const std::string& function_name,
        AppId_t app_id,
        AppId_t dlc_id,
        const std::function<void()>& original_function
    ) noexcept;

    void UninstallDLC(
        const std::string& function_name,
        AppId_t app_id,
        AppId_t dlc_id,
        const std::function<void()>& original_function
    ) noexcept;
}
