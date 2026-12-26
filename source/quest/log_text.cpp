//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/log_text.h"

#include "quest/quest_file.h"

#include <algorithm>

namespace rme::quest {

	namespace {

		struct Cut {
			std::string_view before;
			/// Nothing when the "}" is missing.
			std::optional<std::string_view> name;
			std::string_view after;
		};

		/// At the first "{", as `count_in` of the server does it.
		std::optional<Cut> cutAtName(std::string_view text) {
			const size_t open = text.find('{');
			if (open == std::string_view::npos) {
				return std::nullopt;
			}
			Cut cut{.before = text.substr(0, open), .name = {}, .after = {}};
			const std::string_view rest = text.substr(open + 1);
			if (const size_t close = rest.find('}'); close != std::string_view::npos) {
				cut.name = rest.substr(0, close);
				cut.after = rest.substr(close + 1);
			}
			return cut;
		}

		/// `number_for` gets the name, or nothing when the "}" is missing.
		std::string replaced(std::string_view text, const auto& number_for) {
			std::string all;
			while (const auto cut = cutAtName(text)) {
				all += cut->before;
				all += std::to_string(number_for(cut->name));
				text = cut->after;
			}
			all += text;
			return all;
		}

	} // namespace

	std::vector<std::string_view> NamesInLogText(std::string_view text) {
		std::vector<std::string_view> names;
		while (const auto cut = cutAtName(text)) {
			if (cut->name) {
				names.push_back(*cut->name);
			}
			text = cut->after;
		}
		return names;
	}

	bool HasOpenBrace(std::string_view text) {
		while (const auto cut = cutAtName(text)) {
			if (!cut->name) {
				return true;
			}
			text = cut->after;
		}
		return false;
	}

	std::string LongestLogText(std::string_view text) {
		return replaced(text, [](const std::optional<std::string_view>&) { return HIGHEST_QUEST_VALUE; });
	}

	std::string FilledLogText(std::string_view text, const std::function<std::optional<int64_t>(std::string_view name)>& value_of) {
		return replaced(text, [&](const std::optional<std::string_view>& name) {
			return std::max<int64_t>(name ? value_of(*name).value_or(0) : 0, 0);
		});
	}

	std::string WithNameInLogText(std::string_view text, std::string_view from, std::string_view to) {
		std::string all;
		while (const auto cut = cutAtName(text)) {
			if (!cut->name) {
				break;
			}
			all += cut->before;
			all += '{';
			all += *cut->name == from ? to : *cut->name;
			all += '}';
			text = cut->after;
		}
		all += text;
		return all;
	}

} // namespace rme::quest
