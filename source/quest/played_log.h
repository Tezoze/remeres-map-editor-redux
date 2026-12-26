//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_PLAYED_LOG_H_
#define RME_QUEST_PLAYED_LOG_H_

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

// The quest log as a player sees it, by the rules of the server.
namespace rme::quest {

	struct QuestFile;

	struct PlayedMission {
		std::string name;
		std::string text;
		bool completed = false;
		bool operator==(const PlayedMission&) const = default;
	};

	struct PlayedLog {
		std::string name;
		bool completed = false;
		/// Those that are shown.
		std::vector<PlayedMission> missions;
		bool operator==(const PlayedLog&) const = default;
	};

	/// Nothing when the quest has no log, or is not listed yet. `numbers`: one that is not there was never set.
	[[nodiscard]] std::optional<PlayedLog> PlayedLogOf(const QuestFile& quest, const std::map<uint32_t, int64_t>& numbers);

} // namespace rme::quest

#endif // RME_QUEST_PLAYED_LOG_H_
