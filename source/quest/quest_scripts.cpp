//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_scripts.h"

#include "quest/lua_code.h"
#include "quest/script_condition.h"

#include <algorithm>
#include <map>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace rme::quest {

	namespace {

		void addOnce(std::vector<ChestItem>& to, const ChestItem& item) {
			if (!std::ranges::contains(to, item.item, &ChestItem::item)) {
				to.push_back(item);
			}
		}

		void addOnce(std::vector<ChestItem>& to, const std::vector<ChestItem>& items) {
			for (const ChestItem& item : items) {
				addOnce(to, item);
			}
		}

		/// `{ id = 2853, count = 1 }`
		std::optional<ChestItem> chestItem(const LuaValue* table) {
			const LuaValue* id = table ? table->find("id") : nullptr;
			const auto* item = id ? std::get_if<int64_t>(&id->data) : nullptr;
			if (!item) {
				return std::nullopt;
			}
			const LuaValue* count = table->find("count");
			const auto* number = count ? std::get_if<int64_t>(&count->data) : nullptr;
			return ChestItem{.item = static_cast<uint32_t>(*item), .count = number ? *number : 1};
		}

		/// `chests` and `named` tables of one file.
		class ChestTables {
		public:
			ChestTables(uint32_t file, ScriptSet& set) : file_(file), set_(set) {}

			/// Looks for chests in a table and in everything inside it. `key` is where the table itself stands.
			void read(const LuaField& field) {
				const auto* fields = std::get_if<std::vector<LuaField>>(&field.value.data);
				if (!fields) {
					return;
				}
				if (auto chest = readChest(field.value)) {
					if (const auto* action_id = std::get_if<int64_t>(&field.key)) {
						chest->action_id = static_cast<uint32_t>(*action_id);
						set_.chests.push_back(std::move(*chest));
					} else if (const auto* name = std::get_if<std::string>(&field.key)) {
						named_.insert_or_assign(*name, Named{.chest = std::move(*chest)});
					}
					return;
				}
				for (const LuaField& inner : *fields) {
					read(inner);
				}
			}

			/// An arm hands the table to onUseQuest.
			void use(std::string_view name, std::optional<uint32_t> action_id, const std::optional<Position>& at, bool certain) {
				const auto found = named_.find(name);
				if (found == named_.end()) {
					return;
				}
				ScriptChest chest = found->second.chest;
				chest.action_id = action_id.value_or(0);
				chest.at = at;
				chest.certain &= certain && action_id.has_value();
				found->second.used = true;
				set_.chests.push_back(std::move(chest));
			}

			void addUnused() {
				for (auto& [name, table] : named_) {
					if (!table.used) {
						table.chest.certain = false;
						set_.chests.push_back(std::move(table.chest));
					}
				}
			}

		private:
			struct Named {
				ScriptChest chest;
				bool used = false;
			};

			uint32_t file_;
			ScriptSet& set_;
			std::map<std::string, Named, std::less<>> named_;

			[[nodiscard]] std::optional<ScriptChest> readChest(const LuaValue& table) const {
				const LuaValue* number = table.find("storageValue");
				const LuaValue* item = table.find("item");
				const auto* known = number ? std::get_if<int64_t>(&number->data) : nullptr;
				if (!known || !item) {
					return std::nullopt;
				}
				ScriptChest chest;
				chest.number = static_cast<uint32_t>(*known);
				chest.where = {.file = file_, .place = table.place};
				addItem(chest, item);
				if (const LuaValue* content = table.find("content")) {
					const auto* inside = std::get_if<std::vector<LuaField>>(&content->data);
					chest.certain &= inside != nullptr;
					for (const LuaField& one : inside ? *inside : std::vector<LuaField>()) {
						addItem(chest, &one.value);
					}
				}
				return chest;
			}

			static void addItem(ScriptChest& chest, const LuaValue* table) {
				if (const auto item = chestItem(table)) {
					chest.items.push_back(*item);
				} else {
					chest.certain = false;
				}
			}
		};

		/// One Action() or MoveEvent() with the function it runs.
		struct Handler {
			std::vector<ScriptTrigger> triggers;
		};

		/// What one arm of a script does.
		struct Arm {
			TokenRange range;
			ScriptCondition condition;
			/// The condition as it was at the last quest value the arm set itself.
			std::optional<ScriptCondition> at_last_set;
			/// Behind an early return whose condition nobody can read.
			bool after_unread = false;
			bool reads = false;
			bool certain = true;
			bool takes_used_item = false;
			std::vector<NumberAssignment> sets;
			/// The numbers that may have been set before it, by the arms around it and by those an earlier "if" ran.
			std::set<uint32_t> changed;
			std::vector<ChestItem> gives;
			std::vector<ChestItem> takes;
		};

		class ScriptReader {
		public:
			ScriptReader(uint32_t file, const LuaFile& lua, ScriptSet& set) :
				file_(file), lua_(lua), tokens_(lua.tokens), set_(set), chests_(file, set) {}

			void read() {
				// The triggers stand behind the function they belong to, so they come first.
				findHandlers();
				findActionIds();
				Arm top;
				for (const LuaStatement& statement : lua_.statements) {
					if (statement.kind == LuaStatement::Kind::Function) {
						readFunction(statement);
					} else {
						readStatement(statement, top);
					}
				}
				if (!lua_.statements.empty()) {
					top.range = {.begin = lua_.statements.front().range.begin, .end = lua_.statements.back().range.end};
					finish(top);
				}
				chests_.addUnused();
				const auto here = [&](const Unread& unread) { return unread.where.file == file_ && MaySetAnyNumber(unread); };
				if (const auto any = std::ranges::find_if(set_.unreadable, here); any != set_.unreadable.end()) {
					AddPossibleSets(tokens_, any->where, set_.unread_sets);
				}
			}

		private:
			uint32_t file_;
			const LuaFile& lua_;
			std::span<const LuaToken> tokens_;
			ScriptSet& set_;
			ChestTables chests_;
			std::vector<Handler> handlers_;
			/// The handler of each function, and whether it runs when someone steps on a tile.
			std::map<const LuaStatement*, std::pair<size_t, bool>> functions_;
			/// Tables with an entry for each place, by the name of their variable.
			std::map<std::string, std::vector<LuaField>, std::less<>> places_;
			/// Triggers of the function that is being read.
			std::vector<ScriptTrigger> triggers_;

			void findActionIds() {
				const auto add = [&](size_t at) {
					if (const auto id = at < tokens_.size() ? IntegerOf(tokens_[at]) : std::nullopt) {
						set_.action_ids.insert(static_cast<uint32_t>(*id));
					}
				};
				for (size_t i = 0; i < tokens_.size(); ++i) {
					if (Follows(tokens_, i, {":", "aid", "("})) {
						for (size_t id = i + 3; !IsCode(tokens_[id], ")") && tokens_[id].kind != LuaToken::Kind::End; ++id) {
							add(id);
						}
					} else if (Follows(tokens_, i, {":", "getActionId", "(", ")"})) {
						if (i + 4 < tokens_.size() && isComparison(tokens_[i + 4])) {
							add(i + 5);
						}
						// The other way round: 1203 == item:getActionId()
						if (i >= 3 && isComparison(tokens_[i - 2])) {
							add(i - 3);
						}
					}
				}
			}

			static bool isComparison(const LuaToken& token) {
				static constexpr std::string_view SIGNS[] = {"==", "~=", "<", "<=", ">", ">="};
				return token.kind == LuaToken::Kind::Symbol && std::ranges::contains(SIGNS, token.text);
			}

			void findHandlers() {
				// Many files declare the same name twice. A function and a trigger belong to the latest one.
				std::map<std::string, size_t, std::less<>> latest;
				for (const LuaStatement& statement : lua_.statements) {
					if (isDeclaration(statement)) {
						readDeclaration(statement, latest);
					} else if (statement.kind == LuaStatement::Kind::Function) {
						const TokenRange& name = statement.names.front();
						const auto handler = latest.find(tokens_[name.begin].text);
						if (handler != latest.end() && name.end - name.begin == 3) {
							functions_[&statement] = {handler->second, tokens_[name.end - 1].text == "onStepIn"};
						}
					} else {
						const bool alone = statement.kind == LuaStatement::Kind::Call;
						for (size_t i = statement.range.begin; i < statement.range.end; ++i) {
							const auto handler = tokens_[i].kind == LuaToken::Kind::Name ? latest.find(tokens_[i].text) : latest.end();
							if (handler != latest.end()) {
								readTriggers(i, alone, handlers_[handler->second]);
							}
						}
					}
				}
			}

			[[nodiscard]] static bool isDeclaration(const LuaStatement& statement) {
				return (statement.kind == LuaStatement::Kind::Local || statement.kind == LuaStatement::Kind::Assign)
					&& statement.names.size() == 1 && statement.values.size() == 1
					&& statement.names.front().end - statement.names.front().begin == 1;
			}

			void readDeclaration(const LuaStatement& statement, std::map<std::string, size_t, std::less<>>& latest) {
				const std::string& name = tokens_[statement.names.front().begin].text;
				size_t at = statement.values.front().begin;
				if (Follows(tokens_, at, {"Action", "("}) || Follows(tokens_, at, {"MoveEvent", "("})) {
					latest.insert_or_assign(name, handlers_.size());
					handlers_.emplace_back();
				} else if (IsCode(tokens_[at], "{")) {
					// The value of a statement has been read once before, so there is no mistake in it.
					const LuaField table{.key = name, .value = ReadLuaValue(tokens_, at, lua_.text).value()};
					chests_.read(table);
					if (statement.kind == LuaStatement::Kind::Local) {
						addPlaces(name, std::get<std::vector<LuaField>>(table.value.data));
					}
				} else {
					latest.erase(name);
				}
			}

			/// Remembers a table with keys such as `[key(33178, 32664, 15)]`.
			void addPlaces(const std::string& name, std::vector<LuaField> fields) {
				std::erase_if(fields, [](const LuaField& field) { return !placeOf(field.key); });
				if (!fields.empty()) {
					places_.insert_or_assign(name, std::move(fields));
				}
			}

			static std::optional<Position> placeOf(const std::variant<int64_t, std::string, LuaCode>& key) {
				const auto* code = std::get_if<LuaCode>(&key);
				const auto tokens = code ? ReadLuaTokens(code->source) : std::vector<LuaToken>();
				// The name, the brackets, three numbers with two commas, and the end.
				if (!tokens || tokens->size() != 9 || tokens->front().kind != LuaToken::Kind::Name || !IsCode((*tokens)[1], "(")
					|| !IsCode((*tokens)[3], ",") || !IsCode((*tokens)[5], ",") || !IsCode((*tokens)[7], ")")) {
					return std::nullopt;
				}
				const auto x = IntegerOf((*tokens)[2]);
				const auto y = IntegerOf((*tokens)[4]);
				const auto z = IntegerOf((*tokens)[6]);
				return x && y && z ? std::optional(Position(static_cast<int>(*x), static_cast<int>(*y), static_cast<int>(*z)))
								   : std::nullopt;
			}

			/// `V.FIELD[1], V.FIELD[2])` at `at`: what is set stands in a table of places. One branch for each entry with the field.
			bool readFromPlaces(size_t at, const Arm& arm) {
				if (tokens_[at].kind != LuaToken::Kind::Name || at + 2 >= tokens_.size()) {
					return false;
				}
				const std::string& rule = tokens_[at].text;
				const std::string& field = tokens_[at + 2].text;
				if (!Follows(tokens_, at + 1, {".", field, "[", "1", "]", ",", rule, ".", field, "[", "2", "]", ")"})) {
					return false;
				}
				std::vector<ScriptBranch> branches;
				std::vector<Unread> unread;
				size_t tables = 0;
				for (const auto& [name, entries] : places_) {
					tables += std::ranges::any_of(entries, [&](const LuaField& entry) { return entry.value.find(field); }) ? 1 : 0;
					for (const LuaField& entry : entries) {
						const LuaValue* set = entry.value.find(field);
						if (!set) {
							continue;
						}
						if (const auto numbers = twoNumbers(*set)) {
							branches.push_back(branchAt(entry, *numbers, arm));
						} else {
							unread.push_back(
								{.where = {.file = file_, .place = set->place}, .kind = Unread::Kind::Number, .hides_quest = true}
							);
						}
					}
				}
				if (tables != 1 || branches.empty()) {
					return false;
				}
				set_.branches.append_range(std::move(branches));
				set_.unreadable.append_range(std::move(unread));
				return true;
			}

			static std::optional<std::pair<int64_t, int64_t>> twoNumbers(const LuaValue& list) {
				const auto* fields = std::get_if<std::vector<LuaField>>(&list.data);
				const LuaValue* first = list.find(1);
				const LuaValue* second = list.find(2);
				const auto* number = first ? std::get_if<int64_t>(&first->data) : nullptr;
				const auto* value = second ? std::get_if<int64_t>(&second->data) : nullptr;
				return fields && fields->size() == 2 && number && value ? std::optional(std::pair(*number, *value)) : std::nullopt;
			}

			[[nodiscard]] ScriptBranch branchAt(const LuaField& entry, const std::pair<int64_t, int64_t>& set, const Arm& arm) const {
				ScriptBranch branch;
				branch.where = {.file = file_, .place = entry.value.place};
				branch.at = placeOf(entry.key);
				branch.needs = arm.condition.needs;
				branch.sets.emplace_back(static_cast<uint32_t>(set.first), set.second);
				branch.certain = arm.condition.certain;
				// The function that sets the number may be a helper, so it can be any of the registered ones.
				for (const LuaStatement& statement : lua_.statements) {
					if (const auto function = functions_.find(&statement); function != functions_.end()) {
						for (ScriptTrigger trigger : handlers_[function->second.first].triggers) {
							trigger.step_on = function->second.second;
							branch.triggers.push_back(trigger);
						}
					}
				}
				return branch;
			}

			/// `NAME:id(1, 2)` at `at`. In a loop the numbers are not known.
			void readTriggers(size_t at, bool alone, Handler& handler) const {
				static constexpr std::pair<std::string_view, ScriptTrigger::Kind> NAMES[]
					= {{"id", ScriptTrigger::Kind::ItemId}, {"aid", ScriptTrigger::Kind::ActionId}, {"uid", ScriptTrigger::Kind::UniqueId}};
				for (const auto& [name, kind] : NAMES) {
					if (!Follows(tokens_, at + 1, {":", name, "("})) {
						continue;
					}
					for (size_t i = at + 4; !IsCode(tokens_[i], ")") && tokens_[i].kind != LuaToken::Kind::End; ++i) {
						const auto id = IntegerOf(tokens_[i]);
						if (id && alone) {
							handler.triggers.push_back({.kind = kind, .id = static_cast<uint32_t>(*id)});
						} else if (!IsCode(tokens_[i], ",")) {
							handler.triggers.push_back({});
							return;
						}
					}
				}
			}

			void readFunction(const LuaStatement& function) {
				const std::vector<ScriptTrigger> outside = std::exchange(triggers_, {});
				if (const auto handler = functions_.find(&function); handler != functions_.end()) {
					const auto [index, step_on] = handler->second;
					triggers_ = handlers_[index].triggers;
					for (ScriptTrigger& trigger : triggers_) {
						trigger.step_on = step_on;
					}
				}
				Arm arm;
				arm.range = function.range;
				readBody(function.arms.front().body, arm);
				finish(arm);
				triggers_ = outside;
			}

			void readBody(const std::vector<LuaStatement>& body, Arm& arm) {
				for (const LuaStatement& statement : body) {
					readStatement(statement, arm);
				}
			}

			void readStatement(const LuaStatement& statement, Arm& arm) {
				switch (statement.kind) {
					case LuaStatement::Kind::Function:
						readFunction(statement);
						break;
					case LuaStatement::Kind::If:
						readIf(statement, arm);
						break;
					case LuaStatement::Kind::Loop:
						for (const TokenRange& value : statement.values) {
							readCode(value, arm);
						}
						readBody(statement.arms.front().body, arm);
						break;
					default:
						readCode(statement.range, arm);
						break;
				}
			}

			void readIf(const LuaStatement& statement, Arm& around) {
				/// For the "else": all arms before it do not run.
				ScriptCondition otherwise;
				std::vector<ScriptCondition> earlier;
				/// Those of the arms that end with a return.
				std::vector<ScriptCondition> returned;
				/// Those of the arms that do not.
				std::vector<ScriptCondition> passed;
				std::set<uint32_t> changed_inside;
				for (const LuaArm& part : statement.arms) {
					const ScriptCondition own = part.condition ? readCondition(*part.condition) : otherwise;
					Arm arm;
					arm.range = part.range;
					ScriptCondition needed = own;
					for (const ScriptCondition& before : earlier) {
						if (part.condition && !own.excludes(before)) {
							addOpposite(needed, before);
						}
					}
					arm.changed = around.changed;
					arm.changed.insert_range(around.sets | std::views::transform(&NumberAssignment::first));
					// The needs of a branch are those before the script runs.
					const auto is_stale = [&](const NumberTest& need) { return arm.changed.contains(need.number); };
					needed.certain &= std::ranges::none_of(needed.needs, is_stale);
					const bool asks_stale = std::ranges::any_of(own.needs, is_stale);
					arm.condition = around.condition;
					arm.condition.add(needed);
					arm.after_unread = around.after_unread;
					arm.reads = needed.asks_number;
					readBody(part.body, arm);
					if (!finish(arm)) {
						addOnce(around.gives, arm.gives);
						addOnce(around.takes, arm.takes);
						around.takes_used_item |= arm.takes_used_item;
					}
					addOpposite(otherwise, own);
					earlier.push_back(own);
					if (part.body.empty() || part.body.back().kind != LuaStatement::Kind::Return) {
						passed.push_back(own);
						changed_inside.insert_range(arm.changed);
						changed_inside.insert_range(arm.sets | std::views::transform(&NumberAssignment::first));
						continue;
					}
					returned.push_back(own);
					returned.back().certain &= !asks_stale;
					// Where an arm before it runs as well, its condition may be true and the script still goes on.
					returned.back().certain &= !part.condition
						|| std::ranges::all_of(passed, [&](const ScriptCondition& before) { return own.excludes(before); });
				}
				around.changed.insert_range(changed_inside);
				for (const ScriptCondition& condition : returned) {
					if (!condition.alwaysTrue()) {
						addOpposite(around.condition, condition);
						around.after_unread |= !around.condition.certain;
					}
				}
			}

			static void addOpposite(ScriptCondition& to, const ScriptCondition& condition) {
				ScriptCondition opposite;
				if (const auto test = condition.opposite()) {
					opposite.needs.push_back(*test);
					opposite.asks_number = true;
				} else {
					opposite.certain = false;
				}
				to.add(opposite);
			}

			ScriptCondition readCondition(const TokenRange& range) {
				const ScriptCondition condition = ReadScriptCondition(tokens_.subspan(range.begin, range.end - range.begin));
				if (condition.computed_number) {
					note(range, Unread::Kind::Number, false);
				}
				return condition;
			}

			void note(const TokenRange& range, Unread::Kind kind, bool sets) {
				set_.unreadable.push_back({.where = {.file = file_, .place = PlaceOf(tokens_, range)}, .kind = kind, .hides_quest = sets});
			}

			/// A statement or value without arms of its own.
			void readCode(const TokenRange& range, Arm& arm) {
				bool inside_function = false;
				bool computed = false;
				bool sets_computed = false;
				for (size_t i = range.begin; i + 2 < range.end; ++i) {
					inside_function |= IsCode(tokens_[i], "function");
					if (tokens_[i].kind != LuaToken::Kind::Name || !IsCode(tokens_[i + 1], "(") || i == 0) {
						continue;
					}
					const bool method = IsCode(tokens_[i - 1], ":");
					const std::string& name = tokens_[i].text;
					const auto first = IntegerOf(tokens_[i + 2]);
					if (method && (name == "setStorageValue" || name == "getStorageValue")) {
						// "100 + i" begins with a number, but is none.
						if (!first || !IsCode(tokens_[i + 3], name == "setStorageValue" ? "," : ")")) {
							const bool unread_set = name == "setStorageValue" && !readFromPlaces(i + 2, arm);
							computed |= unread_set || name == "getStorageValue";
							sets_computed |= unread_set;
							continue;
						}
						if (name == "getStorageValue") {
							arm.reads = true;
							arm.certain = false;
							continue;
						}
						arm.sets.emplace_back(static_cast<uint32_t>(*first), LastArgument(tokens_, i + 3));
						arm.at_last_set = arm.condition;
						arm.certain &= !inside_function;
						if (arm.after_unread) {
							note(range, Unread::Kind::AfterCondition, true);
						}
					} else {
						readItems(i, method, first, arm);
					}
				}
				if (computed) {
					note(range, Unread::Kind::Number, sets_computed);
				}
			}

			/// A call at `at` that gives or takes an item, or opens a chest.
			void readItems(size_t at, bool method, const std::optional<int64_t>& first, Arm& arm) {
				const std::string& name = tokens_[at].text;
				const auto item = [&](size_t count_at) {
					const bool counted = Follows(tokens_, count_at, {","}) && count_at + 1 < tokens_.size();
					return ChestItem{
						.item = static_cast<uint32_t>(*first),
						.count = counted ? IntegerOf(tokens_[count_at + 1]).value_or(1) : 1,
					};
				};
				const bool of_used_item = method && at >= 2 && IsCode(tokens_[at - 2], "item")
					&& (at == 2 || (!IsCode(tokens_[at - 3], ".") && !IsCode(tokens_[at - 3], ":")));
				if (of_used_item && (name == "transform" || name == "remove")) {
					arm.takes_used_item = true;
					const bool plain = first && (IsCode(tokens_[at + 3], ",") || IsCode(tokens_[at + 3], ")"));
					if (name == "transform" && plain) {
						addOnce(arm.gives, {.item = static_cast<uint32_t>(*first), .count = 1});
					}
				} else if (first && ((method && name == "addItem") || Follows(tokens_, at - 1, {".", "createItem"}))) {
					addOnce(arm.gives, item(at + 3));
				} else if (first && method && name == "removeItem") {
					addOnce(arm.takes, item(at + 3));
				} else if (name == "onUseQuest") {
					useChest(at + 1, arm);
				}
			}

			/// `onUseQuest(player, item, NAME)` with the bracket at `at`.
			void useChest(size_t at, const Arm& arm) {
				size_t end = at + 1;
				while (tokens_[end].kind != LuaToken::Kind::End && !IsCode(tokens_[end], ")")) {
					++end;
				}
				if (tokens_[end - 1].kind == LuaToken::Kind::Name && IsCode(tokens_[end - 2], ",")) {
					const std::vector<ScriptTrigger> triggers = triggersOf(arm.condition);
					const bool one = triggers.size() == 1 && triggers.front().kind == ScriptTrigger::Kind::ActionId;
					chests_.use(
						tokens_[end - 1].text,
						one ? std::optional(triggers.front().id) : std::nullopt,
						arm.condition.position(),
						arm.condition.certain
					);
				}
			}

			/// The triggers of the function that pass what the condition asks of the used item.
			[[nodiscard]] std::vector<ScriptTrigger> triggersOf(const ScriptCondition& condition) const {
				std::vector<ScriptTrigger> triggers = triggers_;
				const auto narrow = [&](ScriptTrigger::Kind kind, const std::vector<uint32_t>& ids) {
					if (ids.empty()) {
						return;
					}
					const uint32_t id = ids.back();
					const auto other = std::ranges::find(triggers, ScriptTrigger::Kind::Other, &ScriptTrigger::kind);
					if (std::ranges::contains(triggers, kind, &ScriptTrigger::kind)) {
						std::erase_if(triggers, [&](const ScriptTrigger& trigger) { return trigger.kind == kind && trigger.id != id; });
					} else if (other != triggers.end()) {
						// Registered in a loop: the condition says which one it is.
						*other = {.kind = kind, .id = id, .step_on = other->step_on};
					}
				};
				narrow(ScriptTrigger::Kind::ItemId, condition.item_ids);
				narrow(ScriptTrigger::Kind::ActionId, condition.action_ids);
				return triggers;
			}

			/// Adds the arm as a branch if it reads or sets a quest value.
			bool finish(const Arm& arm) {
				if (!arm.reads && arm.sets.empty()) {
					return false;
				}
				const ScriptCondition& condition = arm.at_last_set ? *arm.at_last_set : arm.condition;
				ScriptBranch branch;
				branch.where = {.file = file_, .place = PlaceOf(tokens_, arm.range)};
				branch.triggers = triggersOf(condition);
				branch.at = condition.position();
				branch.targets = condition.targets;
				branch.needs = condition.needs;
				branch.needs_items = condition.needs_items;
				branch.sets = arm.sets;
				branch.gives = arm.gives;
				branch.takes = arm.takes;
				branch.certain = arm.certain && condition.certain;
				branch.separable = condition.separable;
				if (arm.takes_used_item) {
					const auto used = std::ranges::find(branch.triggers, ScriptTrigger::Kind::ItemId, &ScriptTrigger::kind);
					if (!condition.item_ids.empty()) {
						addOnce(branch.takes, {.item = condition.item_ids.back(), .count = 1});
					} else if (used != branch.triggers.end()) {
						addOnce(branch.takes, {.item = used->id, .count = 1});
					}
				}
				set_.branches.push_back(std::move(branch));
				return true;
			}
		};

		bool standsBefore(const SourceRef& a, const SourceRef& b) {
			return std::tie(a.file, a.place.begin) < std::tie(b.file, b.place.begin);
		}

	} // namespace

	ScriptSet ReadScripts(const ServerFiles& files, const ReadFile& read, std::stop_token stop) {
		ScriptSet set;
		for (const ServerFile& file : files.scripts) {
			if (stop.stop_requested()) {
				break;
			}
			const auto index = static_cast<uint32_t>(set.files.size());
			set.files.push_back(file);
			auto text = read(file.path);
			if (!text) {
				set.problems.push_back({.file = index, .error = {.message = "the file cannot be read", .line = 1}});
				continue;
			}
			const auto lua = ReadLuaFile(*text);
			if (!lua) {
				set.problems.push_back({.file = index, .error = lua.error()});
				AddPossibleSets(set.problems.back(), *text, set.unread_sets);
				continue;
			}
			ScriptReader(index, *lua, set).read();
		}
		std::ranges::sort(set.branches, standsBefore, &ScriptBranch::where);
		std::ranges::stable_sort(set.chests, standsBefore, &ScriptChest::where);
		std::ranges::sort(set.unreadable, standsBefore, &Unread::where);
		return set;
	}

} // namespace rme::quest
