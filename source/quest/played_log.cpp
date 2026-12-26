//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/played_log.h"

#include "quest/log_text.h"
#include "quest/quest_file.h"

#include <algorithm>
#include <iterator>
#include <string_view>

namespace rme::quest {

	std::optional<PlayedLog> PlayedLogOf(const QuestFile& quest, const std::map<uint32_t, int64_t>& numbers) {
		if (!quest.log) {
			return std::nullopt;
		}
		const auto value_of = [&](uint32_t number) {
			const auto known = numbers.find(number);
			return known == numbers.end() ? std::nullopt : std::optional(known->second);
		};
		const auto value_called = [&](std::string_view name) -> std::optional<int64_t> {
			for (const std::vector<QuestNumber>* known : {&quest.numbers, &quest.uses}) {
				if (const auto number = std::ranges::find(*known, name, &QuestNumber::name); number != known->end()) {
					return value_of(number->number);
				}
			}
			return std::nullopt;
		};

		PlayedLog log{.name = quest.name, .completed = false, .missions = {}};
		for (const QuestMission& mission : quest.log->missions) {
			const auto value = value_of(mission.number);
			const auto after = value ? mission.texts.upper_bound(*value) : mission.texts.begin();
			if (after != mission.texts.begin()) {
				log.missions.push_back({
					.name = mission.name,
					.text = FilledLogText(std::prev(after)->second, value_called),
					.completed = after == mission.texts.end(),
				});
			}
		}
		const auto& starts = quest.log->starts;
		if (starts ? value_of(starts->first).value_or(0) < starts->second : log.missions.empty()) {
			return std::nullopt;
		}
		const auto completed = std::ranges::count(log.missions, true, &PlayedMission::completed);
		log.completed = quest.log->one_completes ? completed > 0 : completed == std::ssize(quest.log->missions);
		return log;
	}

} // namespace rme::quest
