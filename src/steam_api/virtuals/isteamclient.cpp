#include <koalabox/logger.hpp>

#include "smoke_api/smoke_api.hpp"
#include "steam_api/steam_client.hpp"
#include "steam_api/virtuals/steam_api_virtuals.hpp"

VIRTUAL(void*) ISteamClient_GetISteamApps(
    PARAMS(
        const HSteamUser hSteamUser,
        const HSteamPipe hSteamPipe,
        const char* pchVersion
    )
) noexcept {
    if(hSteamUser) smoke_api::set_active_steam_user(hSteamUser);
    if(hSteamPipe) smoke_api::set_active_steam_pipe(hSteamPipe);
    return steam_client::GetGenericInterface(
        __func__,
        pchVersion,
        SWAPPED_CALL_CLOSURE(ISteamClient_GetISteamApps, ARGS(hSteamUser, hSteamPipe, pchVersion))
    );
}

VIRTUAL(void*) ISteamClient_GetISteamUser(
    PARAMS(
        const HSteamUser hSteamUser,
        const HSteamPipe hSteamPipe,
        const char* pchVersion
    )
) noexcept {
    if(hSteamUser) smoke_api::set_active_steam_user(hSteamUser);
    if(hSteamPipe) smoke_api::set_active_steam_pipe(hSteamPipe);
    return steam_client::GetGenericInterface(
        __func__,
        pchVersion,
        SWAPPED_CALL_CLOSURE(ISteamClient_GetISteamUser, ARGS(hSteamUser, hSteamPipe, pchVersion))
    );
}

VIRTUAL(void*) ISteamClient_GetISteamGenericInterface(
    PARAMS(
        const HSteamUser hSteamUser,
        const HSteamPipe hSteamPipe,
        const char* pchVersion
    )
) noexcept {
    if(hSteamUser) smoke_api::set_active_steam_user(hSteamUser);
    if(hSteamPipe) smoke_api::set_active_steam_pipe(hSteamPipe);
    return steam_client::GetGenericInterface(
        __func__,
        pchVersion,
        SWAPPED_CALL_CLOSURE(
            ISteamClient_GetISteamGenericInterface,
            ARGS(hSteamUser, hSteamPipe, pchVersion)
        )
    );
}

VIRTUAL(void*) ISteamClient_GetISteamInventory(
    PARAMS(
        const HSteamUser hSteamUser,
        const HSteamPipe hSteamPipe,
        const char* pchVersion
    )
) noexcept {
    if(hSteamUser) smoke_api::set_active_steam_user(hSteamUser);
    if(hSteamPipe) smoke_api::set_active_steam_pipe(hSteamPipe);
    return steam_client::GetGenericInterface(
        __func__,
        pchVersion,
        SWAPPED_CALL_CLOSURE(
            ISteamClient_GetISteamInventory,
            ARGS(hSteamUser, hSteamPipe, pchVersion)
        )
    );
}

VIRTUAL(void*) ISteamClient_GetISteamGameServer(
    PARAMS(
        const HSteamUser hSteamUser,
        const HSteamPipe hSteamPipe,
        const char* pchVersion
    )
) noexcept {
    if(hSteamUser) smoke_api::set_active_steam_user(hSteamUser);
    if(hSteamPipe) smoke_api::set_active_steam_pipe(hSteamPipe);
    return steam_client::GetGenericInterface(
        __func__,
        pchVersion,
        SWAPPED_CALL_CLOSURE(
            ISteamClient_GetISteamGameServer,
            ARGS(hSteamUser, hSteamPipe, pchVersion)
        )
    );
}

VIRTUAL(void*) ISteamClient_GetISteamHTTP(
    PARAMS(
        const HSteamUser hSteamUser,
        const HSteamPipe hSteamPipe,
        const char* pchVersion
    )
) noexcept {
    if(hSteamUser) smoke_api::set_active_steam_user(hSteamUser);
    if(hSteamPipe) smoke_api::set_active_steam_pipe(hSteamPipe);
    return steam_client::GetGenericInterface(
        __func__,
        pchVersion,
        SWAPPED_CALL_CLOSURE(
            ISteamClient_GetISteamHTTP,
            ARGS(hSteamUser, hSteamPipe, pchVersion)
        )
    );
}
