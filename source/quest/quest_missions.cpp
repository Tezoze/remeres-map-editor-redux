//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_missions.h"

#include <compare>
#include <optional>
#include <vector>

namespace rme::quest {

	namespace {

		enum class Kind : uint8_t {
			/// The mission has a text for the value, and it was going on before, or goes on after it.
			InIt,
			/// The value is the first one it has a text for, or the last one.
			AtItsEdge,
			/// Its next text is above the value.
			Before,
			/// All its texts are below.
			After,
		};

		/// How well a value fits to a mission. Lower is better.
		struct Match {
			Kind kind = Kind::InIt;
			int64_t distance = 0;
			uint32_t mission = 0;
			auto operator<=>(const Match&) const = default;
		};

		class MissionFinder {
		public:
			explicit MissionFinder(const std::vector<QuestMission>& missions) : missions_(missions) {}

			[[nodiscard]] std::optional<uint32_t> missionOf(const Step& step) const {
				std::optional<Match> best;
				for (const auto& [number, value] : step.sets) {
					if (value) {
						tryAll(number, *value, true, best);
					}
				}
				if (!best) {
					for (const auto& [number, amount] : step.adds) {
						tryCounted(step, number, amount, best);
					}
				}
				for (const std::vector<NumberTest>* tests : {&step.needs, &step.needs_before}) {
					if (best) {
						break;
					}
					for (const NumberTest& test : *tests) {
						if (test.compare == Compare::Equal || test.compare == Compare::GreaterEqual) {
							tryAll(test.number, test.value, false, best);
						}
					}
				}
				return best ? std::optional(best->mission) : std::nullopt;
			}

		private:
			const std::vector<QuestMission>& missions_;

			/// By the value it reaches, or the only mission with this number.
			void tryCounted(const Step& step, uint32_t number, int64_t amount, std::optional<Match>& best) const {
				if (const auto from = valueBefore(step, number)) {
					tryAll(number, *from + amount, true, best);
				} else if (std::ranges::count(missions_, number, &QuestMission::number) == 1) {
					const auto only = std::ranges::find(missions_, number, &QuestMission::number);
					const Match match{.kind = Kind::InIt, .distance = 0, .mission = static_cast<uint32_t>(only - missions_.begin())};
					best = best ? std::min(*best, match) : match;
				}
			}

			/// The least value that fits all the step asks for, else the greatest.
			static std::optional<int64_t> valueBefore(const Step& step, uint32_t number) {
				std::optional<int64_t> least;
				std::optional<int64_t> greatest;
				for (const std::vector<NumberTest>* tests : {&step.needs, &step.needs_before}) {
					for (const NumberTest& test : *tests) {
						if (test.number == number && (test.compare == Compare::Equal || test.compare == Compare::GreaterEqual)) {
							least = std::max(least.value_or(test.value), test.value);
						} else if (test.number == number && test.compare == Compare::LessEqual) {
							greatest = std::min(greatest.value_or(test.value), test.value);
						}
					}
				}
				return least ? least : greatest;
			}

			/// `sets`: a value that is set ends the mission before rather than beginning the next one.
			/// One that is needed is the other way round.
			void tryAll(uint32_t number, int64_t value, bool sets, std::optional<Match>& best) const {
				for (uint32_t i = 0; i < missions_.size(); ++i) {
					const std::map<int64_t, std::string>& texts = missions_[i].texts;
					if (missions_[i].number != number || texts.empty()) {
						continue;
					}
					Match match{.kind = Kind::InIt, .distance = 0, .mission = i};
					const auto text = texts.lower_bound(value);
					if (text == texts.end()) {
						match.kind = Kind::After;
						match.distance = value - texts.rbegin()->first;
					} else if (text->first != value) {
						match.kind = Kind::Before;
						match.distance = text->first - value;
					} else if (value == (sets ? texts.begin()->first : texts.rbegin()->first)) {
						match.kind = Kind::AtItsEdge;
					}
					if (!best || match < *best) {
						best = match;
					}
				}
			}
		};

	} // namespace

	std::map<uint32_t, uint32_t> MissionsOfSteps(const QuestBook& book, const Quest& quest) {
		std::map<uint32_t, uint32_t> missions;
		if (!quest.file || !book.quest_files.quests[*quest.file].log) {
			return missions;
		}
		const MissionFinder finder(book.quest_files.quests[*quest.file].log->missions);
		std::optional<uint32_t> last;
		for (const uint32_t index : quest.steps) {
			const Step& step = book.steps[index];
			std::optional<uint32_t> mission = finder.missionOf(step);
			if (!mission && step.sets.empty()) {
				mission = last;
			}
			if (mission) {
				missions.emplace(index, *mission);
				last = mission;
			}
		}
		return missions;
	}

} // namespace rme::quest
