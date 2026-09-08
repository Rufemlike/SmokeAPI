#include <koalabox/logger.hpp>

#include "smoke_api/smoke_api.hpp"
#include "smoke_api/interfaces/steam_apps.hpp"
#include "steam_api/virtuals/steam_api_virtuals.hpp"

VIRTUAL(bool) ISteamApps_BIsSubscribedApp(PARAMS(const AppId_t dlc_id)) noexcept {
    return smoke_api::steam_apps::IsDlcUnlocked(
        __func__,
        smoke_api::get_app_id(),
        dlc_id,
        SWAPPED_CALL_CLOSURE(ISteamApps_BIsSubscribedApp, ARGS(dlc_id))
    );
}

VIRTUAL(bool) ISteamApps_BIsDlcInstalled(PARAMS(const AppId_t dlc_id)) noexcept {
    return smoke_api::steam_apps::IsDlcUnlocked(
        __func__,
        smoke_api::get_app_id(),
        dlc_id,
        SWAPPED_CALL_CLOSURE(ISteamApps_BIsDlcInstalled, ARGS(dlc_id))
    );
}

VIRTUAL(int) ISteamApps_GetDLCCount(PARAMS()) noexcept {
    return smoke_api::steam_apps::GetDLCCount(
        __func__,
        smoke_api::get_app_id(),
        SWAPPED_CALL_CLOSURE(ISteamApps_GetDLCCount, ARGS())
    );
}

VIRTUAL(bool) ISteamApps_BGetDLCDataByIndex(
    PARAMS(
        const int iDLC,
        AppId_t* p_dlc_id,
        bool* pbAvailable,
        char* pchName,
        const int cchNameBufferSize
    )
) noexcept {
    return smoke_api::steam_apps::GetDLCDataByIndex(
        __func__,
        smoke_api::get_app_id(),
        iDLC,
        p_dlc_id,
        pbAvailable,
        pchName,
        cchNameBufferSize,
        SWAPPED_CALL_CLOSURE(
            ISteamApps_BGetDLCDataByIndex,
            ARGS(iDLC, p_dlc_id, pbAvailable, pchName, cchNameBufferSize)
        ),
        [&] {
            if(!p_dlc_id) return false;
            SWAPPED_CALL(THIS, ISteamApps_BIsSubscribedApp, ARGS(*p_dlc_id));
        }
    );
}

VIRTUAL(bool) ISteamApps_BIsAppInstalled(PARAMS(const AppId_t app_id)) noexcept {
    return smoke_api::steam_apps::BIsAppInstalled(
        __func__,
        smoke_api::get_app_id(),
        app_id,
        SWAPPED_CALL_CLOSURE(ISteamApps_BIsAppInstalled, ARGS(app_id))
    );
}

VIRTUAL(uint32_t) ISteamApps_GetEarliestPurchaseUnixTime(PARAMS(const AppId_t app_id)) noexcept {
    return smoke_api::steam_apps::GetEarliestPurchaseUnixTime(
        __func__,
        smoke_api::get_app_id(),
        app_id,
        SWAPPED_CALL_CLOSURE(ISteamApps_GetEarliestPurchaseUnixTime, ARGS(app_id))
    );
}

VIRTUAL(bool) ISteamApps_BIsTimedTrial(
    PARAMS(uint32_t* punSecondsAllowed, uint32_t* punSecondsPlayed)
) noexcept {
    return smoke_api::steam_apps::BIsTimedTrial(
        __func__,
        punSecondsAllowed,
        punSecondsPlayed,
        SWAPPED_CALL_CLOSURE(ISteamApps_BIsTimedTrial, ARGS(punSecondsAllowed, punSecondsPlayed))
    );
}

VIRTUAL(bool) ISteamApps_GetDlcDownloadProgress(
    PARAMS(const AppId_t app_id, uint64_t* punBytesDownloaded, uint64_t* punBytesTotal)
) noexcept {
    return smoke_api::steam_apps::GetDlcDownloadProgress(
        __func__,
        smoke_api::get_app_id(),
        app_id,
        punBytesDownloaded,
        punBytesTotal,
        SWAPPED_CALL_CLOSURE(ISteamApps_GetDlcDownloadProgress, ARGS(app_id, punBytesDownloaded, punBytesTotal))
    );
}

VIRTUAL(uint32_t) ISteamApps_GetAppInstallDir(
    PARAMS(const AppId_t app_id, char* pchFolder, const uint32_t cchFolderBufferSize)
) noexcept {
    return smoke_api::steam_apps::GetAppInstallDir(
        __func__,
        smoke_api::get_app_id(),
        app_id,
        pchFolder,
        cchFolderBufferSize,
        SWAPPED_CALL_CLOSURE(ISteamApps_GetAppInstallDir, ARGS(app_id, pchFolder, cchFolderBufferSize))
    );
}

VIRTUAL(bool) ISteamApps_BIsSubscribedFromFreeWeekend(PARAMS()) noexcept {
    return smoke_api::steam_apps::BIsSubscribedFromFreeWeekend(
        __func__,
        SWAPPED_CALL_CLOSURE(ISteamApps_BIsSubscribedFromFreeWeekend, ARGS())
    );
}

VIRTUAL(void) ISteamApps_InstallDLC(PARAMS(const AppId_t app_id)) noexcept {
    smoke_api::steam_apps::InstallDLC(
        __func__,
        smoke_api::get_app_id(),
        app_id,
        SWAPPED_CALL_CLOSURE(ISteamApps_InstallDLC, ARGS(app_id))
    );
}

VIRTUAL(void) ISteamApps_UninstallDLC(PARAMS(const AppId_t app_id)) noexcept {
    smoke_api::steam_apps::UninstallDLC(
        __func__,
        smoke_api::get_app_id(),
        app_id,
        SWAPPED_CALL_CLOSURE(ISteamApps_UninstallDLC, ARGS(app_id))
    );
}
