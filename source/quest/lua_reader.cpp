//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/lua_reader.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <iterator>
#include <ranges>
#include <utility>

namespace rme::quest {

	namespace {

		constexpr size_t MAX_DEPTH = 200;

		bool isDigit(char c) {
			return c >= '0' && c <= '9';
		}

		bool isHexDigit(char c) {
			return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
		}

		bool isNameStart(char c) {
			return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
		}

		bool isNamePart(char c) {
			return isNameStart(c) || isDigit(c);
		}

		bool isSpace(char c) {
			return c == ' ' || (c >= '\t' && c <= '\r');
		}

		bool isNewline(char c) {
			return c == '\n' || c == '\r';
		}

		void appendUtf8(std::string& text, uint32_t code) {
			if (code < 0x80) {
				text += static_cast<char>(code);
			} else if (code < 0x800) {
				text += static_cast<char>(0xC0 | (code >> 6));
				text += static_cast<char>(0x80 | (code & 0x3F));
			} else if (code < 0x10000) {
				text += static_cast<char>(0xE0 | (code >> 12));
				text += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
				text += static_cast<char>(0x80 | (code & 0x3F));
			} else {
				text += static_cast<char>(0xF0 | (code >> 18));
				text += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
				text += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
				text += static_cast<char>(0x80 | (code & 0x3F));
			}
		}

		class Lexer {
		public:
			/// `comments` may be null when nobody needs them.
			explicit Lexer(std::string_view source, std::vector<LuaComment>* comments = nullptr) :
				source_(source), comments_(comments), at_(source.starts_with("\xEF\xBB\xBF") ? 3 : 0) {}

			std::expected<std::vector<LuaToken>, ReadError> read() {
				std::vector<LuaToken> tokens;
				while (true) {
					if (!skipBlank()) {
						return std::unexpected(error_);
					}
					LuaToken token;
					token.place = {.begin = static_cast<uint32_t>(at_), .end = static_cast<uint32_t>(at_), .line = line_};
					if (at_ == source_.size()) {
						tokens.push_back(std::move(token));
						return tokens;
					}
					if (!readToken(token)) {
						return std::unexpected(error_);
					}
					token.place.end = static_cast<uint32_t>(at_);
					tokens.push_back(std::move(token));
				}
			}

		private:
			std::string_view source_;
			std::vector<LuaComment>* comments_;
			size_t at_ = 0;
			uint32_t line_ = 1;
			ReadError error_;

			[[nodiscard]] char peek(size_t ahead = 0) const {
				return at_ + ahead < source_.size() ? source_[at_ + ahead] : '\0';
			}

			bool fail(std::string message, uint32_t line) {
				error_ = {.message = std::move(message), .line = line};
				return false;
			}

			/// "\r\n" counts as one line, as in Lua.
			void skipNewline() {
				const char first = source_[at_++];
				if (isNewline(peek()) && peek() != first) {
					++at_;
				}
				++line_;
			}

			bool skipBlank() {
				while (at_ < source_.size()) {
					if (isNewline(peek())) {
						skipNewline();
					} else if (isSpace(peek())) {
						++at_;
					} else if (source_.substr(at_).starts_with("--")) {
						if (!skipComment()) {
							return false;
						}
					} else {
						return true;
					}
				}
				return true;
			}

			bool skipComment() {
				const size_t begin = at_;
				const uint32_t line = line_;
				at_ += 2;
				const auto level = longBracket();
				if (level && !readLongText(*level, nullptr)) {
					return fail("a comment that never ends", line);
				}
				while (!level && at_ < source_.size() && !isNewline(peek())) {
					++at_;
				}
				if (comments_) {
					comments_->push_back({
						.text = std::string(source_.substr(begin, at_ - begin)),
						.place = {.begin = static_cast<uint32_t>(begin), .end = static_cast<uint32_t>(at_), .line = line},
						.is_block = level.has_value(),
					});
				}
				return true;
			}

			/// The number of '=' when a long bracket "[==[" begins here.
			[[nodiscard]] std::optional<size_t> longBracket() const {
				if (peek() != '[') {
					return std::nullopt;
				}
				size_t level = 0;
				while (peek(1 + level) == '=') {
					++level;
				}
				return peek(1 + level) == '[' ? std::optional(level) : std::nullopt;
			}

			/// `text` may be null when nobody needs the content.
			bool readLongText(size_t level, std::string* text) {
				at_ += level + 2;
				if (isNewline(peek())) {
					skipNewline();
				}
				const std::string closing = "]" + std::string(level, '=') + "]";
				while (at_ < source_.size()) {
					if (source_.substr(at_).starts_with(closing)) {
						at_ += closing.size();
						return true;
					}
					if (isNewline(peek())) {
						skipNewline();
						if (text) {
							*text += '\n';
						}
					} else {
						if (text) {
							*text += peek();
						}
						++at_;
					}
				}
				return false;
			}

			bool readToken(LuaToken& token) {
				const char c = peek();
				if (isNameStart(c)) {
					token.kind = LuaToken::Kind::Name;
					const size_t begin = at_;
					while (isNamePart(peek())) {
						++at_;
					}
					token.text = source_.substr(begin, at_ - begin);
					return true;
				}
				if (isDigit(c) || (c == '.' && isDigit(peek(1)))) {
					readNumber(token);
					return true;
				}
				if (c == '"' || c == '\'') {
					token.kind = LuaToken::Kind::Text;
					return readText(token.text);
				}
				if (const auto level = longBracket()) {
					token.kind = LuaToken::Kind::Text;
					const uint32_t begin = line_;
					return readLongText(*level, &token.text) || fail("a text that never ends", begin);
				}
				return readSymbol(token);
			}

			/// Takes everything that touches the number, so "12abc" is one wrong number, as in Lua.
			void readNumber(LuaToken& token) {
				token.kind = LuaToken::Kind::Number;
				const size_t begin = at_;
				const bool hex = peek() == '0' && (peek(1) == 'x' || peek(1) == 'X');
				while (isNamePart(peek()) || peek() == '.') {
					const char c = source_[at_++];
					const bool exponent = hex ? (c == 'p' || c == 'P') : (c == 'e' || c == 'E');
					if (exponent && (peek() == '+' || peek() == '-')) {
						++at_;
					}
				}
				token.text = source_.substr(begin, at_ - begin);
			}

			bool readText(std::string& text) {
				const uint32_t begin = line_;
				const char quote = source_[at_++];
				while (peek() != quote || at_ == source_.size()) {
					if (at_ == source_.size() || isNewline(peek())) {
						return fail("a text that never ends", begin);
					}
					if (peek() != '\\') {
						text += source_[at_++];
					} else if (!readEscape(text)) {
						return false;
					}
				}
				++at_;
				return true;
			}

			bool readEscape(std::string& text) {
				static constexpr std::string_view NAMES = "abfnrtv\\\"'";
				static constexpr std::string_view MEANINGS = "\a\b\f\n\r\t\v\\\"'";
				++at_;
				const char c = peek();
				if (const size_t known = NAMES.find(c); c != '\0' && known != std::string_view::npos) {
					text += MEANINGS[known];
					++at_;
					return true;
				}
				if (isNewline(c)) {
					skipNewline();
					text += '\n';
					return true;
				}
				if (c == 'z') {
					++at_;
					while (isSpace(peek())) {
						if (isNewline(peek())) {
							skipNewline();
						} else {
							++at_;
						}
					}
					return true;
				}
				if (isDigit(c)) {
					uint32_t value = 0;
					for (int digits = 0; digits < 3 && isDigit(peek()); ++digits) {
						value = value * 10 + static_cast<uint32_t>(source_[at_++] - '0');
					}
					text += static_cast<char>(value);
					return value <= 0xFF || fail("a wrong escape in a text", line_);
				}
				if (c == 'x' && isHexDigit(peek(1)) && isHexDigit(peek(2))) {
					text += static_cast<char>(readHex(at_ + 1, at_ + 3));
					at_ += 3;
					return true;
				}
				if (c == 'u' && peek(1) == '{') {
					const size_t end = source_.find('}', at_);
					const size_t begin = at_ + 2;
					if (end != std::string_view::npos && end > begin && end - begin <= 6
						&& std::ranges::all_of(source_.substr(begin, end - begin), isHexDigit)) {
						appendUtf8(text, readHex(begin, end));
						at_ = end + 1;
						return true;
					}
				}
				return fail("a wrong escape in a text", line_);
			}

			[[nodiscard]] uint32_t readHex(size_t begin, size_t end) const {
				uint32_t value = 0;
				std::from_chars(source_.data() + begin, source_.data() + end, value, 16);
				return value;
			}

			bool readSymbol(LuaToken& token) {
				static constexpr std::string_view SYMBOLS[]
					= {"...", "..", "==", "~=", "<=", ">=", "//", "::", "<<", ">>", "+", "-", "*", "/", "%", "^", "#",
					   "&",   "~",  "|",  "<",  ">",  "=",  "(",  ")",  "{",  "}",  "[", "]", ";", ":", ",", "."};
				token.kind = LuaToken::Kind::Symbol;
				for (const std::string_view symbol : SYMBOLS) {
					if (source_.substr(at_).starts_with(symbol)) {
						token.text = symbol;
						at_ += symbol.size();
						return true;
					}
				}
				return fail("a character that does not belong here", line_);
			}
		};

		bool isSymbol(const LuaToken& token, std::string_view text) {
			return token.kind == LuaToken::Kind::Symbol && token.text == text;
		}

		bool isWord(const LuaToken& token, std::string_view text) {
			return token.kind == LuaToken::Kind::Name && token.text == text;
		}

		bool isAnyOf(std::string_view text, std::span<const std::string_view> list) {
			return std::ranges::find(list, text) != list.end();
		}

		bool isBinaryOperator(const LuaToken& token) {
			static constexpr std::string_view SYMBOLS[]
				= {"+", "-", "*", "/", "%", "^", "..", "==", "~=", "<", ">", "<=", ">=", "//", "&", "|", "~", "<<", ">>"};
			return token.kind == LuaToken::Kind::Symbol ? isAnyOf(token.text, SYMBOLS) : isWord(token, "and") || isWord(token, "or");
		}

		bool isUnaryOperator(const LuaToken& token) {
			static constexpr std::string_view SYMBOLS[] = {"-", "#", "~"};
			return token.kind == LuaToken::Kind::Symbol ? isAnyOf(token.text, SYMBOLS) : isWord(token, "not");
		}

		bool isKeyword(const LuaToken& token) {
			static constexpr std::string_view WORDS[]
				= {"and",
				   "break",
				   "do",
				   "else",
				   "elseif",
				   "end",
				   "for",
				   "function",
				   "goto",
				   "if",
				   "in",
				   "local",
				   "not",
				   "or",
				   "repeat",
				   "return",
				   "then",
				   "until",
				   "while"};
			return token.kind == LuaToken::Kind::Name && isAnyOf(token.text, WORDS);
		}

		/// What closes a bracket or block that this token opens.
		std::string_view closerOf(const LuaToken& token) {
			static constexpr std::pair<std::string_view, std::string_view> PAIRS[]
				= {{"(", ")"}, {"[", "]"}, {"{", "}"}, {"function", "end"}, {"if", "end"}, {"do", "end"}, {"repeat", "until"}};
			if (token.kind != LuaToken::Kind::Symbol && token.kind != LuaToken::Kind::Name) {
				return {};
			}
			const auto found = std::ranges::find_if(PAIRS, [&](const auto& pair) { return pair.first == token.text; });
			return found == std::end(PAIRS) ? std::string_view() : found->second;
		}

		bool closesSomething(const LuaToken& token) {
			return isSymbol(token, ")") || isSymbol(token, "]") || isSymbol(token, "}") || isWord(token, "end") || isWord(token, "until");
		}

		std::unexpected<ReadError> notClosed(const LuaToken& opener) {
			return std::unexpected(ReadError{.message = std::format("\"{}\" is never closed", opener.text), .line = opener.place.line});
		}

		std::unexpected<ReadError> notExpected(const LuaToken& token) {
			return std::unexpected(
				ReadError{
					.message = token.kind == LuaToken::Kind::End ? std::string("the file ends too early")
																 : std::format("\"{}\" does not belong here", token.text),
					.line = token.place.line,
				}
			);
		}

		using LuaNumber = std::variant<std::monostate, int64_t, double>;

		/// monostate for something like "12abc".
		LuaNumber numberOf(std::string_view text) {
			const bool hex = text.starts_with("0x") || text.starts_with("0X");
			if (hex) {
				text.remove_prefix(2);
			}
			const char* const end = text.data() + text.size();
			int64_t whole = 0;
			if (const auto read = std::from_chars(text.data(), end, whole, hex ? 16 : 10); read.ec == std::errc() && read.ptr == end) {
				return whole;
			}
			double broken = 0;
			const auto format = hex ? std::chars_format::hex : std::chars_format::general;
			if (const auto read = std::from_chars(text.data(), end, broken, format); read.ec == std::errc() && read.ptr == end) {
				return broken;
			}
			return {};
		}

		class Parser {
		public:
			Parser(std::span<const LuaToken> tokens, size_t at, std::string_view source) : tokens_(tokens), source_(source), at_(at) {}

			std::expected<LuaValue, ReadError> readValue(size_t depth) {
				const size_t begin = at_;
				if (isSymbol(token(), "{")) {
					return readTable(depth + 1);
				}
				if (auto plain = readPlain(); plain && !isBinaryOperator(token())) {
					return std::move(*plain);
				}
				at_ = begin;
				return readCode();
			}

			[[nodiscard]] size_t at() const {
				return at_;
			}

		private:
			std::span<const LuaToken> tokens_;
			std::string_view source_;
			size_t at_;

			[[nodiscard]] const LuaToken& token(size_t ahead = 0) const {
				return tokens_[std::min(at_ + ahead, tokens_.size() - 1)];
			}

			[[nodiscard]] SourcePlace placeSince(size_t begin) const {
				return {.begin = tokens_[begin].place.begin, .end = tokens_[at_ - 1].place.end, .line = tokens_[begin].place.line};
			}

			std::optional<LuaValue> readPlain() {
				const size_t begin = at_;
				LuaValue value;
				if (const bool negative = isSymbol(token(), "-"); negative || token().kind == LuaToken::Kind::Number) {
					const LuaToken& digits = token(negative ? 1 : 0);
					const LuaNumber number = digits.kind == LuaToken::Kind::Number ? numberOf(digits.text) : LuaNumber();
					if (const auto* whole = std::get_if<int64_t>(&number)) {
						value.data = negative ? -*whole : *whole;
					} else if (const auto* broken = std::get_if<double>(&number)) {
						value.data = negative ? -*broken : *broken;
					} else {
						return std::nullopt;
					}
					at_ += negative ? 2 : 1;
				} else if (token().kind == LuaToken::Kind::Text) {
					value.data = token().text;
					++at_;
				} else if (isWord(token(), "true") || isWord(token(), "false")) {
					value.data = token().text == "true";
					++at_;
				} else if (isWord(token(), "nil")) {
					++at_;
				} else {
					return std::nullopt;
				}
				value.place = placeSince(begin);
				return value;
			}

			std::expected<LuaValue, ReadError> readCode() {
				const size_t begin = at_;
				if (const auto error = skipExpression()) {
					return std::unexpected(*error);
				}
				LuaValue value;
				value.place = placeSince(begin);
				value.data = LuaCode{std::string(source_.substr(value.place.begin, value.place.end - value.place.begin))};
				return value;
			}

			std::optional<ReadError> skipExpression() {
				while (true) {
					while (isUnaryOperator(token())) {
						++at_;
					}
					if (const auto error = skipOperand()) {
						return error;
					}
					if (!isBinaryOperator(token())) {
						return std::nullopt;
					}
					++at_;
				}
			}

			std::optional<ReadError> skipOperand() {
				if (isWord(token(), "function") || isSymbol(token(), "(") || isSymbol(token(), "{")) {
					if (const auto error = skipBlock()) {
						return error;
					}
				} else if (token().kind == LuaToken::Kind::Number) {
					if (std::holds_alternative<std::monostate>(numberOf(token().text))) {
						return notExpected(token()).error();
					}
					++at_;
				} else if (
					token().kind == LuaToken::Kind::Text || isSymbol(token(), "...")
					|| (token().kind == LuaToken::Kind::Name && !isKeyword(token()))
				) {
					++at_;
				} else {
					return notExpected(token()).error();
				}
				return skipCallsAndFields();
			}

			std::optional<ReadError> skipCallsAndFields() {
				while (true) {
					if (isSymbol(token(), ".") || isSymbol(token(), ":")) {
						++at_;
						if (token().kind != LuaToken::Kind::Name || isKeyword(token())) {
							return notExpected(token()).error();
						}
						++at_;
					} else if (isSymbol(token(), "(") || isSymbol(token(), "[") || isSymbol(token(), "{")) {
						if (const auto error = skipBlock()) {
							return error;
						}
					} else if (token().kind == LuaToken::Kind::Text) {
						++at_;
					} else {
						return std::nullopt;
					}
				}
			}

			/// From a bracket or "function" to behind its end, whatever is inside.
			std::optional<ReadError> skipBlock() {
				std::vector<size_t> open;
				do {
					if (token().kind == LuaToken::Kind::End) {
						return notClosed(tokens_[open.back()]).error();
					}
					if (!closerOf(token()).empty()) {
						open.push_back(at_);
					} else if (closesSomething(token())) {
						if (closerOf(tokens_[open.back()]) != token().text) {
							return notClosed(tokens_[open.back()]).error();
						}
						open.pop_back();
					}
					++at_;
				} while (!open.empty());
				return std::nullopt;
			}

			std::expected<LuaValue, ReadError> readTable(size_t depth) {
				const size_t begin = at_;
				if (depth > MAX_DEPTH) {
					return std::unexpected(ReadError{.message = "too many tables inside each other", .line = token().place.line});
				}
				++at_;
				std::vector<LuaField> fields;
				int64_t next = 1;
				while (!isSymbol(token(), "}")) {
					if (token().kind == LuaToken::Kind::End) {
						return notClosed(tokens_[begin]);
					}
					auto field = readField(next, depth);
					if (!field) {
						return std::unexpected(field.error());
					}
					fields.push_back(std::move(*field));
					if (isSymbol(token(), ",") || isSymbol(token(), ";")) {
						++at_;
					} else if (token().kind != LuaToken::Kind::End && !isSymbol(token(), "}")) {
						return notExpected(token());
					}
				}
				++at_;
				LuaValue table;
				table.place = placeSince(begin);
				table.data = std::move(fields);
				return table;
			}

			std::expected<LuaField, ReadError> readField(int64_t& next, size_t depth) {
				LuaField field;
				if (token().kind == LuaToken::Kind::Name && isSymbol(token(1), "=")) {
					field.key = token().text;
					at_ += 2;
				} else if (isSymbol(token(), "[")) {
					const LuaToken& opener = token();
					++at_;
					auto key = readValue(depth);
					if (!key) {
						return std::unexpected(key.error());
					}
					if (!isSymbol(token(), "]")) {
						return notClosed(opener);
					}
					++at_;
					if (!isSymbol(token(), "=")) {
						return notExpected(token());
					}
					++at_;
					field.key = keyOf(*key);
				} else {
					field.key = next++;
				}
				auto value = readValue(depth);
				if (!value) {
					return std::unexpected(value.error());
				}
				field.value = std::move(*value);
				return field;
			}

			[[nodiscard]] std::variant<int64_t, std::string, LuaCode> keyOf(const LuaValue& value) const {
				if (const auto* number = std::get_if<int64_t>(&value.data)) {
					return *number;
				}
				if (const auto* text = std::get_if<std::string>(&value.data)) {
					return *text;
				}
				return LuaCode{std::string(source_.substr(value.place.begin, value.place.end - value.place.begin))};
			}
		};

		const LuaValue* findField(const LuaValue& table, const auto& has_key) {
			const auto* fields = std::get_if<std::vector<LuaField>>(&table.data);
			if (!fields) {
				return nullptr;
			}
			const auto last_first = std::views::reverse(*fields);
			const auto found = std::ranges::find_if(last_first, has_key, &LuaField::key);
			return found == last_first.end() ? nullptr : &found->value;
		}

	} // namespace

	std::expected<std::vector<LuaToken>, ReadError> ReadLuaTokens(std::string_view source) {
		return Lexer(source).read();
	}

	std::expected<std::vector<LuaComment>, ReadError> ReadLuaComments(std::string_view source) {
		std::vector<LuaComment> comments;
		if (auto tokens = Lexer(source, &comments).read(); !tokens) {
			return std::unexpected(std::move(tokens.error()));
		}
		return comments;
	}

	bool IsCode(const LuaToken& token, std::string_view text) {
		return token.kind != LuaToken::Kind::Text && token.text == text;
	}

	bool IsLuaKeyword(std::string_view word) {
		return word == "true" || word == "false" || word == "nil"
			|| isKeyword({.kind = LuaToken::Kind::Name, .text = std::string(word), .place = {}});
	}

	bool Follows(std::span<const LuaToken> tokens, size_t at, std::initializer_list<std::string_view> texts) {
		return at <= tokens.size() && tokens.size() - at >= texts.size()
			&& std::ranges::equal(tokens.subspan(at, texts.size()), texts, IsCode);
	}

	std::optional<int64_t> IntegerOf(const LuaToken& token) {
		const LuaNumber number = token.kind == LuaToken::Kind::Number ? numberOf(token.text) : LuaNumber();
		const auto* whole = std::get_if<int64_t>(&number);
		return whole ? std::optional(*whole) : std::nullopt;
	}

	const LuaValue* LuaValue::find(std::string_view key) const {
		return findField(*this, [key](const auto& name) {
			const auto* text = std::get_if<std::string>(&name);
			return text && *text == key;
		});
	}

	const LuaValue* LuaValue::find(int64_t key) const {
		return findField(*this, [key](const auto& name) {
			const auto* number = std::get_if<int64_t>(&name);
			return number && *number == key;
		});
	}

	std::expected<LuaValue, ReadError> ReadLuaValue(std::span<const LuaToken> tokens, size_t& at, std::string_view source) {
		Parser parser(tokens, at, source);
		auto value = parser.readValue(0);
		if (value) {
			at = parser.at();
		}
		return value;
	}

} // namespace rme::quest
