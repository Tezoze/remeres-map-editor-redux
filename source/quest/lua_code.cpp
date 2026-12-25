//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/lua_code.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <limits>
#include <set>
#include <string_view>
#include <system_error>

namespace rme::quest {

	namespace {

		/// Finds every name a file gives a value to. Fields such as "a.NAME" do not count.
		class BoundNames {
		public:
			explicit BoundNames(std::span<const LuaToken> tokens) : tokens_(tokens) {
				for (size_t i = 0; i < tokens.size(); ++i) {
					if (IsCode(tokens[i], "function")) {
						addFunction(i + 1);
					} else if (IsCode(tokens[i], "for")) {
						addList(i + 1);
					} else if (IsCode(tokens[i], "local") && !IsCode(tokens[i + 1], "function")) {
						// The "=" behind them is no second time.
						const size_t behind = addList(i + 1);
						i = IsCode(tokens[behind], "=") ? behind : behind - 1;
					} else if (IsCode(tokens[i], "=")) {
						addTargets(i);
					}
				}
			}

			/// The key of a table counts too, and an entry right before one: it is hard to tell them from an assignment.
			[[nodiscard]] size_t times(std::string_view name) const {
				const auto known = times_.find(name);
				return known == times_.end() ? 0 : known->second;
			}

		private:
			std::span<const LuaToken> tokens_;
			std::map<std::string, size_t, std::less<>> times_;

			[[nodiscard]] bool isName(size_t at) const {
				return at < tokens_.size() && tokens_[at].kind == LuaToken::Kind::Name;
			}

			/// `a, b <const>, c` at `at`. Returns the place behind it.
			size_t addList(size_t at) {
				while (isName(at)) {
					++times_[tokens_[at++].text];
					if (IsCode(tokens_[at], "<")) {
						at += 3;
					}
					if (at >= tokens_.size() || !IsCode(tokens_[at], ",")) {
						break;
					}
					++at;
				}
				return at;
			}

			/// `NAME.field(a, b)` at `at`, or no name.
			void addFunction(size_t at) {
				if (isName(at) && IsCode(tokens_[at + 1], "(")) {
					++times_[tokens_[at].text];
				}
				while (at < tokens_.size() && !IsCode(tokens_[at], "(")) {
					++at;
				}
				addList(at + 1);
			}

			/// `a, b[1].c` before the "=" at `at`.
			void addTargets(size_t at) {
				while (at > 0) {
					size_t begin = at - 1;
					while (begin > 0) {
						if (IsCode(tokens_[begin], "]")) {
							while (begin > 0 && !IsCode(tokens_[begin], "[")) {
								--begin;
							}
							begin -= begin > 0 ? 1 : 0;
						} else if (begin > 1 && (IsCode(tokens_[begin - 1], ".") || IsCode(tokens_[begin - 1], ":"))) {
							begin -= 2;
						} else {
							break;
						}
					}
					// Behind another "=" it is a value.
					if (!isName(begin) || (begin > 0 && IsCode(tokens_[begin - 1], "="))) {
						return;
					}
					if (begin + 1 == at) {
						++times_[tokens_[begin].text];
					}
					if (begin == 0 || !IsCode(tokens_[begin - 1], ",")) {
						return;
					}
					at = begin - 1;
				}
			}
		};

		void addSets(const std::set<uint32_t>& numbers, const SourceRef& where, std::vector<UnreadSet>& to) {
			for (const uint32_t number : numbers) {
				to.push_back({.number = number, .value = std::nullopt, .where = where});
			}
		}

		/// Also `quest(...)` and `setQuest(...)`, with which the library NpcTalk of the server writes the same shorter.
		bool isQuestWord(std::span<const LuaToken> tokens, size_t at) {
			static constexpr std::array WORDS{"questValue", "setQuestValue", "getStorageValue", "setStorageValue"};
			static constexpr std::array SHORT_WORDS{"quest", "setQuest"};
			const auto is = [&](const char* word) { return IsCode(tokens[at], word); };
			return std::ranges::any_of(WORDS, is)
				|| (std::ranges::any_of(SHORT_WORDS, is)
					&& (Follows(tokens, at + 1, {"("}) || (at >= 2 && Follows(tokens, at - 2, {"NpcTalk", "."}))));
		}

		/// Looks for the statements that make something with a quest value.
		class QuestMakers {
		public:
			/// `names` are what the piece in question mentions.
			QuestMakers(std::span<const LuaToken> tokens, const std::set<std::string_view>& names) : tokens_(tokens), names_(names) {}

			[[nodiscard]] bool isAnyIn(const std::vector<LuaStatement>& body) const {
				return std::ranges::any_of(body, [&](const LuaStatement& statement) { return isOne(statement); });
			}

		private:
			std::span<const LuaToken> tokens_;
			const std::set<std::string_view>& names_;

			[[nodiscard]] bool isOne(const LuaStatement& statement) const {
				const bool names = std::ranges::any_of(statement.names, [&](const TokenRange& name) { return isNamed(name.begin); });
				const bool changes
					= names || (statement.kind == LuaStatement::Kind::Call && !givesAnswers(statement) && mentions(statement));
				return (changes && hasQuestWord(statement.range))
					|| std::ranges::any_of(statement.arms, [&](const LuaArm& arm) { return isAnyIn(arm.body); });
			}

			[[nodiscard]] bool hasQuestWord(const TokenRange& range) const {
				for (size_t i = range.begin; i < range.end; ++i) {
					if (isQuestWord(tokens_, i)) {
						return true;
					}
				}
				return false;
			}

			[[nodiscard]] bool isNamed(size_t at) const {
				return tokens_[at].kind == LuaToken::Kind::Name && names_.contains(tokens_[at].text);
			}

			[[nodiscard]] bool mentions(const LuaStatement& statement) const {
				for (size_t i = statement.range.begin; i < statement.range.end; ++i) {
					if (isNamed(i)) {
						return true;
					}
				}
				return false;
			}

			/// `NpcAppendRules(...)` or `npc:dialogue(...)`.
			[[nodiscard]] bool givesAnswers(const LuaStatement& statement) const {
				const size_t at = statement.range.begin;
				return Follows(tokens_, at, {"NpcAppendRules", "("}) || Follows(tokens_, at + 1, {":", "dialogue", "("});
			}
		};

	} // namespace

	NamedNumbers FindNamedNumbers(const LuaFile& lua) {
		const BoundNames bound(lua.tokens);
		NamedNumbers numbers;
		for (const LuaStatement& statement : lua.statements) {
			if (statement.kind != LuaStatement::Kind::Local || statement.names.size() != 1 || statement.values.size() != 1) {
				continue;
			}
			const std::string& name = lua.tokens[statement.names.front().begin].text;
			const TokenRange& value = statement.values.front();
			const auto number = value.end - value.begin == 1 ? IntegerOf(lua.tokens[value.begin]) : std::nullopt;
			if (number && bound.times(name) == 1) {
				numbers.emplace(name, *number);
			}
		}
		return numbers;
	}

	std::optional<int64_t> LastArgument(std::span<const LuaToken> tokens, size_t at, const NamedNumbers& names) {
		if (!Follows(tokens, at, {","})) {
			return std::nullopt;
		}
		const bool negative = IsCode(tokens[at + 1], "-");
		const size_t value = at + (negative ? 2 : 1);
		if (value + 1 >= tokens.size() || !IsCode(tokens[value + 1], ")")) {
			return std::nullopt;
		}
		auto number = IntegerOf(tokens[value]);
		if (const auto named = tokens[value].kind == LuaToken::Kind::Name ? names.find(tokens[value].text) : names.end();
			named != names.end()) {
			number = named->second;
		}
		return number ? std::optional(negative ? -*number : *number) : std::nullopt;
	}

	std::vector<StoredValue> FindStoredValues(const LuaFile& lua, const NamedNumbers& names) {
		const std::vector<LuaToken>& tokens = lua.tokens;
		std::vector<StoredValue> values;
		for (size_t i = 0; i + 4 < tokens.size(); ++i) {
			if (!Follows(tokens, i, {":", "setStorageValue", "("})) {
				continue;
			}
			size_t end = i + 3;
			for (size_t open = 1; open > 0 && end + 1 < tokens.size(); ++end) {
				open += IsCode(tokens[end], "(") ? 1 : 0;
				open -= IsCode(tokens[end], ")") ? 1 : 0;
			}
			StoredValue stored;
			stored.place = PlaceOf(tokens, {.begin = i + 1, .end = end});
			const auto named = tokens[i + 3].kind == LuaToken::Kind::Name ? names.find(tokens[i + 3].text) : names.end();
			const auto number = named != names.end() ? std::optional(named->second) : IntegerOf(tokens[i + 3]);
			if (number && IsCode(tokens[i + 4], ",")) {
				stored.number = static_cast<uint32_t>(*number);
				stored.value = LastArgument(tokens, i + 4, names);
			}
			values.push_back(stored);
		}
		return values;
	}

	bool HidesQuestValue(const LuaFile& lua, const SourcePlace& piece) {
		const auto begin = std::ranges::lower_bound(lua.tokens, piece.begin, {}, [](const LuaToken& token) { return token.place.begin; });
		const auto end = std::ranges::lower_bound(lua.tokens, piece.end, {}, [](const LuaToken& token) { return token.place.begin; });
		std::set<std::string_view> names;
		for (auto token = begin; token != end; ++token) {
			if (isQuestWord(lua.tokens, static_cast<size_t>(token - lua.tokens.begin()))) {
				return true;
			}
			if (token->kind == LuaToken::Kind::Name) {
				names.insert(token->text);
			}
		}
		return QuestMakers(lua.tokens, names).isAnyIn(lua.statements);
	}

	std::set<uint32_t> WholeNumbersIn(std::string_view source) {
		std::set<uint32_t> numbers;
		const auto isPart = [](char letter) { return std::isalnum(static_cast<unsigned char>(letter)) || letter == '_'; };
		for (auto at = source.begin(); at != source.end();) {
			const auto begin = std::find_if(at, source.end(), isPart);
			at = std::find_if_not(begin, source.end(), isPart);
			const std::string_view word(begin, at);
			uint32_t number = 0;
			const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), number);
			if (error == std::errc() && end == word.data() + word.size() && number >= 1) {
				numbers.insert(number);
			}
		}
		return numbers;
	}

	bool MaySetAnyNumber(const Unread& unread) {
		using Kind = Unread::Kind;
		static constexpr std::array KINDS{Kind::Action, Kind::Answers, Kind::SharedAnswers, Kind::Number};
		return unread.hides_quest && std::ranges::contains(KINDS, unread.kind);
	}

	void AddPossibleSets(std::span<const LuaToken> tokens, const SourceRef& where, std::vector<UnreadSet>& to) {
		std::set<uint32_t> numbers;
		for (const LuaToken& token : tokens) {
			const auto number = IntegerOf(token);
			if (number && *number >= 1 && *number <= std::numeric_limits<uint32_t>::max()) {
				numbers.insert(static_cast<uint32_t>(*number));
			}
		}
		addSets(numbers, where, to);
	}

	void AddPossibleSets(const FileProblem& problem, std::string_view source, std::vector<UnreadSet>& to) {
		static constexpr std::array WORDS{"questValue", "QuestValue", "storageValue", "StorageValue", "quest(", "setQuest"};
		if (std::ranges::none_of(WORDS, [&](const char* word) { return source.contains(word); })) {
			return;
		}
		// Such a file may have no tokens, so this looks at the text.
		addSets(WholeNumbersIn(source), {.file = problem.file, .place = {.line = problem.error.line}}, to);
	}

} // namespace rme::quest
