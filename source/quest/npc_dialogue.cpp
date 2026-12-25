//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/npc_dialogue.h"

#include "quest/lua_code.h"

#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <span>
#include <string_view>
#include <utility>

namespace rme::quest {

	namespace {

		std::string lower(std::string_view text) {
			std::string result(text);
			std::ranges::transform(result, result.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
			return result;
		}

		template <typename T, size_t N>
		using Names = std::array<std::pair<std::string_view, T>, N>;

		template <typename T, size_t N>
		std::optional<T> lookUp(const Names<T, N>& names, std::string_view name) {
			const auto found = std::ranges::find(names, name, &std::pair<std::string_view, T>::first);
			return found == names.end() ? std::nullopt : std::optional(found->second);
		}

		bool isOneOf(std::span<const std::string_view> names, std::string_view name) {
			return std::ranges::find(names, name) != names.end();
		}

		std::optional<SessionVar> sessionVar(std::string_view name) {
			static constexpr Names<SessionVar, 5> NAMES{{
				{"topic", SessionVar::Topic},
				{"price", SessionVar::Price},
				{"amount", SessionVar::Amount},
				{"type", SessionVar::Type},
				{"data", SessionVar::Data},
			}};
			return lookUp(NAMES, lower(name));
		}

		std::optional<Compare> comparison(std::string_view name) {
			static constexpr Names<Compare, 8> NAMES{{
				{"=", Compare::Equal},
				{"==", Compare::Equal},
				{"~=", Compare::NotEqual},
				{"<>", Compare::NotEqual},
				{"<", Compare::Less},
				{"<=", Compare::LessEqual},
				{">", Compare::Greater},
				{">=", Compare::GreaterEqual},
			}};
			return lookUp(NAMES, name);
		}

		/// What can stand as a plain text, or as { name = true }.
		std::optional<Expr::Kind> plainKind(std::string_view name) {
			static constexpr Names<Expr::Kind, 6> NAMES{{
				{"hp", Expr::Kind::Hp},
				{"burning", Expr::Kind::Burning},
				{"poison", Expr::Kind::Poison},
				{"countmoney", Expr::Kind::CountMoney},
				{"level", Expr::Kind::Level},
				{"magiclevel", Expr::Kind::MagicLevel},
			}};
			return lookUp(NAMES, name);
		}

		const std::string* textOf(const LuaValue* value) {
			return value ? std::get_if<std::string>(&value->data) : nullptr;
		}

		bool isTrue(const LuaValue* value) {
			const auto* flag = value ? std::get_if<bool>(&value->data) : nullptr;
			return flag && *flag;
		}

		const std::vector<LuaField>* fieldsOf(const LuaValue* value) {
			return value ? std::get_if<std::vector<LuaField>>(&value->data) : nullptr;
		}

		Expr literal(int64_t number) {
			Expr expr;
			expr.kind = Expr::Kind::Literal;
			expr.first = number;
			return expr;
		}

		Expr session(SessionVar var) {
			Expr expr;
			expr.kind = Expr::Kind::Session;
			expr.var = var;
			return expr;
		}

		/// Rules that belong together, on their way into an NPC.
		struct RuleList {
			std::vector<NpcRule> rules;
			std::vector<std::string> catalogs;
			std::vector<Unread> unreadable;
		};

		/// Turns tables of one file into rules, and notes what it cannot read.
		class RuleReader {
		public:
			RuleReader(uint32_t file, std::string_view source, const NamedNumbers& names, RuleList& to) :
				file_(file), source_(source), names_(names), to_(to) {}

			/// A table of rules, or code instead of one.
			void readList(const LuaValue& list) {
				const auto* fields = fieldsOf(&list);
				if (!fields) {
					note(list, Unread::Kind::Answers);
					return;
				}
				for (const LuaField& field : *fields) {
					if (fieldsOf(&field.value)) {
						readRule(field.value);
					} else {
						note(field.value, Unread::Kind::Answers);
					}
				}
			}

		private:
			uint32_t file_;
			std::string_view source_;
			const NamedNumbers& names_;
			RuleList& to_;

			/// Written as a number or as the name of one. The server cuts it to 32 bits.
			[[nodiscard]] std::optional<int64_t> numberOf(const LuaValue* value) const {
				if (const auto* number = value ? std::get_if<int64_t>(&value->data) : nullptr) {
					return static_cast<int32_t>(*number);
				}
				const auto* code = value ? std::get_if<LuaCode>(&value->data) : nullptr;
				const auto known = code ? names_.find(code->source) : names_.end();
				return known == names_.end() ? std::nullopt : std::optional<int64_t>(static_cast<int32_t>(known->second));
			}

			void note(const LuaValue& value, Unread::Kind kind) {
				to_.unreadable.push_back({.where = {.file = file_, .place = value.place}, .kind = kind});
			}

			[[nodiscard]] std::string cut(const LuaValue& value) const {
				return std::string(source_.substr(value.place.begin, value.place.end - value.place.begin));
			}

			void readRule(const LuaValue& table) {
				NpcRule rule;
				rule.where = {.file = file_, .place = table.place};
				eachEntry(table, "when", [&](const LuaValue& entry) { rule.when.push_back(readCondition(entry)); });
				eachEntry(table, "actions", [&](const LuaValue& entry) { rule.actions.push_back(readAction(entry)); });
				to_.rules.push_back(std::move(rule));
			}

			/// Calls `read` for each entry of a list, or once with whatever stands there instead of a list.
			void eachEntry(const LuaValue& table, std::string_view name, const auto& read) {
				const LuaValue* list = table.find(name);
				if (const auto* fields = fieldsOf(list)) {
					for (const LuaField& field : *fields) {
						read(field.value);
					}
				} else {
					read(list ? *list : table);
				}
			}

			Condition readCondition(const LuaValue& entry) {
				if (auto condition = knownCondition(entry)) {
					return std::move(*condition);
				}
				note(entry, Unread::Kind::Condition);
				Condition unknown;
				unknown.texts.push_back(cut(entry));
				return unknown;
			}

			std::optional<Condition> knownCondition(const LuaValue& entry) {
				static constexpr std::string_view SITUATIONS[]
					= {"address", "default", "busy", "vanish", "addressqueue", "address_queue", "queued-address"};
				static constexpr std::string_view PROPERTIES[]
					= {"address",
					   "busy",
					   "vanish",
					   "male",
					   "female",
					   "knight",
					   "paladin",
					   "sorcerer",
					   "druid",
					   "premium",
					   "promoted",
					   "pvpenforced",
					   "nonpvp",
					   "pzblock"};
				Condition condition;
				if (const auto* situation = textOf(entry.find("situation"))) {
					return named(Condition::Kind::Situation, *situation, SITUATIONS);
				}
				if (const auto* words = fieldsOf(entry.find("words"))) {
					condition.kind = Condition::Kind::Words;
					for (const LuaField& word : *words) {
						const auto* text = textOf(&word.value);
						if (!text) {
							return std::nullopt;
						}
						condition.texts.push_back(*text);
					}
					return condition;
				}
				if (isTrue(entry.find("select"))) {
					condition.kind = Condition::Kind::Select;
					return condition;
				}
				if (const auto slot = numberOf(entry.find("capture"))) {
					condition.kind = Condition::Kind::Capture;
					condition.slot = static_cast<uint8_t>(*slot);
					return condition;
				}
				if (const auto* property = textOf(entry.find("property"))) {
					return named(Condition::Kind::Property, *property, PROPERTIES);
				}
				if (const LuaValue* left = entry.find("expr")) {
					const auto* op = textOf(entry.find("op"));
					const auto compare = op ? comparison(*op) : std::nullopt;
					const LuaValue* right = entry.find("rhs");
					if (!compare || !right) {
						return std::nullopt;
					}
					condition.kind = Condition::Kind::Test;
					condition.compare = *compare;
					condition.left = readExpr(*left);
					condition.right = readExpr(*right);
					return condition;
				}
				if (const auto* custom = textOf(entry.find("custom"))) {
					return named(Condition::Kind::Custom, *custom, {});
				}
				return std::nullopt;
			}

			/// Without a list of names every name is right.
			static std::optional<Condition> named(Condition::Kind kind, std::string_view name, std::span<const std::string_view> known) {
				Condition condition;
				condition.kind = kind;
				condition.texts.push_back(lower(name));
				return known.empty() || isOneOf(known, condition.texts.front()) ? std::optional(std::move(condition)) : std::nullopt;
			}

			NpcAction readAction(const LuaValue& entry) {
				// The server refuses a table with more than one key.
				const auto* fields = fieldsOf(&entry);
				const auto* name = fields && fields->size() == 1 ? std::get_if<std::string>(&fields->front().key) : nullptr;
				if (name) {
					NpcAction action;
					action.name = *name;
					if (readKnownAction(action, fields->front().value)) {
						return action;
					}
				}
				note(entry, Unread::Kind::Action);
				NpcAction unknown;
				unknown.name = name ? *name : std::string();
				unknown.text = cut(entry);
				return unknown;
			}

			bool readKnownAction(NpcAction& action, const LuaValue& value) {
				using Kind = NpcAction::Kind;
				static constexpr std::string_view OTHERS[]
					= {"queue",
					   "nop",
					   "startPosition",
					   "hp",
					   "burning",
					   "poison",
					   "effectMe",
					   "effectOpp",
					   "profession",
					   "teachSpell",
					   "bless",
					   "town",
					   "promote",
					   "setString",
					   "summon",
					   "openShop",
					   "listDestinations",
					   "service",
					   "custom"};
				const std::string& name = action.name;
				if (name == "say") {
					action.kind = Kind::Say;
					const auto* text = textOf(&value);
					action.text = text ? *text : std::string();
					return text != nullptr;
				}
				if (name == "set") {
					const auto* var = textOf(value.find("var"));
					const auto known = var ? sessionVar(*var) : std::nullopt;
					const LuaValue* to = value.find("value");
					if (!known || !to) {
						return false;
					}
					action.kind = Kind::Set;
					action.var = *known;
					action.value = readExpr(*to, *known == SessionVar::Price ? Unread::Kind::Price : Unread::Kind::Value);
					return true;
				}
				if (name == "idle" || name == "repeatPrevious" || name == "repeat") {
					action.kind = name == "idle" ? Kind::Idle : Kind::RepeatPrevious;
					return isTrue(&value);
				}
				if (name == "create" || name == "delete") {
					const LuaValue* item = value.find("item");
					if (!item) {
						return false;
					}
					action.kind = name == "create" ? Kind::Create : Kind::Delete;
					action.target = readExpr(*item);
					const LuaValue* count = value.find("count");
					action.value = count ? readExpr(*count) : session(SessionVar::Amount);
					return true;
				}
				if (name == "createMoney" || name == "deleteMoney") {
					action.kind = name == "createMoney" ? Kind::CreateMoney : Kind::DeleteMoney;
					action.value = isTrue(&value) ? session(SessionVar::Price) : readExpr(value, Unread::Kind::Price);
					return true;
				}
				if (name == "setQuestValue") {
					const LuaValue* id = value.find("id");
					const LuaValue* to = value.find("value");
					if (!id || !to) {
						return false;
					}
					action.kind = Kind::SetQuestValue;
					action.target = readExpr(*id, Unread::Kind::Number);
					action.value = readExpr(*to);
					return true;
				}
				if (name == "teleport") {
					action.kind = Kind::Teleport;
					return fieldsOf(&value) != nullptr;
				}
				action.kind = Kind::Other;
				return isOneOf(OTHERS, name) && !std::holds_alternative<LuaCode>(value.data);
			}

			/// `kind` is what it is called when it, or a part of it, cannot be read.
			Expr readExpr(const LuaValue& value, Unread::Kind kind = Unread::Kind::Value) {
				if (auto expr = knownExpr(value, kind)) {
					return std::move(*expr);
				}
				const bool asks_number = value.find("questValue") != nullptr;
				note(value, asks_number ? Unread::Kind::Number : kind);
				// What is only asked for sets nothing.
				to_.unreadable.back().hides_quest = kind == Unread::Kind::Number && !asks_number;
				Expr unknown;
				unknown.source = cut(value);
				return unknown;
			}

			std::optional<Expr> knownExpr(const LuaValue& value, Unread::Kind kind) {
				if (const auto number = numberOf(&value)) {
					return literal(*number);
				}
				if (const auto* broken = std::get_if<double>(&value.data)) {
					// The server takes the nearest number of 32 bits.
					constexpr double LOWEST = std::numeric_limits<int32_t>::min();
					constexpr double HIGHEST = std::numeric_limits<int32_t>::max();
					return literal(static_cast<int64_t>(std::clamp(*broken, LOWEST, HIGHEST)));
				}
				if (const auto* name = textOf(&value)) {
					return exprNamed(lower(*name));
				}
				return fieldsOf(&value) ? exprFromTable(value, kind) : std::nullopt;
			}

			static std::optional<Expr> exprNamed(std::string_view name) {
				Expr expr;
				if (const auto var = sessionVar(name)) {
					return session(*var);
				}
				if (name == "string") {
					expr.kind = Expr::Kind::SessionText;
					return expr;
				}
				if (const auto kind = plainKind(name)) {
					expr.kind = *kind;
					return expr;
				}
				return std::nullopt;
			}

			std::optional<Expr> exprFromTable(const LuaValue& table, Unread::Kind unread) {
				static constexpr std::string_view FLAGS[] = {"hp", "burning", "poison", "countMoney", "level", "magicLevel"};
				static constexpr Names<Expr::Kind, 3> NUMBERS{
					{{"lit", Expr::Kind::Literal}, {"capture", Expr::Kind::Capture}, {"questValue", Expr::Kind::QuestValue}}
				};
				static constexpr Names<Expr::Kind, 3> OF_SOMETHING{
					{{"count", Expr::Kind::Count}, {"spellKnown", Expr::Kind::SpellKnown}, {"spellLevel", Expr::Kind::SpellLevel}}
				};
				Expr expr;
				if (const auto* name = textOf(table.find("session"))) {
					const auto var = sessionVar(*name);
					return var ? std::optional(session(*var)) : std::nullopt;
				}
				if (isTrue(table.find("sessionString"))) {
					expr.kind = Expr::Kind::SessionText;
					return expr;
				}
				for (const std::string_view flag : FLAGS) {
					if (isTrue(table.find(flag))) {
						return exprNamed(lower(flag));
					}
				}
				for (const auto& [name, kind] : NUMBERS) {
					if (const auto number = numberOf(table.find(name))) {
						expr.kind = kind;
						expr.first = *number;
						return expr;
					}
				}
				for (const auto& [name, kind] : OF_SOMETHING) {
					if (const LuaValue* of = table.find(name)) {
						expr.kind = kind;
						expr.parts.push_back(readExpr(*of, unread));
						return expr;
					}
				}
				if (const LuaValue* random = table.find("random")) {
					const auto low = numberOf(random->find(1));
					const auto high = numberOf(random->find(2));
					expr.kind = Expr::Kind::Random;
					expr.first = low.value_or(0);
					expr.second = high.value_or(0);
					return low && high ? std::optional(expr) : std::nullopt;
				}
				if (const LuaValue* discounted = table.find("discounted")) {
					const auto price = numberOf(discounted->find("price"));
					expr.kind = Expr::Kind::Discounted;
					expr.first = price.value_or(0);
					return price ? std::optional(expr) : std::nullopt;
				}
				if (const LuaValue* binary = table.find("binary")) {
					return binaryExpr(*binary, unread);
				}
				return std::nullopt;
			}

			std::optional<Expr> binaryExpr(const LuaValue& binary, Unread::Kind unread) {
				static constexpr Names<Operator, 3> SYMBOLS{{{"+", Operator::Plus}, {"-", Operator::Minus}, {"*", Operator::Times}}};
				const auto* symbol = textOf(binary.find("op"));
				const LuaValue* left = binary.find("lhs");
				const LuaValue* right = binary.find("rhs");
				if (!symbol || !left || !right) {
					return std::nullopt;
				}
				Expr expr;
				expr.kind = Expr::Kind::Binary;
				if (const auto op = lookUp(SYMBOLS, *symbol)) {
					expr.op = *op;
				} else if (const auto compare = comparison(*symbol)) {
					expr.op = Operator::Compare;
					expr.compare = *compare;
				} else {
					return std::nullopt;
				}
				expr.parts.push_back(readExpr(*left, unread));
				expr.parts.push_back(readExpr(*right, unread));
				return expr;
			}
		};

		/// The tokens of one file, compared one after the other.
		class TokenCursor {
		public:
			TokenCursor(std::span<const LuaToken> tokens, size_t at) : tokens_(tokens), at_(at) {}

			/// Skips these names and symbols if they come next.
			bool skip(std::initializer_list<std::string_view> texts) {
				const bool found = Follows(tokens_, at_, texts);
				at_ += found ? texts.size() : 0;
				return found;
			}

			const std::string* take(LuaToken::Kind kind) {
				return tokens_[at_].kind == kind ? &tokens_[at_++].text : nullptr;
			}

			[[nodiscard]] size_t at() const {
				return at_;
			}

		private:
			std::span<const LuaToken> tokens_;
			size_t at_;
		};

		class NpcReader {
		public:
			NpcReader(const ServerFiles& files, const ReadFile& read) : files_(files), read_(read) {}

			void readNpcFile(const ServerFile& file) {
				const uint32_t index = addFile(file);
				const size_t npcs_before = set_.npcs.size();
				const std::optional<Source> source = readSource(index);
				if (!source) {
					return;
				}
				if (auto error = NpcFile(*this, *source).read()) {
					// The server does not load such a file either.
					set_.npcs.resize(npcs_before);
					set_.problems.push_back({.file = index, .error = std::move(*error)});
					AddPossibleSets(set_.problems.back(), source->text, set_.unread_sets);
				} else if (set_.npcs.size() == npcs_before) {
					// A function of a library may make the NPC.
					set_.problems.push_back(
						{.file = index, .error = {.message = "no NpcType(\"name\") in this file", .line = 1}, .is_mistake = false}
					);
					AddPossibleSets(set_.problems.back(), source->text, set_.unread_sets);
				}
			}

			[[nodiscard]] NpcSet take() {
				return std::move(set_);
			}

		private:
			struct Source : LuaFile {
				uint32_t file = 0;
				NamedNumbers names;

				[[nodiscard]] RuleReader into(RuleList& list) const {
					return RuleReader(file, text, names, list);
				}
			};

			/// Follows the statements of one NPC file.
			class NpcFile {
			public:
				NpcFile(NpcReader& reader, const Source& source) :
					reader_(reader), source_(source), npcs_before_(reader.set_.npcs.size()) {}

				/// Returns the mistake that ended it, if any.
				std::optional<ReadError> read() {
					for (const LuaStatement& statement : source_.statements) {
						if (!readDeclaration(statement) && !readCall(statement)) {
							noteCode(statement);
						}
						if (error_) {
							return std::move(error_);
						}
					}
					if (reader_.set_.npcs.size() > npcs_before_) {
						reader_.readCode(source_, reader_.set_.npcs.back().unreadable);
					}
					return std::nullopt;
				}

			private:
				NpcReader& reader_;
				const Source& source_;
				size_t npcs_before_;
				/// Tables that may turn out to hold rules, by the name of their variable.
				std::map<std::string, RuleList, std::less<>> lists_;
				std::optional<ReadError> error_;

				/// Nothing, and `error_`, for a mistake inside the value: what stands inside a call is read here for the first time.
				[[nodiscard]] std::optional<LuaValue> valueAt(size_t at) {
					auto value = ReadLuaValue(source_.tokens, at, source_.text);
					if (!value) {
						error_ = std::move(value.error());
						return std::nullopt;
					}
					return std::move(*value);
				}

				/// `local npc = NpcType("Name")` or `local rules = { … }`.
				bool readDeclaration(const LuaStatement& statement) {
					const bool one = statement.names.size() == 1 && statement.values.size() == 1;
					if (!one || (statement.kind != LuaStatement::Kind::Local && statement.kind != LuaStatement::Kind::Assign)) {
						return false;
					}
					const TokenRange& name = statement.names.front();
					const size_t begin = statement.values.front().begin;
					TokenCursor cursor(source_.tokens, begin);
					if (cursor.skip({"NpcType", "("})) {
						const std::string* npc = cursor.take(LuaToken::Kind::Text);
						if (npc) {
							reader_.set_.npcs.push_back(
								{.name = *npc, .file = source_.file, .has_dialogue = false, .rules = {}, .catalogs = {}, .unreadable = {}}
							);
						}
						return npc != nullptr;
					}
					if (name.end - name.begin != 1 || !cursor.skip({"{"})) {
						return false;
					}
					RuleList list;
					if (const auto value = valueAt(begin)) {
						source_.into(list).readList(*value);
					}
					lists_.insert_or_assign(source_.tokens[name.begin].text, std::move(list));
					return true;
				}

				bool readCall(const LuaStatement& statement) {
					if (statement.kind != LuaStatement::Kind::Call) {
						return false;
					}
					TokenCursor cursor(source_.tokens, statement.range.begin);
					if (cursor.skip({"NpcAppendRules", "("})) {
						const std::string* name = cursor.take(LuaToken::Kind::Name);
						const auto list = name ? lists_.find(*name) : lists_.end();
						if (list == lists_.end() || !cursor.skip({","})) {
							return false;
						}
						append(list->second, cursor, statement);
						return true;
					}
					// "npc:dialogue(NpcDialogue({", whatever the variable is called.
					if (!cursor.take(LuaToken::Kind::Name) || !cursor.skip({":", "dialogue", "("}) || reader_.set_.npcs.empty()) {
						return false;
					}
					reader_.set_.npcs.back().has_dialogue = true;
					if (!cursor.skip({"NpcDialogue", "("})) {
						reader_.set_.npcs.back().unreadable.push_back({.where = whereIs(statement), .kind = Unread::Kind::Answers});
					} else if (const auto dialogue = valueAt(cursor.at())) {
						attach(*dialogue);
					}
					return true;
				}

				void append(RuleList& list, TokenCursor cursor, const LuaStatement& statement) {
					const size_t begin = cursor.at();
					if (!cursor.skip({"NpcCatalogs", "["})) {
						if (const auto value = valueAt(begin)) {
							source_.into(list).readList(*value);
						}
						return;
					}
					const std::string* name = cursor.take(LuaToken::Kind::Text);
					const RuleList* shared = name ? reader_.catalog(*name) : nullptr;
					if (!shared) {
						// Nobody can say that no quest value is in it.
						list.unreadable.push_back({.where = whereIs(statement), .kind = Unread::Kind::SharedAnswers, .hides_quest = true});
						return;
					}
					list.rules.append_range(shared->rules);
					list.unreadable.append_range(shared->unreadable);
					list.catalogs.push_back(*name);
				}

				void attach(const LuaValue& dialogue) {
					const LuaValue* rules = dialogue.find("rules");
					const auto* code = rules ? std::get_if<LuaCode>(&rules->data) : nullptr;
					const auto known = code ? lists_.find(code->source) : lists_.end();
					RuleList list;
					if (known != lists_.end()) {
						list = known->second;
					} else {
						source_.into(list).readList(rules ? *rules : dialogue);
					}
					NpcScript& npc = reader_.set_.npcs.back();
					npc.rules = std::move(list.rules);
					npc.catalogs = std::move(list.catalogs);
					npc.unreadable = std::move(list.unreadable);
				}

				[[nodiscard]] SourceRef whereIs(const LuaStatement& statement) const {
					return {.file = source_.file, .place = PlaceOf(source_.tokens, statement.range)};
				}

				/// Code that mentions a list may change it.
				void noteCode(const LuaStatement& statement) {
					const auto range
						= std::span(source_.tokens).subspan(statement.range.begin, statement.range.end - statement.range.begin);
					for (auto& [name, list] : lists_) {
						const auto mentions
							= [&](const LuaToken& token) { return token.kind == LuaToken::Kind::Name && token.text == name; };
						if (std::ranges::any_of(range, mentions)) {
							list.unreadable.push_back({.where = whereIs(statement), .kind = Unread::Kind::Answers});
						}
					}
				}
			};

			const ServerFiles& files_;
			const ReadFile& read_;
			NpcSet set_;
			/// Without a value: missing or broken.
			std::map<std::string, std::optional<RuleList>, std::less<>> catalogs_;

			uint32_t addFile(const ServerFile& file) {
				set_.files.push_back(file);
				return static_cast<uint32_t>(set_.files.size() - 1);
			}

			std::optional<Source> readSource(uint32_t file) {
				const auto fail = [&](ReadError error) {
					set_.problems.push_back({.file = file, .error = std::move(error)});
					return std::nullopt;
				};
				auto text = read_(set_.files[file].path);
				if (!text) {
					return fail({.message = "the file cannot be read", .line = 1});
				}
				auto lua = ReadLuaFile(*text);
				if (!lua) {
					fail(lua.error());
					AddPossibleSets(set_.problems.back(), *text, set_.unread_sets);
					return std::nullopt;
				}
				NamedNumbers names = FindNamedNumbers(*lua);
				return Source{std::move(*lua), file, std::move(names)};
			}

			/// What the code of a file sets by itself, and what may be behind the places that cannot be read.
			void readCode(const Source& source, std::vector<Unread>& unreadable) {
				for (const StoredValue& stored : FindStoredValues(source, source.names)) {
					const SourceRef where{.file = source.file, .place = stored.place};
					if (stored.number) {
						set_.unread_sets.push_back({.number = *stored.number, .value = stored.value, .where = where});
					} else {
						unreadable.push_back({.where = where, .kind = Unread::Kind::Number, .hides_quest = true});
					}
				}
				const Unread* any = nullptr;
				for (Unread& unread : unreadable) {
					if (unread.where.file != source.file) {
						continue;
					}
					if (unread.kind != Unread::Kind::Number && unread.kind != Unread::Kind::SharedAnswers) {
						unread.hides_quest = HidesQuestValue(source, unread.where.place);
					}
					any = !any && MaySetAnyNumber(unread) ? &unread : any;
				}
				if (any) {
					AddPossibleSets(source.tokens, any->where, set_.unread_sets);
				}
			}

			/// The shared answers of that name, or nullptr when there are none.
			const RuleList* catalog(const std::string& name) {
				auto known = catalogs_.find(name);
				if (known == catalogs_.end()) {
					known = catalogs_.emplace(name, readCatalog(name)).first;
				}
				return known->second ? &*known->second : nullptr;
			}

			std::optional<RuleList> readCatalog(const std::string& name) {
				const auto file = files_.catalogs.find(name);
				if (file == files_.catalogs.end()) {
					return std::nullopt;
				}
				const uint32_t index = addFile(file->second);
				const std::optional<Source> source = readSource(index);
				if (!source) {
					return std::nullopt;
				}
				if (source->statements.empty() || source->statements.back().kind != LuaStatement::Kind::Return
					|| source->statements.back().values.size() != 1) {
					set_.problems.push_back({.file = index, .error = {.message = "the file does not return its rules", .line = 1}});
					AddPossibleSets(set_.problems.back(), source->text, set_.unread_sets);
					return std::nullopt;
				}
				RuleList list;
				size_t at = source->statements.back().values.front().begin;
				// The value of a statement has been read once before, so there is no mistake in it.
				source->into(list).readList(ReadLuaValue(source->tokens, at, source->text).value());
				for (NpcRule& rule : list.rules) {
					rule.catalog = name;
				}
				readCode(*source, list.unreadable);
				return list;
			}
		};

		bool isReadable(const Expr& expr) {
			return expr.kind != Expr::Kind::Unknown && std::ranges::all_of(expr.parts, isReadable);
		}

	} // namespace

	bool IsReadable(const Condition& condition) {
		return condition.kind != Condition::Kind::Unknown && condition.kind != Condition::Kind::Custom
			&& (condition.kind != Condition::Kind::Test || (isReadable(condition.left) && isReadable(condition.right)));
	}

	bool IsReadable(const NpcAction& action) {
		using Kind = NpcAction::Kind;
		switch (action.kind) {
			case Kind::Unknown:
				return false;
			case Kind::Other:
				return action.name != "custom";
			case Kind::Set:
			case Kind::CreateMoney:
			case Kind::DeleteMoney:
				return isReadable(action.value);
			case Kind::Create:
			case Kind::Delete:
			case Kind::SetQuestValue:
				return isReadable(action.target) && isReadable(action.value);
			default:
				return true;
		}
	}

	bool SameName(std::string_view a, std::string_view b) {
		return lower(a) == lower(b);
	}

	std::optional<uint32_t> FindNpc(const NpcSet& set, std::string_view name) {
		for (size_t i = set.npcs.size(); i > 0; --i) {
			if (SameName(set.npcs[i - 1].name, name)) {
				return static_cast<uint32_t>(i - 1);
			}
		}
		return std::nullopt;
	}

	NpcSet ReadNpcs(const ServerFiles& files, const ReadFile& read, std::stop_token stop) {
		NpcReader reader(files, read);
		for (const ServerFile& file : files.npcs) {
			if (stop.stop_requested()) {
				break;
			}
			reader.readNpcFile(file);
		}
		return reader.take();
	}

} // namespace rme::quest
