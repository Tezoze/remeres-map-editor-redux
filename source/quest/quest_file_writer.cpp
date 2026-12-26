//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_file_writer.h"

#include "quest/lua_reader.h"

#include <algorithm>
#include <format>
#include <limits>
#include <optional>
#include <string_view>
#include <variant>

namespace rme::quest {

	namespace {

		constexpr size_t WIDEST_LINE = 120;
		constexpr size_t TAB_WIDTH = 4;

		std::string quotedText(std::string_view text) {
			std::string written = "\"";
			for (const char c : text) {
				if (c == '\\' || c == '"') {
					written += '\\';
					written += c;
				} else if (c == '\n') {
					written += "\\n";
				} else if (c == '\t') {
					written += "\\t";
				} else if (c == '\r') {
					written += "\\r";
				} else if (static_cast<uint8_t>(c) < 0x20 || c == 0x7F) {
					written += std::format("\\{:03}", static_cast<int>(c));
				} else {
					written += c;
				}
			}
			return written + "\"";
		}

		/// The name of a field, in brackets when Lua would not take it as one.
		std::string key(std::string_view name) {
			const auto tokens = ReadLuaTokens(name);
			const bool plain = tokens && tokens->size() == 2 && tokens->front().kind == LuaToken::Kind::Name && tokens->front().text == name
				&& !IsLuaKeyword(name);
			return plain ? std::string(name) : std::format("[{}]", quotedText(name));
		}

		/// `{ a, b }`, or `{}`.
		std::string braced(const std::vector<std::string>& parts) {
			std::string text = "{";
			for (size_t i = 0; i < parts.size(); ++i) {
				text += (i == 0 ? " " : ", ") + parts[i];
			}
			return text + (parts.empty() ? "}" : " }");
		}

		std::string placeText(const Position& at) {
			return std::format("{{ {}, {}, {} }}", at.x, at.y, at.z);
		}

		/// The fields of a table, in the order in which they are written.
		class Fields {
		public:
			struct Field {
				std::string name;
				std::string value;
				/// The entries of a list that may stand on lines of their own.
				std::vector<std::string> lines;
			};

			void add(std::string_view name, std::string value) {
				fields_.push_back({.name = std::string(name), .value = std::move(value), .lines = {}});
			}
			void addText(std::string_view name, const std::optional<std::string>& text) {
				if (text) {
					add(name, quotedText(*text));
				}
			}
			void addNumber(std::string_view name, std::optional<int64_t> number) {
				if (number) {
					add(name, std::to_string(*number));
				}
			}
			void addMoney(std::string_view name, int64_t money) {
				if (money != 0) {
					addNumber(name, money);
				}
			}
			void addTrue(std::string_view name, bool value) {
				if (value) {
					add(name, "true");
				}
			}
			void addPlace(std::string_view name, const std::optional<Position>& at) {
				if (at) {
					add(name, placeText(*at));
				}
			}
			/// Without entries there is no field.
			void addTable(std::string_view name, const std::vector<std::string>& entries) {
				if (!entries.empty()) {
					add(name, braced(entries));
				}
			}
			/// One text stands without a list.
			void addTexts(std::string_view name, const std::vector<std::string>& texts) {
				if (texts.size() == 1) {
					add(name, quotedText(texts.front()));
				} else if (!texts.empty()) {
					std::vector<std::string> lines;
					for (const std::string& text : texts) {
						lines.push_back(quotedText(text));
					}
					std::string value = braced(lines);
					fields_.push_back({.name = std::string(name), .value = std::move(value), .lines = std::move(lines)});
				}
			}

			[[nodiscard]] const std::vector<Field>& all() const {
				return fields_;
			}
			[[nodiscard]] std::string onOneLine() const {
				std::vector<std::string> parts;
				for (const Field& field : fields_) {
					parts.push_back(std::format("{} = {}", field.name, field.value));
				}
				return braced(parts);
			}

		private:
			std::vector<Field> fields_;
		};

		std::string itemText(const QuestItem& item, const std::optional<Position>& at = std::nullopt);

		std::vector<std::string> itemTexts(const std::vector<QuestItem>& items) {
			std::vector<std::string> texts;
			for (const QuestItem& item : items) {
				texts.push_back(itemText(item));
			}
			return texts;
		}

		std::string itemText(const QuestItem& item, const std::optional<Position>& at) {
			Fields fields;
			fields.addNumber("id", item.id);
			if (item.count != 1) {
				fields.addNumber("count", item.count);
			}
			fields.addNumber("key", item.key);
			if (item.fluid) {
				const bool is_number
					= !item.fluid->empty() && std::ranges::all_of(*item.fluid, [](char c) { return c >= '0' && c <= '9'; });
				fields.add("fluid", is_number ? *item.fluid : quotedText(*item.fluid));
			}
			fields.addNumber("charges", item.charges);
			fields.addText("text", item.text);
			fields.addTable("inside", itemTexts(item.inside));
			fields.addPlace("at", at);
			return fields.onOneLine();
		}

		class QuestWriter {
		public:
			QuestWriter(const QuestFile& quest, QuestLayout layout) : quest_(quest), layout_(layout) {}

			WrittenQuest write() {
				written_.text = quest_.head;
				lines_ = 1 + static_cast<uint32_t>(std::ranges::count(quest_.head, '\n'));
				begin({.kind = QuestNode::Kind::Quest});
				line("return {");
				++depth_;
				field("name", quotedText(quest_.name));
				begin({.kind = QuestNode::Kind::Numbers});
				writeNumbers("numbers", quest_.numbers);
				writeNumbers("uses", quest_.uses);
				line("");
				begin({.kind = QuestNode::Kind::Quest});
				writeSteps();
				if (quest_.log) {
					line("");
					writeLog(*quest_.log);
				}
				--depth_;
				begin({.kind = QuestNode::Kind::Quest});
				line("}");
				return std::move(written_);
			}

		private:
			const QuestFile& quest_;
			QuestLayout layout_;
			WrittenQuest written_;
			/// In front of the names in WrittenQuest::fields.
			std::string inside_;
			size_t depth_ = 0;
			/// The number of the next line.
			uint32_t lines_ = 1;

			void begin(const QuestNode& node) {
				written_.begins.emplace_back(lines_, node);
			}

			void line(std::string_view text) {
				if (!text.empty()) {
					written_.text.append(depth_, '\t');
				}
				written_.text += text;
				written_.text += '\n';
				++lines_;
			}

			void beginField(std::string_view name) {
				written_.fields.emplace_back(lines_, inside_ + std::string(name));
			}

			void field(std::string_view name, std::string_view value) {
				beginField(name);
				line(std::format("{} = {},", name, value));
			}

			/// Whether a line with this text, and a comma, is short enough.
			[[nodiscard]] bool fits(std::string_view text) const {
				return depth_ * TAB_WIDTH + CharacterCount(text).value_or(text.size()) + 1 <= WIDEST_LINE;
			}

			/// `name = {`, then `inner`, then the end.
			void block(std::string_view name, const auto& inner) {
				beginField(name);
				line(std::format("{} = {{", name));
				++depth_;
				inner();
				--depth_;
				line("},");
			}

			void writeFields(const Fields& fields) {
				for (const auto& [name, value, lines] : fields.all()) {
					if (lines.empty() || fits(std::format("{} = {}", name, value))) {
						field(name, value);
						continue;
					}
					block(name, [&] {
						for (const std::string& one : lines) {
							line(one + ",");
						}
					});
				}
			}

			/// The brace that opens a part, with its comments.
			void open(const std::vector<std::string>& comments, const QuestNode& node) {
				begin(node);
				if (comments.size() == 1) {
					line("{ " + comments.front());
				} else {
					for (const std::string& comment : comments) {
						line(comment);
					}
					line("{");
				}
				++depth_;
			}

			void close() {
				--depth_;
				line("},");
			}

			void writeNumbers(std::string_view name, const std::vector<QuestNumber>& numbers) {
				Fields fields;
				std::vector<std::string> entries;
				for (const QuestNumber& number : numbers) {
					entries.push_back(std::format("{} = {}", key(number.name), number.number));
				}
				fields.addTable(name, entries);
				writeFields(fields);
			}

			[[nodiscard]] std::optional<std::string> nameOf(uint32_t number) const {
				for (const std::vector<QuestNumber>* numbers : {&quest_.numbers, &quest_.uses}) {
					const auto known = std::ranges::find(*numbers, number, &QuestNumber::number);
					if (known != numbers->end()) {
						return known->name;
					}
				}
				return std::nullopt;
			}

			[[nodiscard]] std::vector<std::string> needTexts(const std::vector<QuestNeed>& needs) const {
				constexpr int64_t NO_END = std::numeric_limits<int32_t>::max();
				std::vector<std::string> texts;
				for (const auto& [number, min, max] : needs) {
					const auto name = nameOf(number);
					if (!name) {
						continue;
					}
					std::string wanted = std::to_string(min);
					if (min != max) {
						Fields range;
						if (min != 0 || max == NO_END) {
							range.addNumber("min", min);
						}
						if (max != NO_END) {
							range.addNumber("max", max);
						}
						wanted = range.onOneLine();
					}
					texts.push_back(std::format("{} = {}", key(*name), wanted));
				}
				return texts;
			}

			[[nodiscard]] std::vector<std::string> valueTexts(const std::vector<QuestNumberValue>& values) const {
				std::vector<std::string> texts;
				for (const auto& [number, value] : values) {
					if (const auto name = nameOf(number)) {
						texts.push_back(std::format("{} = {}", key(*name), value));
					}
				}
				return texts;
			}

			void addAsks(Fields& fields, const QuestAsks& asks) const {
				fields.addTable("needs", needTexts(asks.needs));
				fields.addNumber("level", asks.level);
				fields.addTrue("premium", asks.premium);
				fields.addTable("has", itemTexts(asks.has));
				std::vector<std::string> worn;
				for (const uint32_t item : asks.wears) {
					worn.push_back(std::format("{{ id = {} }}", item));
				}
				fields.addTable("wears", worn);
			}

			void addDoes(Fields& fields, const QuestDoes& does) const {
				fields.addTable("takes", itemTexts(does.takes));
				fields.addMoney("takes_money", does.takes_money);
				fields.addTable("gives", itemTexts(does.gives));
				fields.addMoney("gives_money", does.gives_money);
				fields.addMoney("gives_experience", does.gives_experience);
				addOutfit(fields, does.gives_outfit);
				std::vector<std::string> drops;
				for (const QuestDrop& drop : does.drops) {
					drops.push_back(itemText(drop.item, drop.at));
				}
				fields.addTable("drops", drops);
				fields.addTexts("says", does.says);
				fields.addNumber("effect", does.effect);
				fields.addTable("sets", valueTexts(does.sets));
				fields.addTable("adds", valueTexts(does.adds));
			}

			static void addOutfit(Fields& fields, const std::optional<QuestOutfit>& outfit) {
				if (!outfit) {
					return;
				}
				Fields inner;
				std::vector<std::string> looks;
				for (const uint32_t look : outfit->looks) {
					looks.push_back(std::to_string(look));
				}
				inner.add("looks", braced(looks));
				inner.addNumber("addon", outfit->addon);
				fields.add("gives_outfit", inner.onOneLine());
			}

			void writeSteps() {
				if (quest_.steps.empty()) {
					field("steps", "{}");
					return;
				}
				block("steps", [&] {
					for (uint32_t i = 0; i < quest_.steps.size(); ++i) {
						const QuestStep& step = quest_.steps[i];
						const QuestNode node{.kind = QuestNode::Kind::Step, .index = i};
						open(step.comments, node);
						field("name", quotedText(step.name));
						std::visit([&](const auto& what) { writeStep(what, node); }, step.what);
						close();
					}
				});
			}

			void writeStep(const QuestTalk& talk, const QuestNode& node) {
				field("npc", quotedText(talk.npc));
				if (talk.answers.empty()) {
					field("answers", "{}");
					return;
				}
				block("answers", [&] {
					for (uint32_t i = 0; i < talk.answers.size(); ++i) {
						writeAnswer(talk.answers[i], {.kind = QuestNode::Kind::Answer, .index = node.index, .answer = i});
					}
				});
			}

			void writeAnswer(const QuestAnswer& answer, const QuestNode& node) {
				Fields fields;
				fields.addTexts("words", answer.words);
				fields.addText("after", answer.after);
				addAsks(fields, answer.asks);
				addDoes(fields, answer.does);
				fields.addText("asks", answer.asks_question);
				fields.addTrue("ends", answer.ends);
				fields.addPlace("teleport", answer.does.teleport);
				if (const std::string text = fields.onOneLine(); layout_ == QuestLayout::File && answer.comments.empty() && fits(text)) {
					begin(node);
					line(text + ",");
					return;
				}
				open(answer.comments, node);
				writeFields(fields);
				close();
			}

			void writeStep(const PlaceStep& step, const QuestNode&) {
				using Kind = PlaceStep::Kind;
				Fields place;
				if (step.kind != Kind::Walk) {
					place.addNumber(step.kind == Kind::Use ? "on" : "item", step.item);
				}
				place.addPlace("at", step.at);
				place.addNumber("tool", step.tool);

				const char* const kind = step.kind == Kind::Use ? "use"
					: step.kind == Kind::Chest                  ? "chest"
					: step.kind == Kind::Door                   ? "door"
																: "walk";
				Fields fields;
				if (layout_ == QuestLayout::OneFieldPerLine) {
					block(kind, [&] { writeFields(place); });
				} else {
					fields.add(kind, place.onOneLine());
				}
				if (const auto once = step.once ? nameOf(*step.once) : std::nullopt) {
					fields.addText("once", once);
				}
				addAsks(fields, step.asks);
				addDoes(fields, step.does);
				fields.addPlace("teleport", step.does.teleport);
				Fields otherwise;
				if (step.otherwise) {
					otherwise.addText("says", step.otherwise->says);
					otherwise.addPlace("teleport", step.otherwise->teleport);
				}
				const bool is_table = step.otherwise && step.otherwise->teleport;
				const bool splits = is_table && layout_ == QuestLayout::OneFieldPerLine;
				if (step.otherwise && !splits) {
					fields.add("otherwise", is_table ? otherwise.onOneLine() : quotedText(step.otherwise->says.value_or("")));
				}
				writeFields(fields);
				if (splits) {
					block("otherwise", [&] {
						inside_ = "otherwise.";
						writeFields(otherwise);
						inside_.clear();
					});
				}
			}

			void writeStep(const ScriptStep& step, const QuestNode&) {
				Fields fields;
				fields.addText("script", step.file);
				fields.addTable("needs", needTexts(step.needs));
				fields.addTable("sets", valueTexts(step.sets));
				writeFields(fields);
			}

			void writeLog(const QuestLog& log) {
				begin({.kind = QuestNode::Kind::Log});
				block("log", [&] {
					if (log.starts) {
						field("starts", braced(valueTexts({*log.starts})));
					}
					if (log.one_completes) {
						field("one_completes", "true");
					}
					if (log.missions.empty()) {
						field("missions", "{}");
						return;
					}
					block("missions", [&] {
						for (uint32_t i = 0; i < log.missions.size(); ++i) {
							writeMission(log.missions[i], {.kind = QuestNode::Kind::Mission, .index = i});
						}
					});
				});
			}

			void writeMission(const QuestMission& mission, const QuestNode& node) {
				open(mission.comments, node);
				Fields fields;
				fields.add("name", quotedText(mission.name));
				fields.addText("number", nameOf(mission.number));
				writeFields(fields);
				std::vector<std::string> texts;
				for (const auto& [value, text] : mission.texts) {
					texts.push_back(std::format("[{}] = {}", value, quotedText(text)));
				}
				if (texts.size() < 2) {
					field("texts", braced(texts));
				} else {
					block("texts", [&] {
						for (const std::string& text : texts) {
							line(text + ",");
						}
					});
				}
				close();
			}
		};

	} // namespace

	WrittenQuest WriteQuestFile(const QuestFile& quest, QuestLayout layout) {
		return QuestWriter(quest, layout).write();
	}

	QuestNode NodeAt(const WrittenQuest& written, uint32_t line) {
		const auto after = std::ranges::upper_bound(written.begins, line, {}, &std::pair<uint32_t, QuestNode>::first);
		return after == written.begins.begin() ? QuestNode() : std::prev(after)->second;
	}

	std::string FieldAt(const WrittenQuest& written, uint32_t line) {
		const auto part = std::ranges::upper_bound(written.begins, line, {}, &std::pair<uint32_t, QuestNode>::first);
		const auto after = std::ranges::upper_bound(written.fields, line, {}, &std::pair<uint32_t, std::string>::first);
		if (part == written.begins.begin() || after == written.fields.begin()) {
			return {};
		}
		const auto& [begins, name] = *std::prev(after);
		return begins >= std::prev(part)->first ? name : std::string();
	}

} // namespace rme::quest
