#include <koalabox/logger.hpp>

#include "smoke_api/interfaces/steam_user.hpp"
#include "smoke_api/config.hpp"

namespace smoke_api::steam_user {
    EUserHasLicenseForAppResult UserHasLicenseForApp(
        const std::string& function_name,
        const AppId_t appId,
        const AppId_t dlcId,
        const std::function<EUserHasLicenseForAppResult()>& original_function
    ) noexcept {
        try {
            const auto result = original_function();

            const auto has_license = config::is_dlc_unlocked(
                appId,
                dlcId,
                [&] {
                    return result == k_EUserHasLicenseResultHasLicense;
                }
            );

            LOG_INFO(
                "{} -> App ID: {:>8}, OriginalResult: {}, HasLicense: {}",
                function_name,
                dlcId,
                static_cast<int>(result),
                has_license
            );

            if(has_license) {
                return k_EUserHasLicenseResultHasLicense;
            }

            return result;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Error: {}", function_name, e.what());
            return k_EUserHasLicenseResultDoesNotHaveLicense;
        }
    }
}
