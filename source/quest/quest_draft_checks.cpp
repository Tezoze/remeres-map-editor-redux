//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_draft_checks.h"

#include "quest/lua_code.h"

#include <algorithm>
#include <format>
#include <utility>

namespace fs = std::filesystem;

namespace rme::quest {

	namespace {

		// The server keeps these for the owner, see its docs/OWN_CONTENT.md.
		constexpr uint32_t FIRST_OWN_NUMBER = 50000;
		constexpr uint32_t LAST_OWN_NUMBER = 59999;

		/// "The lost key" becomes "the_lost_key". Empty when nothing is left.
		std::string fileNameOf(std::string_view name) {
			static constexpr std::pair<std::string_view, std::string_view> SPELLED[] = {
				{"\xC3\xA4", "ae"},
				{"\xC3\x84", "ae"},
				{"\xC3\xB6", "oe"},
				{"\xC3\x96", "oe"},
				{"\xC3\xBC", "ue"},
				{"\xC3\x9C", "ue"},
				{"\xC3\x9F", "ss"},
				{"'", ""},
			};
			std::string file;
			while (!name.empty()) {
				const auto spelled = std::ranges::find_if(SPELLED, [&](const auto& one) { return name.starts_with(one.first); });
				if (spelled != std::end(SPELLED)) {
					file += spelled->second;
					name.remove_prefix(spelled->first.size());
					continue;
				}
				const char c = name.front();
				if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
					file += c;
				} else if (c >= 'A' && c <= 'Z') {
					file += static_cast<char>(c - 'A' + 'a');
				} else if (!file.empty() && !file.ends_with('_')) {
					file += '_';
				}
				name.remove_prefix(1);
			}
			if (file.ends_with('_')) {
				file.pop_back();
			}
			return file;
		}

		/// Also of a file with a mistake, so every whole number counts.
		void addNumbersIn(std::string_view text, std::set<uint32_t>& numbers) {
			const auto tokens = ReadLuaTokens(text);
			if (!tokens) {
				numbers.insert_range(WholeNumbersIn(text));
				return;
			}
			for (const LuaToken& token : *tokens) {
				if (const auto number = IntegerOf(token); number && *number >= FIRST_OWN_NUMBER && *number <= LAST_OWN_NUMBER) {
					numbers.insert(static_cast<uint32_t>(*number));
				}
			}
		}

		/// All quest files as they would be with this text in one of them.
		QuestFileSet readWith(const DraftSource& source, const ServerFile& file, const std::string& text) {
			ServerFiles files = source.files;
			AddQuestFile(files, file);
			const ReadFile read = [&](const fs::path& path) { return path == file.path ? std::optional(text) : source.read(path); };
			return ReadQuestFiles(files, read, source.npcs, source.lists, {});
		}

		/// What is not filled in, for somebody who does not see the file. Nothing for a field that has no words here.
		std::optional<std::string> nameOfUnfilled(std::string_view field, const QuestFile& quest, const QuestNode& node) {
			using Kind = QuestNode::Kind;
			static constexpr std::pair<std::string_view, std::string_view> NAMES[] = {
				{"npc", "the NPC"},
				{"at", "the place on the map"},
				{"teleport", "where the player is brought"},
				{"otherwise.teleport", "where the others are brought"},
				{"otherwise", "what the others are told"},
				{"drops", "where the item falls"},
				{"on", "the thing that is used"},
				{"item", "the thing at this place"},
				{"id", "the item in an empty row"},
				{"once", "the number of the chest"},
				{"number", "the number of the mission"},
				{"texts", "a text for the mission"},
				{"starts", "the number and the value the log starts with"},
				{"missions", "a mission for the log"},
				{"script", "the file of the script"},
				{"looks", "the outfit"},
			};
			static constexpr const char* EMPTY_ROW = "the text in an empty row";
			if (field == "name") {
				return node.kind == Kind::Quest ? "the name of the quest"
					: node.kind == Kind::Step   ? "the name of the step"
												: "the name of the mission";
			}
			if (field == "says") {
				return node.kind == Kind::Answer ? EMPTY_ROW : "the text";
			}
			if (field == "words" && node.kind == Kind::Answer) {
				const auto& words = std::get<QuestTalk>(quest.steps.at(node.index).what).answers.at(node.answer).words;
				const auto is_blank = [](const std::string& word) { return word.find_first_not_of(" \t\r\n\v\f") == std::string::npos; };
				return std::ranges::all_of(words, is_blank) ? "what the player says" : EMPTY_ROW;
			}
			const auto name = std::ranges::find(NAMES, field, &std::pair<std::string_view, std::string_view>::first);
			return name == std::end(NAMES) ? std::nullopt : std::optional(std::string(name->second));
		}

		/// Nothing for a name that is no field of a form, such as "id".
		std::optional<FieldId> fieldCalled(std::string_view name) {
			static constexpr std::pair<std::string_view, FieldId> FIELDS[] = {
				{"name", FieldId::Name},
				{"npc", FieldId::Npc},
				{"words", FieldId::Words},
				{"after", FieldId::After},
				{"asks", FieldId::Asks},
				{"ends", FieldId::Ends},
				{"needs", FieldId::Needs},
				{"level", FieldId::Level},
				{"premium", FieldId::Premium},
				{"has", FieldId::Has},
				{"wears", FieldId::Wears},
				{"takes", FieldId::Takes},
				{"takes_money", FieldId::TakesMoney},
				{"gives", FieldId::Gives},
				{"gives_money", FieldId::GivesMoney},
				{"gives_experience", FieldId::GivesExperience},
				{"gives_outfit", FieldId::GivesOutfit},
				{"looks", FieldId::GivesOutfit},
				{"addon", FieldId::GivesOutfit},
				{"drops", FieldId::Drops},
				{"says", FieldId::Says},
				{"effect", FieldId::Effect},
				{"sets", FieldId::Sets},
				{"adds", FieldId::Adds},
				{"teleport", FieldId::Teleport},
				{"at", FieldId::At},
				{"on", FieldId::Thing},
				{"item", FieldId::Thing},
				{"tool", FieldId::Tool},
				{"once", FieldId::Once},
				{"otherwise", FieldId::OtherwiseSays},
				{"otherwise.says", FieldId::OtherwiseSays},
				{"otherwise.teleport", FieldId::OtherwiseTeleport},
				{"script", FieldId::Script},
				{"starts", FieldId::Starts},
				{"one_completes", FieldId::OneCompletes},
				{"number", FieldId::Number},
				{"texts", FieldId::LogTexts},
			};
			const auto field = std::ranges::find(FIELDS, name, &std::pair<std::string_view, FieldId>::first);
			return field == std::end(FIELDS) ? std::nullopt : std::optional(field->second);
		}

		std::optional<FieldId> fieldOf(const ReadError& error, const WrittenQuest& written) {
			for (const std::string& name : {error.field, error.unfilled}) {
				if (const auto field = fieldCalled(name)) {
					return field;
				}
			}
			return fieldCalled(FieldAt(written, error.line));
		}

		/// A mistake in the draft itself.
		DraftMessage messageOf(const ReadError& error, const QuestFile& quest, const WrittenQuest& written) {
			DraftMessage message{
				.text = error.message.substr(0, error.message.rfind(LEFT_OUT)),
				.at = NodeAt(written, error.line),
				.stops = true,
				.field = fieldOf(error, written),
			};
			if (auto name = nameOfUnfilled(error.unfilled, quest, message.at)) {
				const bool in_step = message.at.kind == QuestNode::Kind::Step || message.at.kind == QuestNode::Kind::Answer;
				const std::string step = in_step ? quest.steps.at(message.at.index).name : std::string();
				message.text = step.empty() ? std::move(*name) : std::format("step \"{}\": {}", step, *name);
				message.unfilled = true;
			}
			return message;
		}

	} // namespace

	std::string LineOf(const DraftMessage& message) {
		return (message.unfilled ? "Missing: " : message.stops ? "Mistake: " : "Note: ") + message.text;
	}

	std::string SaveHint(std::span<const DraftMessage> messages) {
		const auto count = std::ranges::count_if(messages, &DraftMessage::stops);
		return count == 0 ? std::string() : std::format("{} {} to fix before saving", count, count == 1 ? "thing" : "things");
	}

	DraftSource MakeDraftSource(const fs::path& root, ServerFiles files, const QuestBook& book, ReadFile read) {
		DraftSource source{
			.root = root,
			.files = std::move(files),
			.all_quests = AllQuestFiles(root),
			.all_script_logs = AllScriptLogs(root),
			.npcs = FirstRules(book.npcs),
			.lists = book.lists,
			.used_numbers = {},
			.left_out = {},
			.read = std::move(read),
		};
		std::set<uint32_t>& used = source.used_numbers;
		for (const Quest& quest : book.quests) {
			used.insert(quest.numbers.begin(), quest.numbers.end());
		}
		for (const Step& step : book.steps) {
			for (const auto& [number, value] : step.sets) {
				used.insert(number);
			}
		}
		for (const QuestPlaces::Door& door : book.places.doors) {
			used.insert(door.number);
		}
		for (const std::vector<UnreadSet>* sets : {&book.npcs.unread_sets, &book.scripts.unread_sets}) {
			for (const UnreadSet& set : *sets) {
				used.insert(set.number);
			}
		}
		for (const FileProblem& problem : book.quest_files.problems) {
			source.left_out.insert(book.quest_files.files[problem.file].relative);
		}
		return source;
	}

	std::vector<DraftMessage> CheckDraft(const DraftSource& source, const ServerFile& file, const QuestFile& quest) {
		const WrittenQuest written = WriteQuestFile(quest, QuestLayout::OneFieldPerLine);
		const QuestFileSet set = readWith(source, file, written.text);

		std::vector<DraftMessage> messages;
		std::set<std::string> others = source.left_out;
		for (const FileProblem& problem : set.problems) {
			const ReadError& error = problem.error;
			const std::string& relative = set.files[problem.file].relative;
			if (relative == file.relative) {
				DraftMessage message = messageOf(error, quest, written);
				// Both halves of one place, or two empty rows of one field.
				if (!message.unfilled || !std::ranges::contains(messages, message)) {
					messages.push_back(std::move(message));
				}
			} else if (others.insert(relative).second) {
				const std::string text = error.message.substr(0, error.message.rfind(LEFT_OUT));
				messages.push_back({.text = std::format("{} would be left out: {}", relative, text), .at = {}, .stops = true});
			}
		}
		for (const QuestFileNote& note : set.notes) {
			if (set.files[note.file].relative == file.relative) {
				messages.push_back({
					.text = note.step.empty() ? note.text : std::format("step \"{}\": {}", note.step, note.text),
					.at = NodeAt(written, note.line),
					.stops = false,
					.field = fieldCalled(note.field),
				});
			}
		}
		return messages;
	}

	void MarkDraftSaved(DraftSource& source, const ServerFile& file, const QuestFile& quest) {
		const QuestFileSet set = readWith(source, file, WriteQuestFile(quest).text);
		source.left_out.clear();
		for (const FileProblem& problem : set.problems) {
			source.left_out.insert(set.files[problem.file].relative);
		}
	}

	std::optional<uint32_t> FreeNumber(const DraftSource& source, const QuestFile& draft) {
		std::set<uint32_t> used = source.used_numbers;
		for (const std::vector<QuestNumber>* numbers : {&draft.numbers, &draft.uses}) {
			for (const QuestNumber& number : *numbers) {
				used.insert(number.number);
			}
		}
		for (const std::vector<ServerFile>* files : {&source.all_quests, &source.all_script_logs}) {
			for (const ServerFile& file : *files) {
				addNumbersIn(source.read(file.path).value_or(""), used);
			}
		}
		for (uint32_t number = FIRST_OWN_NUMBER; number <= LAST_OWN_NUMBER; ++number) {
			if (!used.contains(number)) {
				return number;
			}
		}
		return std::nullopt;
	}

	std::expected<ServerFile, std::string> PlaceOfNewQuest(const DraftSource& source, uint32_t layer, std::string_view name) {
		const std::string file = fileNameOf(name);
		if (file.empty()) {
			return std::unexpected("The name needs a letter from a to z or a digit, because the file gets its name from it.");
		}
		std::string relative = std::format("quests/own/{}.lua", file);
		if (std::ranges::contains(source.all_quests, relative, &ServerFile::relative)) {
			return std::unexpected(std::format("There is a file {} already. Please choose another name.", relative));
		}
		const fs::path folder = layer == 0 ? source.root : source.root / "versions" / std::to_string(layer);
		return ServerFile{.path = folder / "quests" / "own" / (file + ".lua"), .relative = std::move(relative), .layer = layer};
	}

	QuestFile NewQuest(std::string name, uint32_t number) {
		QuestFile quest;
		quest.name = std::move(name);
		quest.numbers.push_back({.line = 0, .name = "state", .number = number});
		return quest;
	}

} // namespace rme::quest
