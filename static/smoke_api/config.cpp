#include <koalabox/config.hpp>
#include <koalabox/logger.hpp>

#include "smoke_api/config.hpp"

namespace smoke_api::config {
    Config& get() noexcept {
        static Config config;
        return config;
    }

    std::vector<DLC> get_extra_dlcs(const uint32_t app_id) {
        return DLC::get_dlcs_from_apps(get().extra_dlcs, app_id);
    }

    constexpr std::string_view status_to_string(AppStatus status) noexcept {
        switch(status) {
            case AppStatus::ORIGINAL:   return "original";
            case AppStatus::UNLOCKED:   return "unlocked";
            case AppStatus::LOCKED:     return "locked";
            case AppStatus::UNDEFINED:  return "undefined";
            default:                    return "unknown";
        }
    }

    bool is_dlc_unlocked(
        const AppId_t app_id,
        const AppId_t dlc_id,
        const std::function<bool()>& original_function
    ) {
        const auto& cfg = get();
        auto status = cfg.default_app_status;

        const auto app_id_str = std::to_string(app_id);
        if(const auto it = cfg.override_app_status.find(app_id_str); it != cfg.override_app_status.end()) {
            status = it->second;
        }

        const auto dlc_id_str = std::to_string(dlc_id);
        if(const auto it = cfg.override_dlc_status.find(dlc_id_str); it != cfg.override_dlc_status.end()) {
            status = it->second;
        }

        bool is_unlocked = false;
        std::optional<bool> orig_result;

        auto get_orig = [&]() -> bool {
            if(!orig_result.has_value()) {
                orig_result = original_function ? original_function() : false;
            }
            return *orig_result;
        };

        switch(status) {
        case AppStatus::UNLOCKED:
            is_unlocked = true;
            break;
        case AppStatus::LOCKED:
            is_unlocked = false;
            break;
        case AppStatus::ORIGINAL:
        case AppStatus::UNDEFINED:
        default:
            is_unlocked = get_orig();
            break;
        }

        LOG_TRACE(
            "App ID: {}, DLC ID: {}, Status: {}, Original: {}, Unlocked: {}",
            app_id_str,
            dlc_id_str,
            status_to_string(status),
            orig_result.has_value() ? (*orig_result ? "true" : "false") : "skipped",
            is_unlocked
        );

        return is_unlocked;
    }
}
