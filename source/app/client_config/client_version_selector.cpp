// SPDX-License-Identifier: MIT
#include "app/client_config/client_version_selector.h"

#include <algorithm>
#include <iterator>

namespace rme::app::client_config {

    std::optional<size_t>
    FindMatchingItemsVersionIndex(std::span<const ClientVersionCandidate> candidates, uint32_t major, uint32_t id) noexcept
    {
        for (size_t i = 0; i < candidates.size(); ++i) {
            const auto& c = candidates[i];
			if (!c.usesItemsRon && c.visible && c.hasConfiguredPath && c.otbMajor == major && c.otbId == id) {
				return i;
			}
		}
        for (size_t i = 0; i < candidates.size(); ++i) {
            const auto& c = candidates[i];
			if (!c.usesItemsRon && c.visible && c.otbMajor == major && c.otbId == id) {
				return i;
			}
		}
        for (size_t i = 0; i < candidates.size(); ++i) {
            const auto& c = candidates[i];
			if (!c.usesItemsRon && c.otbMajor == major && c.otbId == id) {
				return i;
			}
		}
        return std::nullopt;
    }

    std::optional<size_t>
    FindBestMatchVersionIndex(std::span<const ClientVersionCandidate> candidates, uint32_t id, std::string_view preferredId) noexcept
    {
        if (!preferredId.empty()) {
            for (size_t i = 0; i < candidates.size(); ++i) {
                const auto& c = candidates[i];
				if (!c.usesItemsRon && c.id == preferredId && c.hasConfiguredPath && c.otbId == id) {
					return i;
				}
			}
        }
        for (size_t i = 0; i < candidates.size(); ++i) {
            const auto& c = candidates[i];
			if (!c.usesItemsRon && c.visible && c.hasConfiguredPath && c.otbId == id) {
				return i;
			}
		}
        for (size_t i = 0; i < candidates.size(); ++i) {
            const auto& c = candidates[i];
			if (!c.usesItemsRon && c.otbId == id) {
				return i;
			}
		}
        return std::nullopt;
    }

    std::optional<CatalogSelectionResult> SelectMatchingItemsVersionOrCatalog(
        std::span<const ClientVersionCandidate> saved, std::span<const ClientVersionCandidate> catalog, uint32_t major, uint32_t id
    ) noexcept
    {
        if (const auto idx = FindMatchingItemsVersionIndex(saved, major, id)) {
            return CatalogSelectionResult {.fromCatalog = false, .index = *idx};
        }
        if (const auto idx = FindMatchingItemsVersionIndex(catalog, major, id)) {
            return CatalogSelectionResult {.fromCatalog = true, .index = *idx};
        }
        return std::nullopt;
    }

    std::optional<CatalogSelectionResult> SelectBestMatchOrCatalog(
        std::span<const ClientVersionCandidate> saved, std::span<const ClientVersionCandidate> catalog, uint32_t id,
        std::string_view preferredId
    ) noexcept
    {
        if (const auto idx = FindBestMatchVersionIndex(saved, id, preferredId)) {
            return CatalogSelectionResult {.fromCatalog = false, .index = *idx};
        }
        if (const auto idx = FindBestMatchVersionIndex(catalog, id, {})) {
            return CatalogSelectionResult {.fromCatalog = true, .index = *idx};
        }
        return std::nullopt;
    }

    std::optional<std::string> SelectMapConversionTargetId(
        std::span<const ClientVersionCandidate> saved, std::string_view preferredClientId, uint32_t itemsMajor, uint32_t clientId,
        std::string_view latestSavedId
    )
    {
        if (!preferredClientId.empty()) {
            for (const auto& c : saved) {
                if (c.id == preferredClientId) {
                    return c.id;
                }
            }
        }
        if (const auto idx = FindMatchingItemsVersionIndex(saved, itemsMajor, clientId)) {
            return saved[*idx].id;
        }
        if (const auto idx = FindBestMatchVersionIndex(saved, clientId, latestSavedId)) {
            return saved[*idx].id;
        }
        return std::nullopt;
    }

    std::optional<std::string> SelectInitialMapPropertyVersionId(
        std::span<const ClientVersionCandidate> saved, const std::optional<ClientVersionCandidate>& loaded, uint32_t mapItemsMajor,
        uint32_t mapClientId, std::string_view latestSavedId
    )
    {
		// A map opened with items.ron stays with the client that read it.
		if (loaded.has_value() && loaded->usesItemsRon) {
			return loaded->id;
		}
		if (loaded.has_value() && loaded->otbMajor == mapItemsMajor && loaded->otbId == mapClientId) {
            return loaded->id;
        }
        if (const auto idx = FindMatchingItemsVersionIndex(saved, mapItemsMajor, mapClientId)) {
            return saved[*idx].id;
        }
        if (const auto idx = FindBestMatchVersionIndex(saved, mapClientId, latestSavedId)) {
            return saved[*idx].id;
        }
        if (loaded.has_value()) {
            return loaded->id;
        }
        return std::nullopt;
    }

	std::optional<std::string> SelectNewMapClientId(
		std::span<const ClientVersionCandidate> saved,
		std::string_view selectedClientId,
		std::string_view defaultClientId
	) {
		for (const std::string_view preferred : {selectedClientId, defaultClientId}) {
			if (preferred.empty()) {
				continue;
			}
			for (const auto& c : saved) {
				if (c.id == preferred) {
					return c.id;
				}
			}
		}
		return std::nullopt;
	}

	std::vector<size_t> ServerMapClients(std::span<const ClientVersionCandidate> saved) {
		std::vector<size_t> ready;
		std::vector<size_t> all;
		for (size_t i = 0; i < saved.size(); ++i) {
			const auto& c = saved[i];
			if (!c.usesItemsRon) {
				continue;
			}
			all.push_back(i);
			if (c.visible && c.hasConfiguredPath) {
				ready.push_back(i);
			}
		}
		return ready.empty() ? all : ready;
	}

	std::optional<std::string> SelectServerMapProfileId(std::span<const ClientVersionCandidate> saved, std::string_view map_stem) {
		const auto lists_map = [&](const ClientVersionCandidate& c) {
			return c.usesItemsRon && std::ranges::find(c.serverMaps, map_stem) != c.serverMaps.end();
		};
		const std::vector<size_t> usable = ServerMapClients(saved);
		std::vector<size_t> fitting;
		std::ranges::copy_if(usable, std::back_inserter(fitting), [&](size_t i) { return lists_map(saved[i]); });
		if (fitting.empty()) {
			for (size_t i = 0; i < saved.size(); ++i) {
				if (lists_map(saved[i])) {
					fitting.push_back(i);
				}
			}
		}
		if (fitting.empty()) {
			fitting = usable;
		}
		return fitting.size() == 1 ? std::optional(saved[fitting.front()].id) : std::nullopt;
	}

	void AssignServerMap(std::span<ClientVersionCandidate> saved, std::string_view chosen_id, std::string_view map_stem) {
		for (auto& c : saved) {
			if (!c.usesItemsRon) {
				continue;
			}
			std::erase(c.serverMaps, map_stem);
			if (c.id == chosen_id) {
				c.serverMaps.emplace_back(map_stem);
			}
		}
	}

	bool HasConfiguredServerClient(std::span<const ClientVersionCandidate> saved) noexcept {
		return std::ranges::any_of(saved, [](const auto& c) { return c.usesItemsRon && c.visible && c.hasConfiguredPath; });
	}

	bool MustAskForClient(
		bool in_server_folder,
		bool client_chosen,
		bool ron_client_configured,
		uint32_t raw_otbm,
		uint32_t items_major,
		uint32_t items_minor
	) noexcept {
		return !in_server_folder && !client_chosen && ron_client_configured && HasServerMapHeader(raw_otbm, items_major, items_minor);
	}

} // namespace rme::app::client_config
