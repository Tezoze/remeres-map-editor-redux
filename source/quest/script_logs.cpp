//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/script_logs.h"

#include "quest/lua_code.h"

#include <algorithm>
#include <set>
#include <span>
#include <string_view>
#include <utility>
#include <variant>

namespace rme::quest {

	namespace {

		using Fields = std::vector<LuaField>;

		/// Whether the field is there. A field that is nil is not.
		bool isGiven(const LuaValue* value) {
			return value && !std::holds_alternative<std::monostate>(value->data);
		}

		/// A key like that may be any name, so nothing is surely missing in the table.
		bool hasComputedKey(const LuaValue& table) {
			return std::ranges::any_of(std::get<Fields>(table.data), [](const LuaField& field) {
				return std::holds_alternative<LuaCode>(field.key);
			});
		}

		bool mayHave(const LuaValue& table, std::string_view name) {
			return isGiven(table.find(name)) || hasComputedKey(table);
		}

		std::optional<std::string> textOf(const LuaValue* value) {
			const auto* text = value ? std::get_if<std::string>(&value->data) : nullptr;
			return text ? std::optional(*text) : std::nullopt;
		}

		/// The name when the value is nothing else.
		std::optional<std::string> plainName(const LuaValue& value) {
			const auto* code = std::get_if<LuaCode>(&value.data);
			const auto tokens = code ? ReadLuaTokens(code->source) : std::vector<LuaToken>();
			// The other one is the end.
			const bool is_name = tokens && tokens->size() == 2 && tokens->front().kind == LuaToken::Kind::Name;
			return is_name ? std::optional(tokens->front().text) : std::nullopt;
		}

		/// Which names stand for what in a file, and what is done with them.
		class FileNames {
		public:
			explicit FileNames(const LuaFile& lua) : lua_(lua), tokens_(lua.tokens) {
				std::vector<size_t> open;
				for (size_t at = 0; at < tokens_.size(); ++at) {
					track(open, at);
					if (!open.empty() && IsCode(tokens_[open.back()], "{") && isName(at) && Follows(tokens_, at + 1, {"="})) {
						keys_.insert(at);
					}
				}
			}

			/// The innermost statement around the token, or nullptr.
			[[nodiscard]] const LuaStatement* statementAt(size_t at) const {
				const std::vector<Scope> scopes = scopesAt(at);
				return scopes.empty() ? nullptr : scopes.back().statement;
			}

			/// The `local NAME = ...` at the top of the file that the name stands for at that token. Nullptr when anything else may
			/// have given it a value since, or when it is not sure.
			[[nodiscard]] const LuaStatement* localOf(std::string_view name, size_t at) const {
				const std::vector<Scope> scopes = scopesAt(at);
				if (scopes.empty() || isInFunctionOf(*scopes.back().statement, at)) {
					return nullptr;
				}
				for (size_t depth = scopes.size(); depth-- > 0;) {
					const Scope& scope = scopes[depth];
					const auto before = std::span(*scope.body).first(static_cast<size_t>(scope.statement - scope.body->data()));
					const auto last = std::ranges::find_if(before.rbegin(), before.rend(), [&](const LuaStatement& one) {
						return givesValue(one, name);
					});
					if (last != before.rend()) {
						const bool is_plain
							= depth == 0 && last->kind == LuaStatement::Kind::Local && last->names.size() == 1 && last->values.size() == 1;
						return is_plain ? &*last : nullptr;
					}
					if (depth > 0 && isInHead(*scopes[depth - 1].statement, *scope.body, name)) {
						return nullptr;
					}
				}
				return nullptr;
			}

			[[nodiscard]] bool isLocal(std::string_view name) const {
				for (size_t at = 0; at < tokens_.size(); ++at) {
					if (Follows(tokens_, at, {"local", name})) {
						return true;
					}
				}
				return false;
			}

			/// The name at that token only makes a log or hands it over.
			void addHarmless(size_t at) {
				harmless_.insert(at);
			}

			/// Where the name does more than that, and more than registering a log.
			[[nodiscard]] std::vector<size_t> otherUses(std::string_view name) const {
				std::vector<size_t> uses;
				for (size_t at = 0; at < tokens_.size(); ++at) {
					const bool is_field = at > 0 && (IsCode(tokens_[at - 1], ".") || IsCode(tokens_[at - 1], ":"));
					if (isName(at) && tokens_[at].text == name && !is_field && !keys_.contains(at) && !harmless_.contains(at)
						&& !Follows(tokens_, at + 1, {":", "register", "(", ")"})) {
						uses.push_back(at);
					}
				}
				return uses;
			}

		private:
			/// A statement, and the block it stands in.
			struct Scope {
				const std::vector<LuaStatement>* body;
				const LuaStatement* statement;
			};

			const LuaFile& lua_;
			std::span<const LuaToken> tokens_;
			/// Keys of tables, such as "missions" in `{ missions = ... }`.
			std::set<size_t> keys_;
			std::set<size_t> harmless_;

			[[nodiscard]] bool isName(size_t at) const {
				return tokens_[at].kind == LuaToken::Kind::Name;
			}

			/// Keeps the brackets and blocks that are open behind the token.
			void track(std::vector<size_t>& open, size_t at) const {
				if (!CloserOf(tokens_[at]).empty()) {
					open.push_back(at);
				} else if (!open.empty() && IsCode(tokens_[at], CloserOf(tokens_[open.back()]))) {
					open.pop_back();
				}
			}

			static bool contains(const TokenRange& range, size_t at) {
				return range.begin <= at && at < range.end;
			}

			/// From the top of the file to the innermost statement around the token.
			[[nodiscard]] std::vector<Scope> scopesAt(size_t at) const {
				std::vector<Scope> scopes;
				const std::vector<LuaStatement>* body = &lua_.statements;
				while (body) {
					const auto around
						= std::ranges::find_if(*body, [&](const LuaStatement& statement) { return contains(statement.range, at); });
					if (around == body->end()) {
						break;
					}
					scopes.push_back({.body = body, .statement = &*around});
					const auto arm = std::ranges::find_if(around->arms, [&](const LuaArm& one) { return contains(one.range, at); });
					body = arm == around->arms.end() ? nullptr : &arm->body;
				}
				return scopes;
			}

			/// Whether the token stands in a function that is a value inside the statement. Its names are not known here.
			[[nodiscard]] bool isInFunctionOf(const LuaStatement& statement, size_t at) const {
				std::vector<size_t> open;
				for (size_t i = statement.range.begin; i < at; ++i) {
					track(open, i);
				}
				return std::ranges::any_of(open, [&](size_t opener) { return IsCode(tokens_[opener], "function"); });
			}

			[[nodiscard]] bool givesValue(const LuaStatement& statement, std::string_view name) const {
				using Kind = LuaStatement::Kind;
				const bool can = statement.kind == Kind::Local || statement.kind == Kind::Assign || statement.kind == Kind::Function;
				return can && std::ranges::any_of(statement.names, [&](const TokenRange& one) {
						   return one.end - one.begin == 1 && tokens_[one.begin].text == name;
					   });
			}

			/// Whether a function has it as an argument, or a loop as a variable. A name that is only used there counts too.
			[[nodiscard]] bool isInHead(const LuaStatement& statement, const std::vector<LuaStatement>& body, std::string_view name) const {
				for (size_t at = statement.range.begin; at < body.front().range.begin; ++at) {
					if (statement.kind != LuaStatement::Kind::If && isName(at) && tokens_[at].text == name) {
						return true;
					}
				}
				return false;
			}
		};

		/// The logs of one file.
		class LogReader {
		public:
			LogReader(const LuaFile& lua, uint32_t file) :
				lua_(lua), tokens_(lua.tokens), file_(file), numbers_(FindNamedNumbers(lua)), names_(lua) {}

			[[nodiscard]] std::vector<ScriptLog> read() {
				for (size_t at = 0; at < tokens_.size(); ++at) {
					if (Follows(tokens_, at, {"Game", ".", "createQuest", "("})) {
						readCall(at);
					}
				}
				std::vector<ScriptLog> logs;
				logs.reserve(found_.size());
				// Only now it is known what each name is used for.
				std::ranges::for_each(found_, [this](Found& one) { addChanges(one); });
				for (Found& one : found_) {
					logs.push_back(std::move(one.log));
				}
				return logs;
			}

		private:
			struct Found {
				ScriptLog log;
				/// The token where its table begins. Two logs can share one.
				size_t table = 0;
				/// They stand for the whole log, or for its missions only, so code can change it with them.
				std::vector<std::string> names;
				std::vector<std::string> mission_names;
			};
			struct Table {
				LuaValue value;
				std::optional<std::string> name;
			};

			const LuaFile& lua_;
			std::span<const LuaToken> tokens_;
			uint32_t file_;
			NamedNumbers numbers_;
			FileNames names_;
			std::vector<Found> found_;

			void readCall(size_t begin) {
				size_t at = begin + 4;
				const LuaValue name = readArgument(at);
				const LuaValue quest = readArgument(at);
				while (!IsCode(tokens_[at], ")") && at + 1 < tokens_.size()) {
					++at;
				}
				const TokenRange call{.begin = begin, .end = at + 1};
				Found found;
				found.log.where = {.file = file_, .place = PlaceOf(tokens_, call)};
				found.log.name = textOf(&name);
				if (const auto table = tableOf(quest)) {
					found.table = tokenAt(table->value.place);
					if (table->name) {
						found.names.push_back(*table->name);
					}
					readQuest(table->value, found);
				} else {
					found.table = begin;
					markOpen(found.log);
				}
				readResult(call, found);
				found_.push_back(std::move(found));
			}

			/// Anything may happen to the log.
			static void markOpen(ScriptLog& log) {
				log.has_more = true;
				log.number = {.value = std::nullopt, .computed = true};
				log.from = log.number;
			}

			/// Reads the argument at `at` and moves behind it and its comma. Nil when there is none.
			LuaValue readArgument(size_t& at) const {
				if (IsCode(tokens_[at], ")")) {
					return {};
				}
				auto value = ReadLuaValue(tokens_, at, lua_.text);
				if (!value) {
					return {};
				}
				at += IsCode(tokens_[at], ",") ? 1 : 0;
				return std::move(*value);
			}

			[[nodiscard]] size_t tokenAt(const SourcePlace& place) const {
				const auto begin_of = [](const LuaToken& token) { return token.place.begin; };
				return static_cast<size_t>(std::ranges::lower_bound(tokens_, place.begin, {}, begin_of) - tokens_.begin());
			}

			/// The value itself when it is a table, or the table of the `local` it names.
			std::optional<Table> tableOf(const LuaValue& value) {
				if (std::holds_alternative<Fields>(value.data)) {
					return Table{.value = value, .name = std::nullopt};
				}
				const auto name = plainName(value);
				const LuaStatement* local = name ? names_.localOf(*name, tokenAt(value.place)) : nullptr;
				if (!local) {
					return std::nullopt;
				}
				size_t at = local->values.front().begin;
				auto table = ReadLuaValue(tokens_, at, lua_.text);
				if (!table || !std::holds_alternative<Fields>(table->data)) {
					return std::nullopt;
				}
				names_.addHarmless(tokenAt(value.place));
				names_.addHarmless(local->names.front().begin);
				return Table{.value = std::move(*table), .name = *name};
			}

			[[nodiscard]] LogNumber numberIn(const LuaValue& table, std::string_view field) const {
				const LuaValue* value = table.find(field);
				if (!isGiven(value)) {
					return {.value = std::nullopt, .computed = hasComputedKey(table)};
				}
				if (const auto* number = std::get_if<int64_t>(&value->data)) {
					return {.value = *number};
				}
				const auto name = plainName(*value);
				const auto named = name ? numbers_.find(*name) : numbers_.end();
				return named == numbers_.end() ? LogNumber{.value = std::nullopt, .computed = true} : LogNumber{.value = named->second};
			}

			void readQuest(const LuaValue& quest, Found& found) {
				ScriptLog& log = found.log;
				log.number = numberIn(quest, "storageId");
				log.from = numberIn(quest, "storageValue");
				log.decides_itself = mayHave(quest, "isStarted");
				const LuaValue* written = quest.find("missions");
				const auto missions = written ? tableOf(*written) : std::nullopt;
				if (!missions) {
					log.has_more = true;
					return;
				}
				if (missions->name) {
					found.mission_names.push_back(*missions->name);
				}
				log.has_more = hasComputedKey(missions->value);
				// As the server does: from 1 to the first that is not there.
				for (int64_t number = 1; isGiven(missions->value.find(number)); ++number) {
					const LuaValue& mission = *missions->value.find(number);
					if (std::holds_alternative<Fields>(mission.data)) {
						log.missions.push_back(readMission(mission));
					} else {
						log.has_more = true;
					}
				}
			}

			[[nodiscard]] ScriptMission readMission(const LuaValue& written) const {
				ScriptMission mission;
				mission.name = textOf(written.find("name"));
				mission.has_name = mayHave(written, "name");
				mission.number = numberIn(written, "storageId");
				mission.from = numberIn(written, "startValue");
				mission.to = numberIn(written, "endValue");
				mission.decides_itself = mayHave(written, "isStarted") || isGiven(written.find("isCompleted"));
				if (const LuaValue* beyond = written.find("ignoreEndValue"); isGiven(beyond)) {
					const auto* plain = std::get_if<bool>(&beyond->data);
					const bool is_code = std::holds_alternative<LuaCode>(beyond->data);
					mission.decides_itself |= is_code;
					// To Lua everything but false and nil is true.
					mission.completed_beyond = !is_code && (!plain || *plain);
				}
				if (const LuaValue* text = written.find("description"); isGiven(text)) {
					readText(*text, mission);
				} else if (hasComputedKey(written)) {
					mission.text = ScriptMission::Text::Computed;
				}
				return mission;
			}

			void readText(const LuaValue& written, ScriptMission& mission) const {
				mission.text = ScriptMission::Text::Written;
				const auto* fields = std::get_if<Fields>(&written.data);
				if (!fields) {
					const auto fixed = textOf(&written);
					mission.fixed = fixed.value_or("");
					mission.text = fixed ? ScriptMission::Text::Written : ScriptMission::Text::Computed;
					return;
				}
				for (const LuaField& field : *fields) {
					const auto from = keyOf(field);
					const auto text = textOf(&field.value);
					if (from && text) {
						mission.texts[*from] = *text;
					} else {
						mission.text = ScriptMission::Text::Computed;
					}
				}
			}

			/// Its key when it is a number, written or named.
			[[nodiscard]] std::optional<int64_t> keyOf(const LuaField& field) const {
				if (const auto* number = std::get_if<int64_t>(&field.key)) {
					return *number;
				}
				const auto* code = std::get_if<LuaCode>(&field.key);
				const auto named = code ? numbers_.find(code->source) : numbers_.end();
				return named == numbers_.end() ? std::nullopt : std::optional(named->second);
			}

			/// What takes the result of the call can change the log. Only a call that stands alone, or fills one local name, is harmless.
			void readResult(const TokenRange& call, Found& found) {
				using Kind = LuaStatement::Kind;
				const LuaStatement* statement = names_.statementAt(call.begin);
				if (!statement || statement->values.size() != 1 || !isAll(statement->values.front(), call)) {
					markOpen(found.log);
					return;
				}
				if (statement->kind == Kind::Call) {
					return;
				}
				const bool is_set = (statement->kind == Kind::Local || statement->kind == Kind::Assign) && statement->names.size() == 1;
				const TokenRange target = is_set ? statement->names.front() : TokenRange();
				if (target.end - target.begin == 1 && names_.isLocal(tokens_[target.begin].text)) {
					names_.addHarmless(target.begin);
					found.names.push_back(tokens_[target.begin].text);
				} else {
					markOpen(found.log);
				}
			}

			/// Whether the value is the call and nothing else, or only registers what it gives.
			[[nodiscard]] bool isAll(const TokenRange& value, const TokenRange& call) const {
				static constexpr size_t REGISTER = 4;
				return value.begin == call.begin
					&& (value.end == call.end
						|| (value.end == call.end + REGISTER && Follows(tokens_, call.end, {":", "register", "(", ")"})));
			}

			void addChanges(Found& one) const {
				for (const std::string& name : one.mission_names) {
					one.log.has_more |= !names_.otherUses(name).empty();
				}
				for (const Found& other : found_) {
					// The server writes the name into the table, so the last one counts for all.
					if (other.table == one.table) {
						one.log.name = other.log.name;
					}
				}
				for (const std::string& name : one.names) {
					for (const size_t at : names_.otherUses(name)) {
						one.log.has_more = true;
						if (!Follows(tokens_, at + 1, {".", "missions"})) {
							markOpen(one.log);
						}
						if (Follows(tokens_, at + 1, {".", "name", "="})) {
							one.log.name.reset();
						}
					}
				}
			}
		};

	} // namespace

	ScriptLogKey KeyOfScriptLog(const ScriptLogSet& set, size_t log) {
		const ScriptLog& wanted = set.logs[log];
		const auto is_like = [&](const ScriptLog& other) { return other.where.file == wanted.where.file && other.name == wanted.name; };
		return {
			.file = set.files[wanted.where.file].relative,
			.name = wanted.name,
			.before = static_cast<size_t>(std::ranges::count_if(std::span(set.logs).first(log), is_like)),
		};
	}

	std::optional<size_t> FindScriptLog(const ScriptLogSet& set, const ScriptLogKey& key) {
		for (size_t log = 0; log < set.logs.size(); ++log) {
			if (KeyOfScriptLog(set, log) == key) {
				return log;
			}
		}
		return std::nullopt;
	}

	ScriptLogSet ReadScriptLogs(const ServerFiles& files, const ReadFile& read, std::stop_token stop) {
		ScriptLogSet set;
		set.files = files.script_logs;
		for (uint32_t file = 0; file < set.files.size() && !stop.stop_requested(); ++file) {
			auto text = read(set.files[file].path);
			if (!text) {
				set.problems.push_back({.file = file, .error = {.message = "the file cannot be read", .line = 1}});
				continue;
			}
			const auto lua = ReadLuaFile(std::move(*text));
			if (!lua) {
				set.problems.push_back({.file = file, .error = lua.error()});
				continue;
			}
			set.logs.append_range(LogReader(*lua, file).read());
		}
		return set;
	}

} // namespace rme::quest
