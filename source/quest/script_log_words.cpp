//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/script_log_words.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <vector>

namespace rme::quest {

	namespace {

		constexpr const char* COMPUTED_NAME = "name worked out by a script";

		std::string startText(const ScriptLog& log) {
			if (log.decides_itself || log.number.computed || (log.number.value && log.from.computed)) {
				return "a script decides when it is in the log";
			}
			return log.number.value ? std::format("in the log from {} = {} on", *log.number.value, log.from.value.value_or(0))
									: "in the log as soon as one of its missions is";
		}

		std::string rangeText(const ScriptMission& mission) {
			if (mission.number.computed) {
				return "its quest number is worked out by a script";
			}
			if (!mission.number.value) {
				return "without a quest number";
			}
			const int64_t number = *mission.number.value;
			if (mission.from.computed || mission.to.computed) {
				return std::format("{}, its values are worked out by a script", number);
			}
			const int64_t from = mission.from.value.value_or(0);
			if (!mission.to.value) {
				return std::format("{} from {} on", number, from);
			}
			return mission.completed_beyond ? std::format("{} from {} on, completed from {} on", number, from, *mission.to.value)
											: std::format("{} from {} to {}", number, from, *mission.to.value);
		}

		void addMission(const ScriptMission& mission, std::vector<std::string>& lines) {
			const std::string unknown = mission.has_name ? std::format("with a {}", COMPUTED_NAME) : "without a name";
			const std::string name = mission.name ? std::format("\"{}\"", *mission.name) : unknown;
			lines.push_back(std::format("mission {}: {}", name, rangeText(mission)));
			if (mission.decides_itself) {
				lines.emplace_back("    a script decides when it begins or ends");
			}
			for (const auto& [from, text] : mission.texts) {
				lines.push_back(std::format("    {}: \"{}\"", from, text));
			}
			if (mission.text == ScriptMission::Text::Computed) {
				lines.emplace_back(
					mission.texts.empty() ? "    the text is worked out by a script" : "    other texts are worked out by a script"
				);
			} else if (mission.text == ScriptMission::Text::Missing) {
				lines.emplace_back("    without a text");
			} else if (mission.texts.empty()) {
				lines.push_back(std::format("    \"{}\"", mission.fixed));
			}
		}

	} // namespace

	std::string ScriptLogTitle(const ScriptLog& log) {
		return std::format("Quest log: {}", log.name.value_or(COMPUTED_NAME));
	}

	std::string SearchText(const ScriptLog& log) {
		std::string text = log.name.value_or("");
		const auto add_number = [&](const LogNumber& number) {
			if (number.value) {
				text += std::format("\n{}", *number.value);
			}
		};
		add_number(log.number);
		for (const ScriptMission& mission : log.missions) {
			text += "\n" + mission.name.value_or("");
			add_number(mission.number);
		}
		std::ranges::transform(text, text.begin(), [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
		return text;
	}

	StepText DescribeScriptLog(const QuestBook& book, size_t index) {
		const ScriptLog& log = book.script_logs.logs[index];
		StepText text{
			.title = ScriptLogTitle(log),
			.lines = {"made by a script, only shown here", startText(log)},
			.source = SourceIn(book.script_logs.files, log.where),
			.shared_with = {},
		};
		for (const ScriptMission& mission : log.missions) {
			addMission(mission, text.lines);
		}
		if (log.has_more) {
			text.lines.emplace_back("a script may add or change missions, which cannot be read here");
		} else if (std::ranges::any_of(log.missions, [](const ScriptMission& mission) {
					   return !mission.has_name || mission.text == ScriptMission::Text::Missing;
				   })) {
			text.lines.emplace_back("the server leaves it out, because a mission has no name or no text");
		}
		return text;
	}

} // namespace rme::quest
