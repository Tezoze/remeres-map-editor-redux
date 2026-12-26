//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_LOG_TEXT_H_
#define RME_QUEST_LOG_TEXT_H_

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// In the texts of a quest log "{rats}" stands for the value of the quest number "rats".
namespace rme::quest {

	/// The names between braces, in order and as often as they stand there.
	[[nodiscard]] std::vector<std::string_view> NamesInLogText(std::string_view text);
	/// A "{" without a "}".
	[[nodiscard]] bool HasOpenBrace(std::string_view text);
	/// With the longest number for each {name}: what the client must have room for.
	[[nodiscard]] std::string LongestLogText(std::string_view text);
	/// `value_of` is asked for each name. What it does not know, and what is below 0, is 0.
	[[nodiscard]] std::string
	FilledLogText(std::string_view text, const std::function<std::optional<int64_t>(std::string_view name)>& value_of);
	/// {from} becomes {to}. Everything else stays as it is.
	[[nodiscard]] std::string WithNameInLogText(std::string_view text, std::string_view from, std::string_view to);

} // namespace rme::quest

#endif // RME_QUEST_LOG_TEXT_H_
