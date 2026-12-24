//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/lua_statements.h"

#include <algorithm>
#include <array>
#include <format>
#include <utility>

namespace rme::quest {

	namespace {

		constexpr size_t MAX_DEPTH = 200;

		class StatementParser {
		public:
			StatementParser(std::span<const LuaToken> tokens, std::string_view source) : tokens_(tokens), source_(source) {}

			std::expected<std::vector<LuaStatement>, ReadError> read() {
				std::vector<LuaStatement> statements;
				if (!readBody(statements, 0) || !(token().kind == LuaToken::Kind::End || failHere())) {
					return std::unexpected(error_);
				}
				return statements;
			}

		private:
			std::span<const LuaToken> tokens_;
			std::string_view source_;
			size_t at_ = 0;
			ReadError error_;

			using Kind = LuaStatement::Kind;

			[[nodiscard]] const LuaToken& token() const {
				return tokens_[std::min(at_, tokens_.size() - 1)];
			}

			[[nodiscard]] bool isName() const {
				return token().kind == LuaToken::Kind::Name;
			}

			[[nodiscard]] bool isWord(std::string_view word) const {
				return isName() && token().text == word;
			}

			bool skipSymbol(std::string_view symbol) {
				const bool found = token().kind == LuaToken::Kind::Symbol && token().text == symbol;
				at_ += found ? 1 : 0;
				return found;
			}

			bool failHere() {
				const bool end = token().kind == LuaToken::Kind::End;
				error_
					= {.message = end ? std::string("the file ends too early") : std::format("\"{}\" does not belong here", token().text),
					   .line = token().place.line};
				return false;
			}

			/// `opener` is the token that began the block.
			bool skipCloser(std::string_view word, size_t opener) {
				if (isWord(word)) {
					++at_;
					return true;
				}
				if (token().kind != LuaToken::Kind::End) {
					return failHere();
				}
				error_ = {.message = std::format("\"{}\" is never closed", tokens_[opener].text), .line = tokens_[opener].place.line};
				return false;
			}

			bool readExpression(std::vector<TokenRange>& to) {
				const size_t begin = at_;
				const auto value = ReadLuaValue(tokens_, at_, source_);
				if (!value) {
					error_ = value.error();
					return false;
				}
				to.push_back({.begin = begin, .end = at_});
				return true;
			}

			bool readExpressions(std::vector<TokenRange>& to) {
				do {
					if (!readExpression(to)) {
						return false;
					}
				} while (skipSymbol(","));
				return true;
			}

			/// Up to a word that ends a block.
			bool readBody(std::vector<LuaStatement>& body, size_t depth) {
				static constexpr std::array ENDS{"end", "else", "elseif", "until"};
				if (depth > MAX_DEPTH) {
					error_ = {.message = "too many blocks inside each other", .line = token().place.line};
					return false;
				}
				while (token().kind != LuaToken::Kind::End && !std::ranges::any_of(ENDS, [&](const char* word) { return isWord(word); })) {
					if (skipSymbol(";")) {
						continue;
					}
					LuaStatement statement;
					statement.range.begin = at_;
					if (!readStatement(statement, depth)) {
						return false;
					}
					statement.range.end = at_;
					if (statement.kind == Kind::Function || statement.kind == Kind::Loop) {
						statement.arms.front().range = statement.range;
					}
					body.push_back(std::move(statement));
				}
				return true;
			}

			bool readStatement(LuaStatement& statement, size_t depth) {
				if (isWord("if")) {
					return readIf(statement, depth);
				}
				if (isWord("local")) {
					++at_;
					return isWord("function") ? readFunction(statement, depth) : readLocal(statement);
				}
				if (isWord("function")) {
					return readFunction(statement, depth);
				}
				if (isWord("for") || isWord("while") || isWord("do") || isWord("repeat")) {
					return readLoop(statement, depth);
				}
				if (isWord("return")) {
					return readReturn(statement);
				}
				if (isWord("break")) {
					++at_;
					return true;
				}
				if (isWord("goto")) {
					++at_;
					return skipName();
				}
				if (skipSymbol("::")) {
					return skipName() && (skipSymbol("::") || failHere());
				}
				return readAssignmentOrCall(statement);
			}

			bool skipName() {
				if (!isName()) {
					return failHere();
				}
				++at_;
				return true;
			}

			bool readIf(LuaStatement& statement, size_t depth) {
				statement.kind = Kind::If;
				const size_t opener = at_;
				do {
					LuaArm& arm = statement.arms.emplace_back();
					arm.range.begin = at_++;
					std::vector<TokenRange> condition;
					if (!readExpression(condition)) {
						return false;
					}
					arm.condition = condition.front();
					if (!skipCloser("then", opener) || !readBody(arm.body, depth + 1)) {
						return false;
					}
					arm.range.end = at_;
				} while (isWord("elseif"));
				if (isWord("else")) {
					LuaArm& arm = statement.arms.emplace_back();
					arm.range.begin = at_++;
					if (!readBody(arm.body, depth + 1)) {
						return false;
					}
					arm.range.end = at_;
				}
				return skipCloser("end", opener);
			}

			bool readLocal(LuaStatement& statement) {
				statement.kind = Kind::Local;
				do {
					statement.names.push_back({.begin = at_, .end = at_ + 1});
					if (!skipName()) {
						return false;
					}
					if (skipSymbol("<") && !(skipName() && (skipSymbol(">") || failHere()))) {
						return false;
					}
				} while (skipSymbol(","));
				return !skipSymbol("=") || readExpressions(statement.values);
			}

			bool readFunction(LuaStatement& statement, size_t depth) {
				statement.kind = Kind::Function;
				const size_t opener = at_++;
				const size_t name = at_;
				do {
					if (!skipName()) {
						return false;
					}
				} while (skipSymbol(".") || skipSymbol(":"));
				statement.names.push_back({.begin = name, .end = at_});
				if (!skipSymbol("(")) {
					return failHere();
				}
				if (!skipSymbol(")")) {
					do {
						if (!skipSymbol("...") && !skipName()) {
							return false;
						}
					} while (skipSymbol(","));
					if (!skipSymbol(")")) {
						return failHere();
					}
				}
				return readBody(statement.arms.emplace_back().body, depth + 1) && skipCloser("end", opener);
			}

			bool readLoop(LuaStatement& statement, size_t depth) {
				statement.kind = Kind::Loop;
				const size_t opener = at_;
				if (isWord("repeat")) {
					++at_;
					return readBody(statement.arms.emplace_back().body, depth + 1) && skipCloser("until", opener)
						&& readExpression(statement.values);
				}
				if (isWord("while")) {
					++at_;
					if (!readExpression(statement.values)) {
						return false;
					}
				} else if (isWord("for")) {
					do {
						++at_;
						statement.names.push_back({.begin = at_, .end = at_ + 1});
						if (!skipName()) {
							return false;
						}
					} while (token().text == "," && token().kind == LuaToken::Kind::Symbol);
					if (isWord("in")) {
						++at_;
					} else if (!skipSymbol("=")) {
						return failHere();
					}
					if (!readExpressions(statement.values)) {
						return false;
					}
				}
				return skipCloser("do", opener) && readBody(statement.arms.emplace_back().body, depth + 1) && skipCloser("end", opener);
			}

			bool readReturn(LuaStatement& statement) {
				statement.kind = Kind::Return;
				++at_;
				const bool nothing = token().kind == LuaToken::Kind::End || isWord("end") || isWord("else") || isWord("elseif")
					|| isWord("until") || (token().kind == LuaToken::Kind::Symbol && token().text == ";");
				return nothing || readExpressions(statement.values);
			}

			bool readAssignmentOrCall(LuaStatement& statement) {
				std::vector<TokenRange> left;
				if (!readExpressions(left)) {
					return false;
				}
				if (skipSymbol("=")) {
					statement.kind = Kind::Assign;
					statement.names = std::move(left);
					return readExpressions(statement.values);
				}
				// Only a call may stand alone: it ends with ")", a text or a table.
				const LuaToken& last = tokens_[at_ - 1];
				const bool call = left.size() == 1 && left.front().end - left.front().begin > 1
					&& (last.kind == LuaToken::Kind::Text
						|| (last.kind == LuaToken::Kind::Symbol && (last.text == ")" || last.text == "}")));
				if (!call) {
					at_ = statement.range.begin;
					return failHere();
				}
				statement.kind = Kind::Call;
				statement.values = std::move(left);
				return true;
			}
		};

	} // namespace

	SourcePlace PlaceOf(std::span<const LuaToken> tokens, const TokenRange& range) {
		const SourcePlace& first = tokens[range.begin].place;
		return {.begin = first.begin, .end = tokens[range.end - 1].place.end, .line = first.line};
	}

	std::expected<std::vector<LuaStatement>, ReadError> ReadLuaStatements(std::span<const LuaToken> tokens, std::string_view source) {
		return StatementParser(tokens, source).read();
	}

	std::expected<LuaFile, ReadError> ReadLuaFile(std::string text) {
		auto tokens = ReadLuaTokens(text);
		if (!tokens) {
			return std::unexpected(tokens.error());
		}
		auto statements = ReadLuaStatements(*tokens, text);
		if (!statements) {
			return std::unexpected(statements.error());
		}
		return LuaFile{.text = std::move(text), .tokens = std::move(*tokens), .statements = std::move(*statements)};
	}

} // namespace rme::quest
