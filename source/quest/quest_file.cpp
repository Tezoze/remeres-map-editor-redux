//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_file.h"

#include "quest/log_text.h"

#include <algorithm>
#include <array>
#include <format>
#include <limits>
#include <set>

namespace rme::quest {

	namespace {

		using Fields = std::vector<LuaField>;

		/// Tables inside each other.
		constexpr size_t MAX_DEPTH = 32;
		/// Bags in bags.
		constexpr int MAX_BAGS = 8;
		constexpr size_t MOST_MISSIONS = 60;
		constexpr int64_t LARGEST_ID = std::numeric_limits<uint16_t>::max();
		constexpr int64_t LARGEST_VALUE = std::numeric_limits<int32_t>::max();
		constexpr int64_t MOST_OF_AN_ITEM = 500;

		constexpr std::array<std::string_view, 6> KINDS = {"npc", "use", "chest", "door", "walk", "script"};
		constexpr std::string_view ALL_KINDS = "\"npc\", \"use\", \"chest\", \"door\", \"walk\" and \"script\"";

		bool isDigit(char c) {
			return c >= '0' && c <= '9';
		}

		std::string_view trimmed(std::string_view text) {
			static constexpr std::string_view BLANK = " \t\r\n\v\f";
			const size_t begin = text.find_first_not_of(BLANK);
			return begin == std::string_view::npos ? std::string_view() : text.substr(begin, text.find_last_not_of(BLANK) - begin + 1);
		}

		/// The bytes of the character at the beginning, or 0 when it is none.
		size_t characterSize(std::string_view text) {
			const auto byte = [&](size_t at) { return at < text.size() ? static_cast<uint8_t>(text[at]) : uint8_t{0}; };
			const uint8_t first = byte(0);
			if (first < 0x80) {
				return 1;
			}
			const size_t size = first >= 0xF0 ? 4 : first >= 0xE0 ? 3 : 2;
			if (first < 0xC2 || first > 0xF4) {
				return 0;
			}
			for (size_t i = 1; i < size; ++i) {
				if ((byte(i) & 0xC0) != 0x80) {
					return 0;
				}
			}
			// Written longer than needed, a half of a pair, or above the last character.
			const bool wrong = (first == 0xE0 && byte(1) < 0xA0) || (first == 0xED && byte(1) > 0x9F) || (first == 0xF0 && byte(1) < 0x90)
				|| (first == 0xF4 && byte(1) > 0x8F);
			return wrong ? 0 : size;
		}

		/// The first escape of a quoted text that the server does not know, such as "\x".
		std::optional<std::string_view> unknownEscape(std::string_view quoted) {
			for (size_t at = quoted.find('\\'); at < quoted.size(); at = quoted.find('\\', at)) {
				static constexpr std::string_view KNOWN = "n\ntr\\\"'z";
				const char c = at + 1 < quoted.size() ? quoted[at + 1] : ' ';
				if (!isDigit(c) && !KNOWN.contains(c)) {
					return quoted.substr(at, 2);
				}
				at += 2;
			}
			return std::nullopt;
		}

		/// What our reader of Lua accepts and the server does not.
		std::optional<ReadError> strangeToken(const LuaToken& token, std::string_view source) {
			if (token.kind == LuaToken::Kind::Number) {
				if (!IntegerOf(token) || !std::ranges::all_of(token.text, isDigit)) {
					return ReadError{.message = std::format("\"{}\" is no whole number", token.text), .line = token.place.line};
				}
			} else if (token.kind == LuaToken::Kind::Text) {
				const std::string_view written = source.substr(token.place.begin, token.place.end - token.place.begin);
				if (const auto escape = written.starts_with('[') ? std::nullopt : unknownEscape(written)) {
					return ReadError{.message = std::format("{} is not known in a text", *escape), .line = token.place.line};
				}
				if (!CharacterCount(token.text)) {
					return ReadError{.message = "this text is no valid UTF-8", .line = token.place.line};
				}
			}
			return std::nullopt;
		}

		/// The first thing in a table that is no plain value.
		std::optional<ReadError> strangeValue(const LuaValue& value, size_t depth) {
			const auto mistake = [&](std::string text) { return ReadError{.message = std::move(text), .line = value.place.line}; };
			if (std::holds_alternative<std::monostate>(value.data)) {
				return mistake("nil is no value, leave the field out");
			}
			if (const auto* code = std::get_if<LuaCode>(&value.data)) {
				const std::string_view start = std::string_view(code->source).substr(0, code->source.find('\n'));
				return mistake(std::format("\"{}\" cannot stand here: only texts in quotes, numbers, true, false and tables", start));
			}
			const auto* fields = std::get_if<Fields>(&value.data);
			if (!fields) {
				return std::nullopt;
			}
			if (depth >= MAX_DEPTH) {
				return mistake("too many tables inside each other");
			}
			std::set<std::string> names;
			for (const LuaField& field : *fields) {
				if (const auto* code = std::get_if<LuaCode>(&field.key)) {
					return ReadError{.message = std::format("{} cannot be a key", code->source), .line = field.value.place.line};
				}
				const auto* index = std::get_if<int64_t>(&field.key);
				std::string name = index ? std::format("[{}]", *index) : std::get<std::string>(field.key);
				if (const auto wrong = strangeValue(field.value, depth + 1)) {
					return wrong;
				}
				if (!names.insert(name).second) {
					return ReadError{.message = name + " is there twice", .line = field.value.place.line};
				}
			}
			return std::nullopt;
		}

		struct RootTable {
			LuaValue value;
			/// Where the word `return` begins.
			uint32_t begin = 0;
		};

		/// The table of `return { ... }`.
		std::expected<RootTable, ReadError> readTable(std::string_view text) {
			const auto mistake = [](std::string message, uint32_t line) {
				return std::unexpected(ReadError{.message = std::move(message), .line = line});
			};
			if (!CharacterCount(text)) {
				return mistake("the file is no UTF-8 text", 1);
			}
			const auto tokens = ReadLuaTokens(text);
			if (!tokens) {
				return std::unexpected(tokens.error());
			}
			if (!Follows(*tokens, 0, {"return"})) {
				return mistake("the file must start with: return {", tokens->front().place.line);
			}
			size_t at = 1;
			if (!Follows(*tokens, at, {"{"})) {
				return mistake("a table must follow the word return", (*tokens)[at].place.line);
			}
			for (const LuaToken& token : *tokens) {
				if (auto strange = strangeToken(token, text)) {
					return std::unexpected(std::move(*strange));
				}
			}
			auto table = ReadLuaValue(*tokens, at, text);
			if (!table) {
				return std::unexpected(std::move(table.error()));
			}
			at += Follows(*tokens, at, {";"}) ? 1 : 0;
			if (auto strange = strangeValue(*table, 0)) {
				return std::unexpected(std::move(*strange));
			}
			if ((*tokens)[at].kind != LuaToken::Kind::End) {
				return mistake("nothing may follow after the table", (*tokens)[at].place.line);
			}
			return RootTable{.value = std::move(*table), .begin = tokens->front().place.begin};
		}

		/// Gives the comments of a file to the tables they belong to.
		class CommentKeeper {
		public:
			CommentKeeper(std::string_view source, std::vector<LuaComment> comments) : source_(source), comments_(std::move(comments)) {}

			/// Those on the lines before the table, then those between its brace and its first field.
			std::vector<std::string> take(const SourcePlace& table) {
				const auto after
					= std::ranges::lower_bound(comments_, table.begin, {}, [](const LuaComment& one) { return one.place.begin; });
				auto first = after;
				uint32_t next = table.begin;
				while (first != comments_.begin() && isOwnLine(*std::prev(first)) && isBlank(std::prev(first)->place.end, next)) {
					--first;
					next = first->place.begin;
				}
				auto last = after;
				next = table.begin + 1;
				while (last != comments_.end() && !last->is_block && isBlank(next, last->place.begin)) {
					next = last->place.end;
					++last;
				}
				std::vector<std::string> taken;
				for (const LuaComment& comment : std::ranges::subrange(first, last)) {
					taken.push_back(comment.text);
				}
				comments_.erase(first, last);
				return taken;
			}

			/// Everything before `end`.
			std::string takeHead(uint32_t end) {
				std::erase_if(comments_, [end](const LuaComment& comment) { return comment.place.begin < end; });
				std::string head(source_.substr(0, end));
				if (head.starts_with("\xEF\xBB\xBF")) {
					head.erase(0, 3);
				}
				std::erase(head, '\r');
				return head;
			}

			/// The lines of those that nobody took.
			[[nodiscard]] std::vector<uint32_t> left() const {
				std::vector<uint32_t> lines;
				for (const LuaComment& comment : comments_) {
					lines.push_back(comment.place.line);
				}
				return lines;
			}

		private:
			std::string_view source_;
			/// In the order of the file.
			std::vector<LuaComment> comments_;

			[[nodiscard]] bool isBlank(uint32_t begin, uint32_t end) const {
				return trimmed(source_.substr(begin, end - begin)).empty();
			}
			[[nodiscard]] bool isOwnLine(const LuaComment& comment) const {
				const size_t line_end = source_.substr(0, comment.place.begin).find_last_of("\r\n");
				return !comment.is_block
					&& isBlank(line_end == std::string_view::npos ? 0 : static_cast<uint32_t>(line_end), comment.place.begin);
			}
		};

		std::string_view kindOf(const LuaValue& value) {
			return std::holds_alternative<Fields>(value.data)     ? "a table"
				: std::holds_alternative<std::string>(value.data) ? "a text"
				: std::holds_alternative<int64_t>(value.data)     ? "a number"
																  : "true or false";
		}

		/// The named fields of a table. Taking one marks it as known.
		class NamedFields {
		public:
			struct Field {
				std::string_view name;
				const LuaValue* value;
			};
			uint32_t line = 0;
			std::vector<Field> left;

			const LuaValue* take(std::string_view name) {
				const auto found = std::ranges::find(left, name, &Field::name);
				if (found == left.end()) {
					return nullptr;
				}
				const LuaValue* value = found->value;
				left.erase(found);
				return value;
			}
		};

		/// Turns a plain table into a quest and notes every mistake on the way.
		class QuestReader {
		public:
			explicit QuestReader(CommentKeeper comments) : comments_(std::move(comments)) {}

			std::expected<QuestFile, std::vector<ReadError>> read(const RootTable& root) {
				std::string head = comments_.takeHead(root.begin);
				QuestFile quest = readQuest(root.value);
				quest.head = std::move(head);
				quest.lost_comments = comments_.left();
				if (!mistakes_.empty()) {
					return std::unexpected(std::move(mistakes_));
				}
				return quest;
			}

		private:
			CommentKeeper comments_;
			std::vector<ReadError> mistakes_;
			/// Of the step that is read.
			std::string step_;
			/// Those of `numbers` and `uses`.
			std::vector<QuestNumber> numbers_;

			/// `unfilled`: ReadError::unfilled.
			void report(uint32_t line, std::string text, std::string_view unfilled = {}) {
				mistakes_.push_back({
					.message = step_.empty() ? std::move(text) : std::format("step \"{}\": {}", step_, text),
					.line = line,
					.unfilled = std::string(unfilled),
				});
			}

			void wrongKind(const LuaValue& value, std::string_view name, std::string_view wanted) {
				report(value.place.line, std::format("\"{}\" must be {}, not {}", name, wanted, kindOf(value)));
			}

			std::optional<NamedFields> fieldsOf(const LuaValue& value, std::string_view name) {
				const auto* fields = std::get_if<Fields>(&value.data);
				if (!fields) {
					wrongKind(value, name, "a table");
					return std::nullopt;
				}
				NamedFields named;
				named.line = value.place.line;
				for (const LuaField& field : *fields) {
					if (const auto* key = std::get_if<std::string>(&field.key)) {
						named.left.push_back({.name = *key, .value = &field.value});
					} else {
						report(field.value.place.line, std::format("a name is missing here, in \"{}\"", name));
					}
				}
				return named;
			}

			void noMore(const NamedFields& fields) {
				for (const auto& [name, value] : fields.left) {
					report(value->place.line, std::format("there is no field \"{}\" here", name));
				}
			}

			const LuaValue* needed(NamedFields& fields, std::string_view name) {
				const LuaValue* value = fields.take(name);
				if (!value) {
					report(fields.line, std::format("\"{}\" is missing", name), name);
				}
				return value;
			}

			std::vector<const LuaValue*> listOf(const LuaValue& value, std::string_view name) {
				const auto* fields = std::get_if<Fields>(&value.data);
				if (!fields) {
					wrongKind(value, name, "a list");
					return {};
				}
				std::vector<const LuaValue*> list;
				for (const LuaField& field : *fields) {
					const auto* index = std::get_if<int64_t>(&field.key);
					if (!index || *index != static_cast<int64_t>(list.size()) + 1) {
						report(field.value.place.line, std::format("\"{}\" must be a list, without names and gaps", name));
						return {};
					}
					list.push_back(&field.value);
				}
				return list;
			}

			std::optional<std::string> textOf(const LuaValue* value, std::string_view name) {
				return textOf(value, name, name);
			}

			std::optional<std::string> textOf(const LuaValue* value, std::string_view name, std::string_view unfilled) {
				if (!value) {
					return std::nullopt;
				}
				const auto* text = std::get_if<std::string>(&value->data);
				if (!text) {
					wrongKind(*value, name, "a text");
					return std::nullopt;
				}
				if (trimmed(*text).empty()) {
					report(value->place.line, std::format("\"{}\" is empty", name), unfilled);
					return std::nullopt;
				}
				return *text;
			}

			/// One text, or a list of them.
			std::vector<std::string> textsOf(const LuaValue* value, std::string_view name) {
				std::vector<std::string> texts;
				const auto add = [&](const LuaValue* one) {
					if (auto text = textOf(one, name)) {
						texts.push_back(std::move(*text));
					}
				};
				if (!value) {
					return texts;
				}
				if (std::holds_alternative<std::string>(value->data)) {
					add(value);
					return texts;
				}
				if (const auto* fields = std::get_if<Fields>(&value->data); fields && fields->empty()) {
					report(value->place.line, std::format("\"{}\" is empty", name), name);
				}
				for (const LuaValue* one : listOf(*value, name)) {
					add(one);
				}
				return texts;
			}

			/// `unfilled`: the field that nobody has filled in yet when a 0 stands here and is too little.
			std::optional<int64_t>
			numberOf(const LuaValue* value, std::string_view name, int64_t min, int64_t max, std::string_view unfilled = {}) {
				if (!value) {
					return std::nullopt;
				}
				const auto* number = std::get_if<int64_t>(&value->data);
				if (!number) {
					wrongKind(*value, name, "a number");
					return std::nullopt;
				}
				if (*number < min || *number > max) {
					report(
						value->place.line,
						std::format("\"{}\" must be {} to {}, not {}", name, min, max, *number),
						*number == 0 ? unfilled : std::string_view()
					);
					return std::nullopt;
				}
				return *number;
			}

			std::optional<uint32_t> idOf(const LuaValue* value, std::string_view name) {
				const auto id = numberOf(value, name, 1, LARGEST_ID, name);
				return id ? std::optional(static_cast<uint32_t>(*id)) : std::nullopt;
			}

			bool yes(const LuaValue* value, std::string_view name) {
				if (!value) {
					return false;
				}
				const auto* answer = std::get_if<bool>(&value->data);
				if (!answer) {
					wrongKind(*value, name, "true or false");
				}
				return answer && *answer;
			}

			std::optional<Position> placeOf(const LuaValue* value, std::string_view name, std::string_view unfilled) {
				if (!value) {
					return std::nullopt;
				}
				const std::vector<const LuaValue*> list = listOf(*value, name);
				if (list.size() != 3) {
					report(value->place.line, std::format("\"{}\" must be {{ x, y, z }}", name));
					return std::nullopt;
				}
				const auto x = numberOf(list[0], "x", 1, LARGEST_ID, unfilled);
				const auto y = numberOf(list[1], "y", 1, LARGEST_ID, unfilled);
				const auto z = numberOf(list[2], "z", 0, 15);
				if (!x || !y || !z) {
					return std::nullopt;
				}
				return Position(static_cast<int>(*x), static_cast<int>(*y), static_cast<int>(*z));
			}

			/// Reports a text that is longer than the client or the server can show.
			void checkLength(const LuaValue& value, std::string_view text, size_t most) {
				const size_t length = CharacterCount(text).value_or(0);
				if (length > most) {
					report(
						value.place.line,
						std::format("the text \"{}...\" has {} characters, at most {} are shown", startOf(text), length, most)
					);
				}
			}

			static std::string_view startOf(std::string_view text) {
				size_t end = 0;
				for (int i = 0; i < 30 && end < text.size(); ++i) {
					end += std::max<size_t>(characterSize(text.substr(end)), 1);
				}
				return text.substr(0, end);
			}

			QuestFile readQuest(const LuaValue& root) {
				QuestFile quest;
				NamedFields fields = fieldsOf(root, "quest").value_or(NamedFields());
				const LuaValue* name = needed(fields, "name");
				quest.name = textOf(name, "name").value_or("");
				quest.numbers = readNumbers(fields.take("numbers"), "numbers");
				quest.uses = readNumbers(fields.take("uses"), "uses");
				numbers_ = quest.numbers;
				numbers_.append_range(quest.uses);
				if (const LuaValue* steps = needed(fields, "steps")) {
					for (const LuaValue* step : listOf(*steps, "steps")) {
						if (auto read = readStep(*step)) {
							quest.steps.push_back(std::move(*read));
						}
						step_.clear();
					}
				}
				if (const LuaValue* log = fields.take("log")) {
					if (name) {
						checkLength(*name, quest.name, LONGEST_LOG_NAME);
					}
					quest.log = readLog(*log);
				}
				noMore(fields);
				return quest;
			}

			std::vector<QuestNumber> readNumbers(const LuaValue* value, std::string_view name) {
				std::vector<QuestNumber> numbers;
				const auto fields = value ? fieldsOf(*value, name) : std::nullopt;
				for (const auto& [field, number] : fields ? fields->left : std::vector<NamedFields::Field>()) {
					if (const auto read = numberOf(number, field, 1, std::numeric_limits<uint32_t>::max())) {
						numbers.push_back({.line = number->place.line, .name = std::string(field), .number = static_cast<uint32_t>(*read)});
					}
				}
				return numbers;
			}

			std::optional<uint32_t> knownNumber(std::string_view name, uint32_t line) {
				const auto known = std::ranges::find(numbers_, name, &QuestNumber::name);
				if (known == numbers_.end()) {
					report(line, std::format("\"{}\" is neither in \"numbers\" nor in \"uses\"", name));
					return std::nullopt;
				}
				return known->number;
			}

			std::optional<QuestLog> readLog(const LuaValue& value) {
				auto fields = fieldsOf(value, "log");
				if (!fields) {
					return std::nullopt;
				}
				QuestLog log;
				log.line = value.place.line;
				if (const LuaValue* starts = fields->take("starts")) {
					log.starts = readStarts(*starts);
				}
				log.one_completes = yes(fields->take("one_completes"), "one_completes");
				if (const LuaValue* missions = needed(*fields, "missions")) {
					const std::vector<const LuaValue*> list = listOf(*missions, "missions");
					if (const auto* entries = std::get_if<Fields>(&missions->data); entries && entries->empty()) {
						report(missions->place.line, "\"missions\" is empty", "missions");
					}
					if (list.size() > MOST_MISSIONS) {
						report(missions->place.line, std::format("a log has at most {} missions, not {}", MOST_MISSIONS, list.size()));
					}
					for (const LuaValue* mission : list) {
						log.missions.push_back(readMission(*mission));
					}
				}
				noMore(*fields);
				return log;
			}

			QuestNumberValue readStarts(const LuaValue& value) {
				const auto fields = fieldsOf(value, "starts");
				if (!fields) {
					return {};
				}
				if (fields->left.size() != 1) {
					report(value.place.line, "\"starts\" needs exactly one number", fields->left.empty() ? "starts" : "");
					return {};
				}
				const auto& [name, start] = fields->left.front();
				// The log takes a number that was never set as missing, so 0 would never start.
				return {knownNumber(name, start->place.line).value_or(0), numberOf(start, name, 1, LARGEST_VALUE, "starts").value_or(0)};
			}

			QuestMission readMission(const LuaValue& value) {
				QuestMission mission;
				mission.line = value.place.line;
				mission.comments = comments_.take(value.place);
				auto fields = fieldsOf(value, "missions");
				if (!fields) {
					return mission;
				}
				const LuaValue* name = needed(*fields, "name");
				if (auto text = textOf(name, "name")) {
					checkLength(*name, *text, LONGEST_MISSION_NAME);
					mission.name = std::move(*text);
				}
				const LuaValue* number = needed(*fields, "number");
				if (const auto text = textOf(number, "number")) {
					mission.number = knownNumber(*text, number->place.line).value_or(0);
				}
				if (const LuaValue* texts = needed(*fields, "texts")) {
					mission.texts = readLogTexts(*texts);
				}
				noMore(*fields);
				return mission;
			}

			std::map<int64_t, std::string> readLogTexts(const LuaValue& value) {
				std::map<int64_t, std::string> texts;
				const auto* fields = std::get_if<Fields>(&value.data);
				if (!fields) {
					wrongKind(value, "texts", "a table");
					return texts;
				}
				if (fields->empty()) {
					report(value.place.line, "\"texts\" is empty", "texts");
				}
				for (const LuaField& field : *fields) {
					const auto* key = std::get_if<int64_t>(&field.key);
					if (!key) {
						report(field.value.place.line, "a text needs its value, such as [1]");
						continue;
					}
					const auto text = textOf(&field.value, "texts");
					if (!text) {
						continue;
					}
					checkNames(field.value.place.line, *text);
					checkLength(field.value, LongestLogText(*text), LONGEST_LOG_TEXT);
					if (*key < 1 || *key > LARGEST_VALUE) {
						report(field.value.place.line, std::format("a text needs a value from 1 to {}, not {}", LARGEST_VALUE, *key));
					}
					texts.emplace(*key, *text);
				}
				return texts;
			}

			void checkNames(uint32_t line, std::string_view log_text) {
				for (const std::string_view name : NamesInLogText(log_text)) {
					static_cast<void>(knownNumber(name, line));
				}
				if (HasOpenBrace(log_text)) {
					report(line, "a \"{\" in a text of the log needs a \"}\"");
				}
			}

			std::optional<QuestStep> readStep(const LuaValue& value) {
				auto fields = fieldsOf(value, "steps");
				if (!fields) {
					return std::nullopt;
				}
				QuestStep step;
				step.line = value.place.line;
				step.comments = comments_.take(value.place);
				step.name = textOf(needed(*fields, "name"), "name").value_or("");
				step_ = step.name;
				std::string_view kind;
				const LuaValue* what = nullptr;
				for (const std::string_view name : KINDS) {
					const LuaValue* found = fields->take(name);
					if (found && what) {
						report(found->place.line, std::format("a step is only one of {}", ALL_KINDS));
					} else if (found) {
						kind = name;
						what = found;
					}
				}
				if (!what) {
					report(fields->line, std::format("a step needs one of {}", ALL_KINDS));
				} else if (kind == "npc") {
					step.what = readTalk(*what, *fields);
				} else if (kind == "script") {
					step.what = readScript(*what, *fields);
				} else {
					step.what = readPlaceStep(kind, *what, *fields);
				}
				noMore(*fields);
				return step;
			}

			QuestTalk readTalk(const LuaValue& npc, NamedFields& fields) {
				QuestTalk talk;
				talk.npc = textOf(&npc, "npc").value_or("");
				if (const LuaValue* answers = needed(fields, "answers")) {
					for (const LuaValue* answer : listOf(*answers, "answers")) {
						if (auto read = readAnswer(*answer)) {
							talk.answers.push_back(std::move(*read));
						}
					}
				}
				return talk;
			}

			ScriptStep readScript(const LuaValue& file, NamedFields& fields) {
				return {
					.file = textOf(&file, "script").value_or(""),
					.needs = readNeeds(fields.take("needs")),
					.sets = readValues(fields.take("sets"), "sets", 0),
				};
			}

			std::optional<QuestAnswer> readAnswer(const LuaValue& value) {
				auto fields = fieldsOf(value, "answers");
				if (!fields) {
					return std::nullopt;
				}
				QuestAnswer answer;
				answer.line = value.place.line;
				answer.comments = comments_.take(value.place);
				answer.words = textsOf(needed(*fields, "words"), "words");
				answer.after = textOf(fields->take("after"), "after");
				answer.asks_question = textOf(fields->take("asks"), "asks");
				answer.ends = yes(fields->take("ends"), "ends");
				answer.asks = readAsks(*fields);
				answer.does = readDoes(*fields);
				answer.does.says = textsOf(fields->take("says"), "says");
				noMore(*fields);
				return answer;
			}

			/// A step of the kind "use", "chest", "door" or "walk".
			PlaceStep readPlaceStep(std::string_view kind, const LuaValue& value, NamedFields& fields) {
				using Kind = PlaceStep::Kind;
				PlaceStep step;
				step.kind = kind == "use" ? Kind::Use : kind == "chest" ? Kind::Chest : kind == "door" ? Kind::Door : Kind::Walk;
				readOnce(step, fields);
				if (auto place = fieldsOf(value, kind)) {
					step.at = placeOf(needed(*place, "at"), "at", "at").value_or(Position());
					if (step.kind == Kind::Use) {
						step.item = idOf(needed(*place, "on"), "on").value_or(0);
						step.tool = idOf(place->take("tool"), "tool");
					} else if (step.kind != Kind::Walk) {
						step.item = idOf(needed(*place, "item"), "item").value_or(0);
					}
					noMore(*place);
				}
				if (step.kind == Kind::Door) {
					if (const LuaValue* teleport = fields.take("teleport")) {
						report(teleport->place.line, "\"teleport\" does not go with a door, which takes the player into itself");
					}
				}
				step.asks = readAsks(fields);
				step.does = readDoes(fields);
				step.does.drops = readDrops(fields.take("drops"));
				if (auto text = shortText(fields.take("says"), "says", "says")) {
					step.does.says.push_back(std::move(*text));
				}
				if (const LuaValue* otherwise = fields.take("otherwise")) {
					step.otherwise = readOtherwise(*otherwise);
				}
				return step;
			}

			/// The number of a chest.
			void readOnce(PlaceStep& step, NamedFields& fields) {
				const LuaValue* once = fields.take("once");
				if (step.kind == PlaceStep::Kind::Chest) {
					if (!once) {
						report(fields.line, "\"once\" is missing, the number that says who had the chest", "once");
					} else if (const auto name = textOf(once, "once")) {
						step.once = knownNumber(*name, once->place.line);
					}
				} else if (once) {
					report(once->place.line, "\"once\" is only for a chest");
				}
			}

			QuestOtherwise readOtherwise(const LuaValue& value) {
				if (std::holds_alternative<std::string>(value.data)) {
					return {.says = shortText(&value, "otherwise", "otherwise"), .teleport = std::nullopt};
				}
				if (!std::holds_alternative<Fields>(value.data)) {
					wrongKind(value, "otherwise", "a text or a table");
					return {};
				}
				NamedFields fields = fieldsOf(value, "otherwise").value_or(NamedFields());
				const LuaValue* says = fields.take("says");
				const LuaValue* teleport = fields.take("teleport");
				if (!says && !teleport) {
					report(value.place.line, "\"otherwise\" needs \"says\" or \"teleport\"");
				}
				noMore(fields);
				return {.says = shortText(says, "says", "otherwise"), .teleport = placeOf(teleport, "teleport", "otherwise.teleport")};
			}

			/// The one text of a place.
			std::optional<std::string> shortText(const LuaValue* value, std::string_view name, std::string_view unfilled) {
				auto text = textOf(value, name, unfilled);
				if (text) {
					checkLength(*value, *text, LONGEST_SPOKEN_TEXT);
				}
				return text;
			}

			QuestAsks readAsks(NamedFields& fields) {
				return {
					.needs = readNeeds(fields.take("needs")),
					.level = numberOf(fields.take("level"), "level", 1, LARGEST_ID),
					.premium = yes(fields.take("premium"), "premium"),
					.has = readItems(fields.take("has"), "has", 0),
					.wears = readWorn(fields.take("wears")),
				};
			}

			/// Without the texts and drops, which talks and places write in their own way.
			QuestDoes readDoes(NamedFields& fields) {
				QuestDoes does;
				does.takes = readItems(fields.take("takes"), "takes", 0);
				does.takes_money = numberOf(fields.take("takes_money"), "takes_money", 1, LARGEST_VALUE).value_or(0);
				does.gives = readItems(fields.take("gives"), "gives", 0);
				does.gives_money = numberOf(fields.take("gives_money"), "gives_money", 1, LARGEST_VALUE).value_or(0);
				does.gives_experience = numberOf(fields.take("gives_experience"), "gives_experience", 1, LARGEST_VALUE).value_or(0);
				does.gives_outfit = readOutfit(fields.take("gives_outfit"));
				does.sets = readValues(fields.take("sets"), "sets", 0);
				does.adds = readValues(fields.take("adds"), "adds", 1);
				does.effect = numberOf(fields.take("effect"), "effect", 1, std::numeric_limits<uint8_t>::max());
				does.teleport = placeOf(fields.take("teleport"), "teleport", "teleport");
				return does;
			}

			std::vector<QuestNeed> readNeeds(const LuaValue* value) {
				std::vector<QuestNeed> needs;
				const auto fields = value ? fieldsOf(*value, "needs") : std::nullopt;
				for (const auto& [name, wanted] : fields ? fields->left : std::vector<NamedFields::Field>()) {
					const auto number = knownNumber(name, wanted->place.line);
					if (!number) {
						continue;
					}
					QuestNeed need{.number = *number, .min = 0, .max = LARGEST_VALUE};
					if (std::holds_alternative<Fields>(wanted->data)) {
						readRange(*wanted, name, need);
					} else if (const auto exact = numberOf(wanted, name, 0, LARGEST_VALUE)) {
						need.min = need.max = *exact;
					}
					needs.push_back(need);
				}
				return needs;
			}

			void readRange(const LuaValue& value, std::string_view name, QuestNeed& need) {
				NamedFields range = fieldsOf(value, name).value_or(NamedFields());
				const LuaValue* min = range.take("min");
				const LuaValue* max = range.take("max");
				if (!min && !max) {
					report(value.place.line, std::format("\"{}\" needs \"min\" or \"max\"", name));
				}
				need.min = numberOf(min, "min", 0, LARGEST_VALUE).value_or(need.min);
				need.max = numberOf(max, "max", 0, LARGEST_VALUE).value_or(need.max);
				noMore(range);
				if (need.min > need.max) {
					report(value.place.line, std::format("\"{}\": min is more than max", name));
				}
			}

			/// Quest numbers, each with a value of at least `least`.
			std::vector<QuestNumberValue> readValues(const LuaValue* value, std::string_view field, int64_t least) {
				std::vector<QuestNumberValue> values;
				const auto fields = value ? fieldsOf(*value, field) : std::nullopt;
				for (const auto& [name, wanted] : fields ? fields->left : std::vector<NamedFields::Field>()) {
					const auto number = knownNumber(name, wanted->place.line);
					const auto amount = numberOf(wanted, name, least, LARGEST_VALUE);
					if (number && amount) {
						values.emplace_back(*number, *amount);
					}
				}
				return values;
			}

			std::optional<QuestOutfit> readOutfit(const LuaValue* value) {
				auto fields = value ? fieldsOf(*value, "gives_outfit") : std::nullopt;
				if (!fields) {
					return std::nullopt;
				}
				QuestOutfit outfit{.line = value->place.line, .looks = {}, .addon = {}};
				if (const LuaValue* looks = needed(*fields, "looks")) {
					const std::vector<const LuaValue*> list = listOf(*looks, "looks");
					const auto* entries = std::get_if<Fields>(&looks->data);
					if (entries && (list.empty() || list.size() > 2)) {
						report(looks->place.line, "\"looks\" needs one or two outfits", entries->empty() ? "looks" : "");
					}
					for (const LuaValue* look : list) {
						if (const auto number = numberOf(look, "looks", 1, LARGEST_ID)) {
							outfit.looks.push_back(static_cast<uint32_t>(*number));
						}
					}
				}
				outfit.addon = numberOf(fields->take("addon"), "addon", 1, 2);
				noMore(*fields);
				return outfit;
			}

			std::vector<QuestDrop> readDrops(const LuaValue* value) {
				std::vector<QuestDrop> drops;
				for (const LuaValue* one : value ? listOf(*value, "drops") : std::vector<const LuaValue*>()) {
					if (auto fields = fieldsOf(*one, "drops")) {
						const Position at = placeOf(needed(*fields, "at"), "at", "drops").value_or(Position());
						drops.push_back({.item = readItem(*fields, 0), .at = at});
					}
				}
				return drops;
			}

			std::vector<QuestItem> readItems(const LuaValue* value, std::string_view name, int depth) {
				std::vector<QuestItem> items;
				if (value && depth > MAX_BAGS) {
					report(value->place.line, "too many bags inside each other");
					return items;
				}
				for (const LuaValue* one : value ? listOf(*value, name) : std::vector<const LuaValue*>()) {
					if (auto fields = fieldsOf(*one, name)) {
						items.push_back(readItem(*fields, depth));
					}
				}
				return items;
			}

			std::vector<uint32_t> readWorn(const LuaValue* value) {
				std::vector<uint32_t> items;
				for (const LuaValue* one : value ? listOf(*value, "wears") : std::vector<const LuaValue*>()) {
					if (auto fields = fieldsOf(*one, "wears")) {
						items.push_back(idOf(needed(*fields, "id"), "id").value_or(0));
						noMore(*fields);
					}
				}
				return items;
			}

			QuestItem readItem(NamedFields& fields, int depth) {
				QuestItem item;
				item.line = fields.line;
				item.id = idOf(needed(fields, "id"), "id").value_or(0);
				item.count = numberOf(fields.take("count"), "count", 1, MOST_OF_AN_ITEM).value_or(1);
				item.key = idOf(fields.take("key"), "key");
				item.charges = idOf(fields.take("charges"), "charges");
				item.fluid = readFluid(fields.take("fluid"));
				item.text = textOf(fields.take("text"), "text");
				item.inside = readItems(fields.take("inside"), "inside", depth + 1);
				noMore(fields);
				return item;
			}

			std::optional<std::string> readFluid(const LuaValue* value) {
				static constexpr std::string_view FLUIDS[]
					= {"water",
					   "wine",
					   "beer",
					   "mud",
					   "blood",
					   "slime",
					   "oil",
					   "urine",
					   "milk",
					   "mana",
					   "life",
					   "manafluid",
					   "lifefluid",
					   "lemonade",
					   "rum"};
				if (!value) {
					return std::nullopt;
				}
				if (const auto* written = std::get_if<std::string>(&value->data)) {
					std::string name(trimmed(*written));
					std::ranges::transform(name, name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
					if (!std::ranges::contains(FLUIDS, name)) {
						report(value->place.line, std::format("there is no fluid \"{}\"", *written));
						return std::nullopt;
					}
					return name;
				}
				const auto number = numberOf(value, "fluid", 1, std::numeric_limits<uint8_t>::max());
				return number ? std::optional(std::to_string(*number)) : std::nullopt;
			}
		};

		void forgetLines(std::vector<QuestItem>& items) {
			for (QuestItem& item : items) {
				item.line = 0;
				forgetLines(item.inside);
			}
		}

		void forgetLines(QuestAsks& asks, QuestDoes& does) {
			forgetLines(asks.has);
			forgetLines(does.takes);
			forgetLines(does.gives);
			if (does.gives_outfit) {
				does.gives_outfit->line = 0;
			}
			for (QuestDrop& drop : does.drops) {
				drop.item.line = 0;
				forgetLines(drop.item.inside);
			}
		}

	} // namespace

	std::expected<QuestFile, std::vector<ReadError>> ReadQuestFile(std::string_view text) {
		auto table = readTable(text);
		if (!table) {
			return std::unexpected(std::vector{std::move(table.error())});
		}
		auto comments = ReadLuaComments(text);
		if (!comments) {
			return std::unexpected(std::vector{std::move(comments.error())});
		}
		return QuestReader(CommentKeeper(text, std::move(*comments))).read(*table);
	}

	QuestFile WithoutLines(QuestFile quest) {
		quest.file = 0;
		quest.lost_comments.clear();
		for (std::vector<QuestNumber>* numbers : {&quest.numbers, &quest.uses}) {
			for (QuestNumber& number : *numbers) {
				number.line = 0;
			}
		}
		for (QuestStep& step : quest.steps) {
			step.line = 0;
			if (auto* talk = std::get_if<QuestTalk>(&step.what)) {
				for (QuestAnswer& answer : talk->answers) {
					answer.line = 0;
					forgetLines(answer.asks, answer.does);
				}
			} else if (auto* place = std::get_if<PlaceStep>(&step.what)) {
				forgetLines(place->asks, place->does);
			}
		}
		if (quest.log) {
			quest.log->line = 0;
			for (QuestMission& mission : quest.log->missions) {
				mission.line = 0;
			}
		}
		return quest;
	}

	std::optional<size_t> CharacterCount(std::string_view text) {
		size_t count = 0;
		while (!text.empty()) {
			const size_t size = characterSize(text);
			if (size == 0) {
				return std::nullopt;
			}
			text.remove_prefix(size);
			++count;
		}
		return count;
	}

} // namespace rme::quest
