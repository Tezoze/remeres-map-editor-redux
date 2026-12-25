//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/answer_titles.h"

#include "quest/quest_form.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <limits>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace rme::quest {

	namespace {

		constexpr size_t MOST_SHOWN = 2;

		/// One thing that an answer asks for.
		struct Condition {
			enum class Kind : uint8_t { Need, Level, Premium, Has, Wears, Takes, TakesMoney };
			Kind kind;
			std::variant<int64_t, QuestNeed, QuestItem> what;
			bool operator==(const Condition&) const = default;
		};
		using Conditions = std::vector<Condition>;

		std::string wordsOf(const QuestAnswer& answer) {
			std::string words;
			for (const std::string& word : answer.words) {
				words += (words.empty() ? "" : ", ") + (word.ends_with('$') ? word.substr(0, word.size() - 1) : word);
			}
			return words;
		}

		/// In the order of the form; the rows of one field by their numbers, because their order means nothing.
		Conditions conditionsOf(const QuestAnswer& answer) {
			using Kind = Condition::Kind;
			Conditions all;
			const auto add_items = [&all](Kind kind, std::vector<QuestItem> items) {
				std::ranges::stable_sort(items, {}, &QuestItem::id);
				for (QuestItem& item : items) {
					all.push_back({kind, std::move(item)});
				}
			};
			std::vector<QuestNeed> needs = answer.asks.needs;
			std::ranges::stable_sort(needs, {}, &QuestNeed::number);
			for (const QuestNeed& need : needs) {
				all.push_back({Kind::Need, need});
			}
			if (answer.asks.level) {
				all.push_back({Kind::Level, *answer.asks.level});
			}
			if (answer.asks.premium) {
				all.push_back({Kind::Premium, int64_t{1}});
			}
			add_items(Kind::Has, answer.asks.has);
			std::vector<QuestItem> worn(answer.asks.wears.size());
			std::ranges::transform(answer.asks.wears, worn.begin(), [](uint32_t id) {
				QuestItem item;
				item.id = id;
				return item;
			});
			add_items(Kind::Wears, std::move(worn));
			add_items(Kind::Takes, answer.does.takes);
			if (answer.does.takes_money != 0) {
				all.push_back({Kind::TakesMoney, answer.does.takes_money});
			}
			return all;
		}

		/// `all` without `some`; one in `some` takes away one in `all`.
		Conditions without(Conditions all, const Conditions& some) {
			for (const Condition& one : some) {
				if (const auto found = std::ranges::find(all, one); found != all.end()) {
					all.erase(found);
				}
			}
			return all;
		}

		class Describer {
		public:
			/// `twins` are the conditions of all answers that look the same.
			Describer(const QuestFile& quest, const ServerItems& items, std::span<const Conditions> twins) :
				quest_(quest), items_(items), twins_(twins) {}

			[[nodiscard]] std::string describe(const Conditions& conditions, size_t most) const {
				std::string text;
				for (size_t i = 0; i < conditions.size(); ++i) {
					text += i == 0 ? "" : ", ";
					if (i == most) {
						return text + "...";
					}
					text += describe(conditions[i]);
				}
				return text.empty() ? "otherwise" : text;
			}

		private:
			const QuestFile& quest_;
			const ServerItems& items_;
			std::span<const Conditions> twins_;

			[[nodiscard]] std::string describe(const Condition& condition) const {
				using Kind = Condition::Kind;
				switch (condition.kind) {
					case Kind::Need:
						return describe(std::get<QuestNeed>(condition.what));
					case Kind::Level:
						return std::format("level {}", std::get<int64_t>(condition.what));
					case Kind::Premium:
						return "premium";
					case Kind::Has:
						return "has " + describe(std::get<QuestItem>(condition.what));
					case Kind::Wears:
						return "wears " + describe(std::get<QuestItem>(condition.what));
					case Kind::Takes:
						return "takes " + describe(std::get<QuestItem>(condition.what));
					case Kind::TakesMoney:
						return std::format("takes {} gold", std::get<int64_t>(condition.what));
				}
				return {};
			}

			[[nodiscard]] std::string describe(const QuestNeed& need) const {
				const std::string number = numberName(need.number);
				if (need.min == need.max) {
					return std::format("{} = {}", number, need.min);
				}
				if (need.max == std::numeric_limits<int32_t>::max()) {
					return std::format("{} {} or more", number, need.min);
				}
				return std::format("{} {} to {}", number, need.min, need.max);
			}

			[[nodiscard]] std::string describe(const QuestItem& item) const {
				const std::string name = itemName(item.id);
				std::string text = item.count == 1 ? name : std::format("{} x {}", item.count, name);
				if (hasNamesake(item.id, name)) {
					text += std::format(" ({})", item.id);
				}
				const std::string details = DetailsOf(item);
				return details.empty() ? text : std::format("{} ({})", text, details);
			}

			[[nodiscard]] std::string numberName(uint32_t number) const {
				for (const std::vector<QuestNumber>* numbers : {&quest_.numbers, &quest_.uses}) {
					if (const auto found = std::ranges::find(*numbers, number, &QuestNumber::number); found != numbers->end()) {
						return found->name;
					}
				}
				return std::to_string(number);
			}

			[[nodiscard]] std::string itemName(uint32_t id) const {
				const auto item = items_.items.find(id);
				return item == items_.items.end() || item->second.name.empty() ? std::format("item {}", id) : item->second.name;
			}

			/// Whether one of the twins asks for another item with this name.
			[[nodiscard]] bool hasNamesake(uint32_t id, std::string_view name) const {
				return std::ranges::any_of(twins_, [&](const Conditions& conditions) {
					return std::ranges::any_of(conditions, [&](const Condition& condition) {
						const auto* item = std::get_if<QuestItem>(&condition.what);
						return item && item->id != id && itemName(item->id) == name;
					});
				});
			}
		};

		/// What answers[at] asks for and not all of those that look the same. Empty when there are none, or nothing differs.
		std::string differenceOf(const QuestFile& quest, std::span<const QuestAnswer> answers, size_t at, const ServerItems& items) {
			const std::string words = wordsOf(answers[at]);
			std::vector<Conditions> twins;
			size_t own = 0;
			for (size_t i = 0; i < answers.size(); ++i) {
				if (i == at) {
					own = twins.size();
				}
				if (answers[i].after == answers[at].after && wordsOf(answers[i]) == words) {
					twins.push_back(conditionsOf(answers[i]));
				}
			}
			Conditions shared = twins.front();
			for (const Conditions& twin : twins) {
				shared = without(shared, without(shared, twin));
			}
			for (Conditions& twin : twins) {
				twin = without(std::move(twin), shared);
			}
			if (std::ranges::all_of(twins, &Conditions::empty)) {
				return {};
			}
			const Describer describer(quest, items, twins);
			const std::string brief = describer.describe(twins[own], MOST_SHOWN);
			const bool is_enough = std::ranges::none_of(twins, [&](const Conditions& twin) {
				return twin != twins[own] && describer.describe(twin, MOST_SHOWN) == brief;
			});
			return is_enough ? brief : describer.describe(twins[own], twins[own].size());
		}

	} // namespace

	std::string AnswerTitle(const QuestFile& quest, uint32_t step, uint32_t answer, const ServerItems& items) {
		const std::vector<QuestAnswer>& answers = std::get<QuestTalk>(quest.steps.at(step).what).answers;
		const QuestAnswer& own = answers.at(answer);
		std::string title = wordsOf(own);
		if (title.empty()) {
			title = "(no words)";
		} else if (const std::string difference = differenceOf(quest, answers, answer, items); !difference.empty()) {
			title += std::format(" [{}]", difference);
		}
		return own.after ? std::format("{} (after \"{}\")", title, *own.after) : title;
	}

} // namespace rme::quest
