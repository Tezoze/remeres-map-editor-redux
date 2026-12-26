//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_file_words.h"

#include <format>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <variant>

namespace rme::quest {

	namespace {

		std::string placeText(const PlaceStep& place, const ItemName& item_name) {
			const std::string at = PositionText(place.at);
			switch (place.kind) {
				case PlaceStep::Kind::Use:
					return place.tool ? std::format("use {} on {} at {}", item_name(*place.tool), item_name(place.item), at)
									  : std::format("use {} at {}", item_name(place.item), at);
				case PlaceStep::Kind::Chest:
					return std::format("open {} at {}", item_name(place.item), at);
				case PlaceStep::Kind::Door:
					return std::format("go through {} at {}", item_name(place.item), at);
				case PlaceStep::Kind::Walk:
					return "walk to " + at;
			}
			return "";
		}

		std::string saysText(std::string_view text) {
			return std::format("says \"{}\"", text);
		}

		std::string bringsText(const Position& to) {
			return "brings the player to " + PositionText(to);
		}

		void addAsked(FileStepText& text, const QuestAsks& asks, const ItemName& item_name) {
			if (asks.level) {
				text.needs.push_back(std::format("needs level {}", *asks.level));
			}
			if (asks.premium) {
				text.needs.emplace_back("needs premium");
			}
			for (const uint32_t item : asks.wears) {
				text.needs.push_back("must wear " + item_name(item));
			}
		}

		void addDone(FileStepText& text, const QuestDoes& does, const ServerOutfits& outfits) {
			if (does.takes_money > 0) {
				text.effects.push_back(std::format("takes {} gold", does.takes_money));
			}
			if (does.gives_money > 0) {
				text.effects.push_back(std::format("gives {} gold", does.gives_money));
			}
			if (does.gives_experience > 0) {
				text.effects.push_back(std::format("gives {} experience", does.gives_experience));
			}
			if (does.gives_outfit) {
				text.effects.push_back(OutfitText(*does.gives_outfit, outfits));
			}
			if (does.teleport) {
				text.effects.push_back(bringsText(*does.teleport));
			}
			for (const std::string& said : does.says) {
				text.tells.push_back(saysText(said));
			}
		}

		void addOtherwise(FileStepText& text, const QuestOtherwise& otherwise) {
			if (otherwise.says) {
				text.tells.push_back("else: " + saysText(*otherwise.says));
			}
			if (otherwise.teleport) {
				text.tells.push_back("else: " + bringsText(*otherwise.teleport));
			}
		}

		/// What the quest log says once the numbers have these values.
		void addLog(FileStepText& text, const QuestFile& quest, std::span<const NumberAssignment> sets) {
			if (!quest.log) {
				return;
			}
			for (const auto& [number, value] : sets) {
				for (const QuestMission& mission : quest.log->missions) {
					const auto known = value && mission.number == number ? mission.texts.find(*value) : mission.texts.end();
					if (known != mission.texts.end()) {
						text.tells.push_back(std::format("quest log, {}: \"{}\"", mission.name, known->second));
					}
				}
			}
		}

	} // namespace

	FileStepText DescribeFileStep(const QuestBook& book, uint32_t index, const ItemName& item_name) {
		const Step& step = book.steps[index];
		FileStepText text;
		if (const auto* from = std::get_if<AnswerRef>(&step.from)) {
			const auto& [npc, rule] = from->at.front();
			const std::optional<QuestAnswerRef>& of_file = book.npcs.npcs[npc].rules[rule].of_file;
			if (!of_file) {
				return text;
			}
			const QuestFile& quest = book.quest_files.quests[of_file->at.quest];
			const auto& talk = std::get<QuestTalk>(quest.steps[of_file->at.step].what);
			const QuestAnswer& answer = talk.answers[of_file->answer];
			text.where = "talk to " + talk.npc;
			addAsked(text, answer.asks, item_name);
			addDone(text, answer.does, book.lists.outfits);
			addLog(text, quest, step.sets);
		} else if (const auto* file = std::get_if<FileRef>(&step.from)) {
			const QuestFile& quest = book.quest_files.quests[file->at.quest];
			const QuestStep& written = quest.steps[file->at.step];
			if (const auto* place = std::get_if<PlaceStep>(&written.what)) {
				text.where = placeText(*place, item_name);
				addAsked(text, place->asks, item_name);
				addDone(text, place->does, book.lists.outfits);
				if (place->otherwise) {
					addOtherwise(text, *place->otherwise);
				}
			} else {
				text.where = "done by the script " + std::get<ScriptStep>(written.what).file;
			}
			addLog(text, quest, step.sets);
		}
		return text;
	}

} // namespace rme::quest
