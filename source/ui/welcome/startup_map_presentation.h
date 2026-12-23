// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/client_config/client_version_selector.h"

namespace rme::ui::welcome {

	struct StartupPathDisplay {
		std::string fileName;
		std::string folderSummary;
	};

	enum class ClientMatchMode {
		Auto,
		Manual,
	};

	enum class FieldCompatHighlight {
		Neutral,
		Match,
		Mismatch,
	};

	struct StartupClientCandidate {
		uint32_t otbMajor = 0;
		uint32_t otbMinor = 0;
		bool isDefault = false;
		bool usesItemsRon = false;
	};

	struct StartupMapHeader {
		uint32_t itemsMajor = 0;
		uint32_t itemsMinor = 0;
		uint32_t otbmVersion = 0; // as shown, one more than in the file
		bool inServerFolder = false;
	};

	enum class StartupClientFit {
		Mismatch,
		Possible, // only the user can say whether this is a copy of a server map
		Match,
	};

	/// Splits a UTF-8 map path into a prominent filename and a compact trailing folder summary.
	[[nodiscard]] inline StartupPathDisplay FormatMapListDisplay(std::string_view fullPath)
	{
		if (fullPath.empty()) {
			return {};
		}

		const auto toUtf8 = [](const std::filesystem::path& path) {
			const std::u8string text = path.u8string();
			return std::string(text.begin(), text.end());
		};
		const std::filesystem::path parsed(std::u8string(fullPath.begin(), fullPath.end()));
		std::string fileName = toUtf8(parsed.filename());
		if (fileName.empty()) {
			fileName = std::string(fullPath);
		}

		const std::filesystem::path parent = parsed.parent_path();
		if (parent.empty()) {
			return {std::move(fileName), {}};
		}

		std::vector<std::string> segments;
		for (const auto& part : parent) {
			const std::string text = toUtf8(part);
			if (text.empty() || text == "/" || text == "\\") {
				continue;
			}
			segments.push_back(text);
		}

		const char sep = static_cast<char>(std::filesystem::path::preferred_separator);
		if (segments.empty()) {
			return {std::move(fileName), toUtf8(parent)};
		}

		if (segments.size() <= 2) {
			return {std::move(fileName), toUtf8(parent)};
		}

		const std::string& secondLast = segments[segments.size() - 2];
		const std::string& last = segments[segments.size() - 1];
		return {
			std::move(fileName),
			std::string("...") + sep + secondLast + sep + last,
		};
	}

	/// Builds the secondary line shown underneath the map filename in Recent Maps.
	[[nodiscard]] inline std::string FormatSecondaryRecentLine(
		std::string_view folderSummary,
		std::string_view modifiedLabel,
		bool exists
	)
	{
		if (!exists) {
			return folderSummary.empty()
				? std::string("Missing on disk")
				: std::string("Missing on disk | ") + std::string(folderSummary);
		}

		if (folderSummary.empty()) {
			return std::string(modifiedLabel);
		}
		if (modifiedLabel.empty()) {
			return std::string(folderSummary);
		}
		return std::string(folderSummary) + " | " + std::string(modifiedLabel);
	}

	/// Case-insensitive substring filter over the map path/name.
	[[nodiscard]] inline bool MatchesRecentFilter(std::string_view fullPath, std::string_view query)
	{
		const auto isSpace = [](unsigned char ch) { return std::isspace(ch) != 0; };
		while (!query.empty() && isSpace(static_cast<unsigned char>(query.front()))) {
			query.remove_prefix(1);
		}
		while (!query.empty() && isSpace(static_cast<unsigned char>(query.back()))) {
			query.remove_suffix(1);
		}
		if (query.empty()) {
			return true;
		}

		const auto it = std::search(
			fullPath.begin(),
			fullPath.end(),
			query.begin(),
			query.end(),
			[](char a, char b) {
				return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
			}
		);
		return it != fullPath.end();
	}

	[[nodiscard]] constexpr FieldCompatHighlight EvaluateVersionFieldCompat(
		uint32_t expected,
		uint32_t actual,
		bool hasMap,
		bool hasClient
	) noexcept
	{
		if (!hasMap || !hasClient || expected == 0 || actual == 0) {
			return FieldCompatHighlight::Neutral;
		}
		return expected == actual ? FieldCompatHighlight::Match : FieldCompatHighlight::Mismatch;
	}

	[[nodiscard]] inline FieldCompatHighlight EvaluateOtbmSupportedCompat(
		uint32_t mapOtbm,
		std::span<const uint32_t> clientSupportedOtbm,
		bool hasMap,
		bool hasClient
	) noexcept
	{
		if (!hasMap || !hasClient || mapOtbm == 0 || clientSupportedOtbm.empty()) {
			return FieldCompatHighlight::Neutral;
		}
		const bool supported = std::find(clientSupportedOtbm.begin(), clientSupportedOtbm.end(), mapOtbm) != clientSupportedOtbm.end();
		return supported ? FieldCompatHighlight::Match : FieldCompatHighlight::Mismatch;
	}

	[[nodiscard]] constexpr StartupClientFit
	EvaluateStartupClientFit(const StartupClientCandidate& client, const StartupMapHeader& map) noexcept {
		if (map.inServerFolder) {
			return client.usesItemsRon ? StartupClientFit::Match : StartupClientFit::Mismatch;
		}
		if (client.usesItemsRon) {
			const bool possible
				= map.otbmVersion > 0 && app::client_config::HasServerMapHeader(map.otbmVersion - 1, map.itemsMajor, map.itemsMinor);
			return possible ? StartupClientFit::Possible : StartupClientFit::Mismatch;
		}
		const bool same = client.otbMajor == map.itemsMajor && client.otbMinor == map.itemsMinor;
		return same ? StartupClientFit::Match : StartupClientFit::Mismatch;
	}

	/// The active client for a map inside a server folder. `mapClient` is the one SelectServerMapProfileId names.
	[[nodiscard]] inline std::optional<std::size_t> SelectStartupServerMapClient(
		std::span<const StartupClientCandidate> clients,
		std::optional<std::size_t> mapClient,
		std::optional<std::size_t> currentManualIndex,
		ClientMatchMode mode
	) noexcept {
		const bool chosen = mode == ClientMatchMode::Manual && currentManualIndex.has_value() && *currentManualIndex < clients.size();
		return chosen && clients[*currentManualIndex].usesItemsRon ? currentManualIndex : mapClient;
	}

	/// Chooses the active client index for a map outside a server folder, honoring Manual mode or matching the map in Auto mode.
	[[nodiscard]] inline std::optional<std::size_t> SelectStartupClientIndex(
		std::span<const StartupClientCandidate> clients,
		std::optional<uint32_t> mapItemsMajor,
		std::optional<uint32_t> mapItemsMinor,
		std::optional<std::size_t> currentManualIndex,
		ClientMatchMode mode
	) noexcept
	{
		if (clients.empty()) {
			return std::nullopt;
		}

		if (mode == ClientMatchMode::Manual && currentManualIndex.has_value() && *currentManualIndex < clients.size()) {
			return *currentManualIndex;
		}

		if (mapItemsMajor.has_value() && mapItemsMinor.has_value()) {
			for (std::size_t i = 0; i < clients.size(); ++i) {
				if (!clients[i].usesItemsRon && clients[i].otbMajor == *mapItemsMajor && clients[i].otbMinor == *mapItemsMinor) {
					return i;
				}
			}
		}

		if (mapItemsMinor.has_value()) {
			for (std::size_t i = 0; i < clients.size(); ++i) {
				if (!clients[i].usesItemsRon && clients[i].otbMinor == *mapItemsMinor) {
					return i;
				}
			}
		}

		for (std::size_t i = 0; i < clients.size(); ++i) {
			if (clients[i].isDefault) {
				return i;
			}
		}

		return std::size_t {0};
	}

} // namespace rme::ui::welcome
