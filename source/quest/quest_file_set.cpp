//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_file_set.h"

#include "quest/quest_places.h"

#include <algorithm>
#include <array>
#include <expected>
#include <filesystem>
#include <format>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>
#include <variant>

namespace rme::quest {

	namespace {

		/// The longest name of a player.
		constexpr size_t LONGEST_NAME = 30;
		constexpr size_t LONGEST_TIME = std::string_view("12:00 am").size();
		constexpr const char* COUNTS = "nothing stops this from counting";
		constexpr std::array<uint32_t, 3> COINS = {3031, 3035, 3043};

		bool isAsciiLetterOrDigit(char c) {
			return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
		}

		/// The first character that has no byte in Latin-1. The text is valid UTF-8.
		std::optional<std::string_view> firstBeyondLatin1(std::string_view text) {
			const auto continues = [](char c) { return (static_cast<uint8_t>(c) & 0xC0) == 0x80; };
			const auto start = std::ranges::find_if(text, [](char c) { return static_cast<uint8_t>(c) >= 0xC4; });
			if (start == text.end()) {
				return std::nullopt;
			}
			return std::string_view(start, std::find_if_not(start + 1, text.end(), continues));
		}

		/// Why an NPC would not say the text, or nothing.
		std::optional<std::string> lineMistake(std::string_view text) {
			size_t length = CharacterCount(text).value_or(0);
			for (size_t at = text.find('%'); at < text.size(); at = text.find('%', at + 2)) {
				const char kind = at + 1 < text.size() ? text[at + 1] : 'N';
				if (kind != 'N' && kind != 'T') {
					return "\"%" + std::string(1, kind) + "\" would not be said; only %N, the name, and %T, the time, can stand in a text";
				}
				length += at + 1 == text.size() ? 0 : (kind == 'N' ? LONGEST_NAME : LONGEST_TIME) - 2;
			}
			if (length <= LONGEST_SPOKEN_TEXT) {
				return std::nullopt;
			}
			return std::format("a text can have {} characters, at most {} are said; make two of it", length, LONGEST_SPOKEN_TEXT);
		}

		/// Whether one object can be meant by both.
		bool sameThing(const QuestItem& a, const QuestItem& b) {
			const auto differ = [](const auto& one, const auto& other) { return one && other && *one != *other; };
			return a.id == b.id && !differ(a.key, b.key) && !differ(a.fluid, b.fluid);
		}

		/// The thing a step has or uses by itself, without a tool.
		std::optional<uint32_t> thingAlone(const PlaceStep& step) {
			return step.kind == PlaceStep::Kind::Walk || step.tool ? std::nullopt : std::optional(step.item);
		}

		bool ownsItsPlace(const PlaceStep& step) {
			return step.kind == PlaceStep::Kind::Chest || step.kind == PlaceStep::Kind::Door;
		}

		std::vector<Position> teleportsOf(const PlaceStep& step) {
			std::vector<Position> to;
			if (step.does.teleport) {
				to.push_back(*step.does.teleport);
			}
			if (step.otherwise && step.otherwise->teleport) {
				to.push_back(*step.otherwise->teleport);
			}
			return to;
		}

		/// Every answer the quest gives this NPC, in order.
		std::vector<const QuestAnswer*> answersOf(const QuestFile& quest, std::string_view npc) {
			std::vector<const QuestAnswer*> answers;
			for (const QuestStep& step : quest.steps) {
				const auto* talk = std::get_if<QuestTalk>(&step.what);
				if (talk && SameName(talk->npc, npc)) {
					for (const QuestAnswer& answer : talk->answers) {
						answers.push_back(&answer);
					}
				}
			}
			return answers;
		}

		std::string_view nameOf(const QuestFile& quest, uint32_t number) {
			const auto known = std::ranges::find(quest.numbers, number, &QuestNumber::number);
			return known == quest.numbers.end() ? std::string_view() : known->name;
		}

		/// Things worth coming back for. A second outfit is nothing.
		bool givesThings(const QuestDoes& does) {
			return !does.gives.empty() || does.gives_money > 0 || does.gives_experience > 0 || !does.drops.empty();
		}

		bool takes(const QuestDoes& does) {
			return !does.takes.empty() || does.takes_money > 0;
		}

		/// Whether a player for whom `asks` fits comes to an end with `does`: it sets a number to a value that does not fit, or
		/// counts one that has a highest value.
		bool ends(const QuestAsks& asks, const QuestDoes& does) {
			return std::ranges::any_of(asks.needs, [&](const QuestNeed& need) {
				const bool sets_other = std::ranges::any_of(does.sets, [&](const QuestNumberValue& set) {
					return set.first == need.number && (set.second < need.min || set.second > need.max);
				});
				return sets_other
					|| (need.max < HIGHEST_QUEST_VALUE && std::ranges::contains(does.adds, need.number, &QuestNumberValue::first));
			});
		}

		/// Whether players can have the answer count again and again. What the answers need that ask its question ends it as well,
		/// when all of them do. `all`: those of the NPC.
		bool countsForEver(const QuestAnswer& answer, const std::vector<const QuestAnswer*>& all) {
			if (answer.does.adds.empty() || takes(answer.does) || ends(answer.asks, answer.does)) {
				return false;
			}
			bool is_asked = false;
			for (const QuestAnswer* asker : all) {
				if (answer.after && asker->asks_question == answer.after) {
					is_asked = true;
					if (!ends(asker->asks, answer.does)) {
						return true;
					}
				}
			}
			return !is_asked;
		}

		/// Finds the reasons not to run a quest.
		class MistakeFinder {
		public:
			/// `before`: the quests before it that run.
			MistakeFinder(const QuestFile& quest, const NpcSet& npcs, const ServerLists& lists, std::span<const QuestFile> before) :
				quest_(quest), npcs_(npcs), lists_(lists), before_(before) {}

			std::vector<ReadError> find() {
				checkNumbers();
				for (size_t i = 0; i < quest_.steps.size(); ++i) {
					const QuestStep& step = quest_.steps[i];
					step_ = &step;
					if (const auto* talk = std::get_if<QuestTalk>(&step.what)) {
						checkNpc(*talk);
						for (const QuestAnswer& answer : talk->answers) {
							checkAnswer(talk->npc, answer);
						}
					} else if (const auto* place = std::get_if<PlaceStep>(&step.what)) {
						checkPlace(*place);
						checkNeighbours(*place, i);
					} else {
						checkSets(step.line, std::get<ScriptStep>(step.what).sets);
					}
				}
				return std::move(mistakes_);
			}

		private:
			const QuestFile& quest_;
			const NpcSet& npcs_;
			const ServerLists& lists_;
			std::span<const QuestFile> before_;
			/// Nullptr for a mistake that belongs to no step.
			const QuestStep* step_ = nullptr;
			std::vector<ReadError> mistakes_;

			/// `field`: ReadError::field.
			void report(uint32_t line, std::string text, std::string_view field = {}) {
				mistakes_.push_back({
					.message = step_ ? std::format("step \"{}\": {}", step_->name, text) : std::move(text),
					.line = line,
					.field = std::string(field),
				});
			}

			void checkNumbers() {
				std::vector<QuestNumber> all = quest_.numbers;
				all.append_range(quest_.uses);
				for (size_t i = 0; i < all.size(); ++i) {
					for (const QuestNumber& other : std::span(all).first(i)) {
						if (other.number == all[i].number) {
							report(
								all[i].line,
								std::format("\"{}\" and \"{}\" are the same number, {}", other.name, all[i].name, other.number)
							);
						} else if (other.name == all[i].name) {
							report(all[i].line, std::format("\"{}\" is in \"numbers\" and in \"uses\"", other.name));
						}
					}
				}
				for (const QuestNumber& own : quest_.numbers) {
					const auto has
						= [&](const QuestFile& quest) { return std::ranges::contains(quest.numbers, own.number, &QuestNumber::number); };
					const auto owner = std::ranges::find_if(before_, has);
					if (owner != before_.end()) {
						report(own.line, std::format("the number {} already belongs to \"{}\"", own.number, owner->name));
					}
				}
			}

			void checkNpc(const QuestTalk& talk) {
				const auto index = FindNpc(npcs_, talk.npc);
				if (!index) {
					// Nobody knows who is in a file that cannot be read.
					if (npcs_.problems.empty()) {
						report(step_->line, std::format("there is no NPC \"{}\" in this version", talk.npc), "npc");
					}
					return;
				}
				const NpcScript& npc = npcs_.npcs[*index];
				if (!npc.has_dialogue) {
					report(step_->line, std::format("{} has no talk that a quest could join", talk.npc), "npc");
				} else if (!npc.rules.empty()
						   && std::ranges::contains(npc.rules[0].actions, NpcAction::Kind::RepeatPrevious, &NpcAction::kind)) {
					// It does nothing today, but would repeat the quest answer put before it.
					report(step_->line, std::format("the first rule of {} is repeatPrevious, no quest can join it", talk.npc), "npc");
				}
			}

			void checkSets(uint32_t line, const std::vector<QuestNumberValue>& sets, std::string_view field = "sets") {
				for (const auto& [number, value] : sets) {
					const auto only_used = std::ranges::find(quest_.uses, number, &QuestNumber::number);
					if (only_used != quest_.uses.end()) {
						report(line, std::format("\"{}\" is only in \"uses\" and cannot be set", only_used->name), field);
					}
				}
			}

			void checkAdds(uint32_t line, const QuestDoes& does) {
				checkSets(line, does.adds, "adds");
				for (const uint32_t number : does.adds | std::views::keys) {
					if (std::ranges::contains(does.sets, number, &QuestNumberValue::first)) {
						report(line, std::format("\"{}\" is in \"sets\" and in \"adds\"", nameOf(quest_, number)), "adds");
					}
				}
			}

			void checkOutfit(const QuestDoes& does) {
				if (does.gives_outfit) {
					for (std::string& mistake : OutfitMistakes(*does.gives_outfit, lists_.outfits)) {
						report(does.gives_outfit->line, std::move(mistake), "gives_outfit");
					}
				}
			}

			void checkAnswer(const std::string& npc, const QuestAnswer& answer) {
				for (const std::string& word : answer.words) {
					if (!isAsciiLetterOrDigit(word.front())) {
						report(answer.line, std::format("the word \"{}\" must start with a letter from a to z or a digit", word), "words");
					} else if (firstBeyondLatin1(word)) {
						report(answer.line, std::format("no player can type the word \"{}\"", word), "words");
					}
				}
				if (answer.after && !std::ranges::contains(answersOf(quest_, npc), answer.after, &QuestAnswer::asks_question)) {
					report(answer.line, std::format("{} never asks \"{}\"", npc, *answer.after), "after");
				}
				for (const std::string& text : answer.does.says) {
					if (auto mistake = lineMistake(text)) {
						report(answer.line, std::move(*mistake), "says");
					}
				}
				checkSets(answer.line, answer.does.sets);
				checkAdds(answer.line, answer.does);
				if (answer.asks_question && (answer.does.teleport || answer.ends)) {
					report(answer.line, "\"asks\" does not go with \"ends\" or \"teleport\", which end the talk", "asks");
				}
				checkOutfit(answer.does);
				checkGoods(answer.line, answer.asks, answer.does);
			}

			void checkPlace(const PlaceStep& place) {
				checkSets(step_->line, place.does.sets);
				checkAdds(step_->line, place.does);
				if (place.once) {
					checkSets(step_->line, {{*place.once, 1}}, "once");
					for (const auto& [field, values] : {std::pair("sets", &place.does.sets), std::pair("adds", &place.does.adds)}) {
						if (std::ranges::contains(*values, *place.once, &QuestNumberValue::first)) {
							report(
								step_->line,
								std::format("\"{}\" is in \"once\" and in \"{}\"", nameOf(quest_, *place.once), field),
								std::string_view(field) == "adds" ? "adds" : "once"
							);
						}
					}
				}
				checkOutfit(place.does);
				checkGoods(step_->line, place.asks, place.does);
			}

			/// Compares a place with those of the steps before it, also of other quests.
			void checkNeighbours(const PlaceStep& place, size_t index) {
				const auto same_thing = [&](const PlaceStep& other) {
					const auto thing = thingAlone(place);
					return thing && other.at == place.at && thingAlone(other) == thing;
				};
				const std::string what = std::format("the item {} at {}", place.item, PositionText(place.at));
				std::vector<const PlaceStep*> earlier;
				std::string clash;
				for (const QuestFile& quest : before_) {
					for (const QuestStep& step : quest.steps) {
						const auto* other = std::get_if<PlaceStep>(&step.what);
						if (!other) {
							continue;
						}
						earlier.push_back(other);
						if (clash.empty() && same_thing(*other) && (ownsItsPlace(place) || ownsItsPlace(*other))) {
							clash = std::format("{} already belongs to \"{}\"", what, quest.name);
						}
					}
				}
				for (const QuestStep& step : std::span(quest_.steps).first(index)) {
					const auto* other = std::get_if<PlaceStep>(&step.what);
					if (!other) {
						continue;
					}
					earlier.push_back(other);
					if (clash.empty() && same_thing(*other) && place.kind != other->kind) {
						clash = std::format("{} is already used in another way, in the step \"{}\"", what, step.name);
					}
				}
				if (!clash.empty()) {
					report(step_->line, std::move(clash), "at");
				}
				checkTeleports(place, earlier);
			}

			/// A player must not come from one walk step onto another.
			void checkTeleports(const PlaceStep& place, const std::vector<const PlaceStep*>& earlier) {
				if (place.kind != PlaceStep::Kind::Walk) {
					return;
				}
				/// With the field of this step that has to do with it.
				std::vector<std::pair<Position, std::string_view>> circles;
				const auto compare = [&](const PlaceStep& from, const PlaceStep& onto) {
					for (const Position& to : teleportsOf(from)) {
						if (to == onto.at && !std::ranges::contains(circles, to, &std::pair<Position, std::string_view>::first)) {
							circles.emplace_back(
								to,
								&from != &place                 ? "at"
									: to == place.does.teleport ? "teleport"
																: "otherwise.teleport"
							);
						}
					}
				};
				for (const PlaceStep* other : earlier) {
					if (other->kind == PlaceStep::Kind::Walk) {
						compare(place, *other);
						compare(*other, place);
					}
				}
				compare(place, place);
				for (const auto& [to, field] : circles) {
					report(step_->line, std::format("the teleport to {} leads onto a walk step", PositionText(to)), field);
				}
			}

			void checkGoods(uint32_t line, const QuestAsks& asks, const QuestDoes& does) {
				const std::vector<QuestItem>& has = asks.has;
				const auto report_twice = [&](uint32_t item) {
					report(line, std::format("the item {} is kept and taken, it would count twice", item), "takes");
				};
				const auto is_counted_money
					= [&](const QuestItem& item) { return does.takes_money > 0 && std::ranges::contains(COINS, item.id); };
				for (const QuestItem& item : has) {
					const bool taken = std::ranges::any_of(does.takes, [&](const QuestItem& other) { return sameThing(other, item); });
					if (taken || is_counted_money(item)) {
						report_twice(item.id);
					}
				}
				for (size_t i = 0; i < asks.wears.size(); ++i) {
					const uint32_t item = asks.wears[i];
					if (std::ranges::contains(does.takes, item, &QuestItem::id)) {
						report_twice(item);
					}
					if (std::ranges::contains(std::span(asks.wears).first(i), item)) {
						report(line, std::format("the item {} is worn twice", item), "wears");
					} else if (auto mistake = WornMistake(asks.wears, i, lists_.items)) {
						report(line, std::move(*mistake), "wears");
					}
				}
				for (size_t i = 0; i < does.takes.size(); ++i) {
					const QuestItem& item = does.takes[i];
					if (is_counted_money(item)) {
						report(line, "\"takes\" has coins next to \"takes_money\", they would count twice", "takes");
					}
					const auto in_doubt = [&](const QuestItem& other) {
						return other.id == item.id
							&& (other.key.has_value() != item.key.has_value() || other.fluid.has_value() != item.fluid.has_value());
					};
					if (std::ranges::any_of(std::span(does.takes).first(i), in_doubt)) {
						report(line, std::format("\"takes\" has the item {} with and without \"key\" or \"fluid\"", item.id), "takes");
					}
				}
				for (const std::vector<QuestItem>* items : {&does.takes, &has}) {
					for (const QuestItem& item : *items) {
						if (item.text || !item.inside.empty() || item.charges) {
							report(item.line, "\"text\", \"charges\" and \"inside\" are only for items that are given");
						}
					}
				}
			}
		};

		/// Finds what looks wrong in a quest that can run.
		class NoteFinder {
		public:
			NoteFinder(const QuestFile& quest, const NpcSet& npcs, const ServerOutfits& outfits, const ServerFiles& files) :
				quest_(quest), npcs_(npcs), outfits_(outfits), files_(files) {}

			std::vector<QuestFileNote> find() {
				for (const QuestStep& step : quest_.steps) {
					step_ = &step;
					if (const auto* talk = std::get_if<QuestTalk>(&step.what)) {
						checkTalk(*talk);
					} else if (const auto* place = std::get_if<PlaceStep>(&step.what)) {
						checkPlace(*place);
					} else {
						checkScript(std::get<ScriptStep>(step.what));
					}
				}
				step_ = nullptr;
				if (quest_.log) {
					checkText(quest_.log->line, quest_.name);
					for (const QuestMission& mission : quest_.log->missions) {
						checkText(mission.line, mission.name);
						for (const auto& [value, text] : mission.texts) {
							checkText(mission.line, text);
						}
					}
				}
				return std::move(notes_);
			}

		private:
			const QuestFile& quest_;
			const NpcSet& npcs_;
			const ServerOutfits& outfits_;
			const ServerFiles& files_;
			const QuestStep* step_ = nullptr;
			std::vector<QuestFileNote> notes_;
			/// The NPCs with a note about themselves.
			std::vector<std::string> noted_npcs_;

			/// `field`: QuestFileNote::field.
			void note(uint32_t line, std::string text, std::string_view field = {}) {
				notes_.push_back(
					{.file = quest_.file,
					 .line = line,
					 .step = step_ ? step_->name : "",
					 .text = std::move(text),
					 .field = std::string(field)}
				);
			}

			/// Once for the whole quest, at its first step with that NPC.
			void noteNpc(const std::string& npc, std::string text, bool unread) {
				if (std::ranges::none_of(noted_npcs_, [&](const std::string& noted) { return SameName(noted, npc); })) {
					noted_npcs_.push_back(npc);
					notes_.push_back(
						{.file = quest_.file, .line = step_->line, .step = {}, .text = std::move(text), .field = {}, .unread = unread}
					);
				}
			}

			void checkText(uint32_t line, std::string_view text) {
				if (const auto strange = firstBeyondLatin1(text)) {
					note(line, std::format("the client cannot show \"{}\", players see a ?", *strange));
				}
			}

			void checkTalk(const QuestTalk& talk) {
				const auto npc = FindNpc(npcs_, talk.npc);
				if (!npc) {
					// The server refuses a quest without its NPC, so this counts as a mistake until somebody has looked.
					noteNpc(talk.npc, std::format("the NPC \"{}\" was not found, but not every NPC file can be read", talk.npc), false);
				} else if (npcs_.npcs[*npc].rules.empty() && !npcs_.npcs[*npc].unreadable.empty()) {
					noteNpc(
						talk.npc,
						std::format("{} has more answers in a script that cannot be read, they are not shown", talk.npc),
						true
					);
				}
				const std::vector<const QuestAnswer*> all = answersOf(quest_, talk.npc);
				for (const QuestAnswer& answer : talk.answers) {
					checkLogTexts(answer.line, answer.does.sets);
					checkOutfit(answer.does);
					if (countsForEver(answer, all)) {
						note(answer.line, COUNTS, "adds");
					}
					if (answer.asks_question && !std::ranges::contains(all, answer.asks_question, &QuestAnswer::after)) {
						note(answer.line, std::format("nobody can answer the question \"{}\"", *answer.asks_question));
					}
					for (const std::string& text : answer.does.says) {
						checkText(answer.line, text);
					}
				}
			}

			void checkPlace(const PlaceStep& place) {
				checkLogTexts(step_->line, place.does.sets);
				if (place.once) {
					checkLogTexts(step_->line, {{*place.once, 1}});
				} else if (!takes(place.does) && !ends(place.asks, place.does)) {
					if (givesThings(place.does)) {
						note(step_->line, "players can repeat this step and get its things every time");
					}
					if (!place.does.adds.empty()) {
						note(step_->line, COUNTS, "adds");
					}
				}
				checkOutfit(place.does);
				for (const std::string& text : place.does.says) {
					checkText(step_->line, text);
				}
				if (place.otherwise && place.otherwise->says) {
					checkText(step_->line, *place.otherwise->says);
				}
			}

			void checkScript(const ScriptStep& script) {
				checkLogTexts(step_->line, script.sets);
				if (!files_.lua_files.contains(ScriptPath(script))) {
					note(step_->line, std::format("there is no script {}", script.file));
				}
			}

			void checkOutfit(const QuestDoes& does) {
				if (does.gives_outfit) {
					if (auto warning = OutfitWarning(*does.gives_outfit, outfits_)) {
						note(does.gives_outfit->line, std::move(*warning), "gives_outfit");
					}
				}
			}

			/// Values between the first and the last text of a mission that have none themselves: the log goes on with the
			/// text before. Outside of the two the mission has not begun or is over.
			void checkLogTexts(uint32_t line, const std::vector<QuestNumberValue>& sets) {
				if (!quest_.log) {
					return;
				}
				for (const QuestMission& mission : quest_.log->missions) {
					for (const auto& [number, value] : sets) {
						if (number != mission.number || mission.texts.contains(value) || value < mission.texts.begin()->first
							|| value > mission.texts.rbegin()->first) {
							continue;
						}
						note(
							line,
							std::format(
								"the log has no text for \"{}\" = {}, in the mission \"{}\"",
								nameOf(quest_, number),
								value,
								mission.name
							)
						);
					}
				}
			}
		};

		/// One quest that can run, or its mistakes.
		std::expected<QuestFile, std::vector<ReadError>> readOne(
			const ServerFile& file,
			const ReadFile& read,
			const NpcSet& npcs,
			const ServerLists& lists,
			std::span<const QuestFile> before
		) {
			const auto text = read(file.path);
			if (!text) {
				return std::unexpected(std::vector{ReadError{.message = "the file cannot be read", .line = 1}});
			}
			auto quest = ReadQuestFile(*text);
			if (quest) {
				std::vector<ReadError> mistakes = MistakeFinder(*quest, npcs, lists, before).find();
				if (!mistakes.empty()) {
					return std::unexpected(std::move(mistakes));
				}
			}
			return quest;
		}

	} // namespace

	std::string ScriptPath(const ScriptStep& script) {
		return std::filesystem::path(script.file).lexically_normal().generic_string();
	}

	NpcSet FirstRules(const NpcSet& npcs) {
		NpcSet first;
		first.files = npcs.files;
		first.problems = npcs.problems;
		for (const NpcScript& npc : npcs.npcs) {
			const auto own = std::ranges::find_if(npc.rules, [](const NpcRule& rule) { return !rule.of_file; });
			first.npcs.push_back({
				.name = npc.name,
				.file = npc.file,
				.has_dialogue = npc.has_dialogue,
				.rules = own == npc.rules.end() ? std::vector<NpcRule>() : std::vector{*own},
				.catalogs = {},
				.unreadable = npc.unreadable,
			});
		}
		return first;
	}

	QuestFileSet
	ReadQuestFiles(const ServerFiles& files, const ReadFile& read, const NpcSet& npcs, const ServerLists& lists, std::stop_token stop) {
		QuestFileSet set;
		set.files = files.quests;
		for (uint32_t file = 0; file < set.files.size() && !stop.stop_requested(); ++file) {
			auto quest = readOne(set.files[file], read, npcs, lists, set.quests);
			if (!quest) {
				for (ReadError& mistake : quest.error()) {
					mistake.message += LEFT_OUT;
					set.problems.push_back({.file = file, .error = std::move(mistake)});
				}
				continue;
			}
			quest->file = file;
			set.notes.append_range(NoteFinder(*quest, npcs, lists.outfits, files).find());
			set.quests.push_back(std::move(*quest));
		}
		return set;
	}

} // namespace rme::quest
