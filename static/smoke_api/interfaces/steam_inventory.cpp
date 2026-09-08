#include <unordered_map>
#include <mutex>
#include <koalabox/logger.hpp>

#include "smoke_api/interfaces/steam_inventory.hpp"
#include "smoke_api/config.hpp"

namespace {
    class InventoryTracker {
        std::mutex mutex_;
        std::unordered_map<SteamInventoryResult_t, uint32_t> states_;
        static constexpr size_t MAX_TRACKED_HANDLES = 1024;

    public:
        void set_original_count(SteamInventoryResult_t handle, uint32_t count) {
            std::lock_guard lock(mutex_);
            if(states_.size() >= MAX_TRACKED_HANDLES) {
                states_.clear(); // Prevent unbounded growth
            }
            states_[handle] = count;
        }

        uint32_t get_count(SteamInventoryResult_t handle, uint32_t fallback) {
            std::lock_guard lock(mutex_);
            if(const auto it = states_.find(handle); it != states_.end()) {
                return it->second;
            }
            return fallback;
        }
    };

    InventoryTracker& get_inventory_tracker() {
        static InventoryTracker tracker;
        return tracker;
    }
}

namespace smoke_api::steam_inventory {
    EResult GetResultStatus(
        const std::string& function_name,
        const SteamInventoryResult_t resultHandle,
        const std::function<EResult()>& original_function
    ) noexcept {
        try {
            const auto status = original_function();

            LOG_DEBUG(
                "{} -> handle: {}, status: {}",
                function_name,
                resultHandle,
                static_cast<int>(status)
            );

            return status;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Error: {}", function_name, e.what());
            return EResult::k_EResultFail;
        }
    }

    bool GetResultItems(
        const std::string& function_name,
        const SteamInventoryResult_t resultHandle,
        SteamItemDetails_t* pOutItemsArray,
        uint32_t* punOutItemsArraySize,
        const std::function<bool()>& original_function,
        const std::function<bool(SteamItemDef_t*, uint32_t*)>& get_item_definition_ids
    ) noexcept {
        try {
            if(punOutItemsArraySize == nullptr) {
                LOG_ERROR("{} -> arraySize pointer is null", function_name);
                return false;
            }

            const auto input_capacity = *punOutItemsArraySize;

            const auto success = original_function();

            auto print_item = [](const std::string& tag, const SteamItemDetails_t& item) {
                LOG_DEBUG(
                    "  [{}] definitionId: {}, itemId: {}, quantity: {}, flags: {}",
                    tag,
                    item.m_iDefinition,
                    item.m_itemId,
                    item.m_unQuantity,
                    item.m_unFlags
                );
            };

            if(not success) {
                LOG_DEBUG("{} -> original result is false", function_name);
                return success;
            }

            LOG_DEBUG(
                "{} -> handle: {}, pOutItemsArray: {}, arraySize: {}",
                function_name,
                resultHandle,
                reinterpret_cast<void*>(pOutItemsArray),
                *punOutItemsArraySize
            );

            const auto injected_count = static_cast<uint32_t>(config::get().extra_inventory_items.size());

            // Automatically get inventory items from steam thread-safely
            static std::vector<SteamItemDef_t> auto_inventory_items;
            static std::once_flag auto_flag;

            if(config::get().auto_inject_inventory) {
                std::call_once(auto_flag, [&] {
                    uint32_t count = 0;
                    if(get_item_definition_ids(nullptr, &count) && count > 0) {
                        auto_inventory_items.resize(count);
                        if(get_item_definition_ids(auto_inventory_items.data(), &count)) {
                            auto_inventory_items.resize(count);
                        }
                    }
                });
            }

            const auto auto_injected_count = static_cast<uint32_t>(auto_inventory_items.size());
            const auto total_injected = auto_injected_count + injected_count;
            auto& tracker = get_inventory_tracker();

            if(not pOutItemsArray) {
                // If pOutItemsArray is NULL then we must set the array size.
                const auto original_count = *punOutItemsArraySize;
                tracker.set_original_count(resultHandle, original_count);
                *punOutItemsArraySize = original_count + total_injected;
                LOG_DEBUG(
                    "{} -> Original count: {}, Total count: {}",
                    function_name,
                    original_count,
                    *punOutItemsArraySize
                );
                return true;
            }

            // Otherwise, we populate the array
            const auto original_count = tracker.get_count(resultHandle, *punOutItemsArraySize);

            for(uint32_t i = 0; i < original_count && i < input_capacity; i++) {
                print_item("original", pOutItemsArray[i]);
            }

            static auto new_item = [](SteamItemDef_t id) {
                return SteamItemDetails_t{
                    .m_itemId = id,
                    .m_iDefinition = id,
                    .m_unQuantity = 1,
                    .m_unFlags = 0,
                };
            };

            uint32_t current_idx = original_count;

            for(uint32_t i = 0; i < auto_injected_count && current_idx < input_capacity; i++) {
                auto& item = pOutItemsArray[current_idx];
                const auto item_def_id = auto_inventory_items[i];
                item = new_item(item_def_id);
                print_item("auto-injected", item);
                current_idx++;
            }

            for(uint32_t i = 0; i < injected_count && current_idx < input_capacity; i++) {
                auto& item = pOutItemsArray[current_idx];
                const auto item_def_id = config::get().extra_inventory_items[i];
                item = new_item(item_def_id);
                print_item("injected", item);
                current_idx++;
            }

            *punOutItemsArraySize = current_idx;
            return true;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Error: {}", function_name, e.what());
            return false;
        }
    }

    bool GetResultItemProperty(
        const std::string& function_name,
        SteamInventoryResult_t resultHandle,
        uint32_t unItemIndex,
        const char* pchPropertyName,
        const char* pchValueBuffer,
        const uint32_t* punValueBufferSizeOut,
        const std::function<bool()>& original_function
    ) noexcept {
        try {
            LOG_DEBUG(
                "{} -> Handle: {}, Index: {}, Name: '{}'",
                function_name,
                resultHandle,
                unItemIndex,
                // can be empty, in which case steam responds with property list in csv format
                pchPropertyName ? pchPropertyName : "nullptr"
            );

            const auto success = original_function();

            if(!success) {
                LOG_WARN("{} -> Result is false", function_name);
                return false;
            }

            if(
                pchValueBuffer && *pchValueBuffer &&
                punValueBufferSizeOut && *punValueBufferSizeOut > 0
            ) {
                LOG_DEBUG(
                    R"('{}' -> Buffer: "{}")",
                    function_name,
                    std::string(pchValueBuffer, *punValueBufferSizeOut - 1)
                );
            }

            return success;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Error: {}", function_name, e.what());
            return false;
        }
    }

    bool GetAllItems(
        const std::string& function_name,
        const SteamInventoryResult_t* pResultHandle,
        const std::function<bool()>& original_function
    ) noexcept {
        try {
            const auto success = original_function();

            LOG_DEBUG(
                "{} -> Handle: {}",
                function_name,
                reinterpret_cast<const void*>(pResultHandle)
            );

            return success;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Error: {}", function_name, e.what());
            return false;
        }
    }

    bool GetItemsByID(
        const std::string& function_name,
        SteamInventoryResult_t* pResultHandle,
        const SteamItemInstanceID_t* pInstanceIDs,
        const uint32_t unCountInstanceIDs,
        const std::function<bool()>& original_function
    ) noexcept {
        try {
            const auto success = original_function();

            LOG_DEBUG("{} -> Handle: {}", function_name, static_cast<void*>(pResultHandle));

            if(success && pInstanceIDs != nullptr) {
                for(int i = 0; i < unCountInstanceIDs; i++) {
                    LOG_DEBUG("  Index: {}, ItemId: {}", i, pInstanceIDs[i]);
                }
            }

            return success;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Error: {}", function_name, e.what());
            return false;
        }
    }

    bool SerializeResult(
        const std::string& function_name,
        SteamInventoryResult_t resultHandle,
        void* pOutBuffer,
        uint32_t* punOutBufferSize,
        const std::function<bool()>& original_function
    ) noexcept {
        try {
            const auto success = original_function();

            if(pOutBuffer != nullptr) {
                std::string buffer(static_cast<char*>(pOutBuffer), *punOutBufferSize);
                LOG_DEBUG("{} -> Handle: {}, Buffer: '{}'", function_name, resultHandle, buffer);
            } else {
                LOG_DEBUG(
                    "{} -> Handle: {}, Size: '{}'",
                    function_name,
                    resultHandle,
                    *punOutBufferSize
                );
            }

            return success;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Error: {}", function_name, e.what());
            return false;
        }
    }

    bool GetItemDefinitionIDs(
        const std::string& function_name,
        const SteamItemDef_t* pItemDefIDs,
        uint32_t* punItemDefIDsArraySize,
        const std::function<bool()>& original_function
    ) noexcept {
        try {
            const auto success = original_function();

            if(!success) {
                LOG_WARN("{} -> Result is false", function_name);
                return false;
            }

            if(punItemDefIDsArraySize) {
                LOG_DEBUG("{} -> Size: {}", function_name, *punItemDefIDsArraySize);
            } else {
                return success;
            }

            if(pItemDefIDs) { // Definitions were copied
                for(int i = 0; i < *punItemDefIDsArraySize; i++) {
                    const auto& def = pItemDefIDs[i];
                    LOG_DEBUG("  Index: {}, ID: {}", i, def);
                }
            }

            return success;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Error: {}", function_name, e.what());
            return false;
        }
    }

    bool CheckResultSteamID(
        const std::string& function_name,
        SteamInventoryResult_t resultHandle,
        CSteamID steamIDExpected,
        const std::function<bool()>& original_function
    ) noexcept {
        try {
            const auto result = original_function();

            LOG_DEBUG(
                "{} -> handle: {}, steamID: {}, original result: {}",
                function_name,
                resultHandle,
                steamIDExpected,
                result
            );

            return true;
        } catch(const std::exception& e) {
            LOG_ERROR("{} -> Error: {}", function_name, e.what());
            return false;
        }
    }
}
