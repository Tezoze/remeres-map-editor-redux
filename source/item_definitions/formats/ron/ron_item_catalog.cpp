#include "item_definitions/formats/ron/ron_item_catalog.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <limits>
#include <stdexcept>
#include <utility>

namespace rme::ron {
	namespace {
		// The server's reader stops at the same depth.
		constexpr int MAX_DEPTH = 128;

		// The flags of the server's items_ron.rs. It refuses any other name.
		constexpr std::array<std::string_view, 16> FLAG_NAMES{
			"AlwaysOnTop",
			"Animation",
			"BlockPathFind",
			"BlockProjectile",
			"BlockSolid",
			"Hangable",
			"HasHeight",
			"Horizontal",
			"Light",
			"Moveable",
			"Pickupable",
			"Readable",
			"Rotatable",
			"Stackable",
			"Useable",
			"Vertical",
		};

		class SyntaxError : public std::runtime_error {
			using std::runtime_error::runtime_error;
		};

		constexpr bool isDigit(char ch) {
			return ch >= '0' && ch <= '9';
		}

		constexpr bool isNameStart(char ch) {
			return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_';
		}

		constexpr bool isNameChar(char ch) {
			return isNameStart(ch) || isDigit(ch);
		}

		constexpr bool isSpace(char ch) {
			return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
		}

		/// What a raw name (`r#two-handed`) may have behind its `r#`.
		constexpr bool isRawNameChar(char ch) {
			return isNameChar(ch) || ch == '.' || ch == '+' || ch == '-';
		}

		/// The type that may stand behind an integer: `1070u32`.
		struct IntegerType {
			std::string_view suffix;
			int64_t least;
			int64_t most;
		};

		template <typename T>
		constexpr IntegerType integerType(std::string_view suffix) {
			constexpr uint64_t most = std::numeric_limits<T>::max();
			constexpr uint64_t mostRead = std::numeric_limits<int64_t>::max();
			return {.suffix = suffix, .least = std::numeric_limits<T>::min(), .most = static_cast<int64_t>(std::min(most, mostRead))};
		}

		constexpr std::array INTEGER_TYPES{
			integerType<int8_t>("i8"),
			integerType<int16_t>("i16"),
			integerType<int32_t>("i32"),
			integerType<int64_t>("i64"),
			integerType<uint8_t>("u8"),
			integerType<uint16_t>("u16"),
			integerType<uint32_t>("u32"),
			integerType<uint64_t>("u64"),
		};

		std::optional<int64_t> toInteger(std::string_view digits) {
			const bool negative = digits.starts_with('-');
			if (negative || digits.starts_with('+')) {
				digits.remove_prefix(1);
			}
			int base = 10;
			if (digits.starts_with("0x")) {
				base = 16;
			} else if (digits.starts_with("0o")) {
				base = 8;
			} else if (digits.starts_with("0b")) {
				base = 2;
			}
			if (base != 10) {
				digits.remove_prefix(2);
			}
			if (digits.starts_with('-')) {
				return std::nullopt;
			}
			int64_t number = 0;
			const char* end = digits.data() + digits.size();
			const auto [stop, error] = std::from_chars(digits.data(), end, number, base);
			if (error != std::errc() || stop != end) {
				return std::nullopt;
			}
			return negative ? -number : number;
		}

		bool isNumber(std::string_view digits) {
			if (digits.starts_with('+')) {
				digits.remove_prefix(1);
				if (digits.starts_with('-')) {
					return false;
				}
			}
			double number = 0;
			const char* end = digits.data() + digits.size();
			const auto [stop, error] = std::from_chars(digits.data(), end, number);
			return error != std::errc::invalid_argument && stop == end;
		}

		void appendUtf8(std::string& out, uint32_t code) {
			if (code < 0x80) {
				out += static_cast<char>(code);
				return;
			}
			if (code < 0x800) {
				out += static_cast<char>(0xC0 | (code >> 6));
			} else {
				if (code < 0x10000) {
					out += static_cast<char>(0xE0 | (code >> 12));
				} else {
					out += static_cast<char>(0xF0 | (code >> 18));
					out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
				}
				out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
			}
			out += static_cast<char>(0x80 | (code & 0x3F));
		}

		/// Number of bytes of the character `text` starts with, 0 when that is not valid UTF-8.
		size_t characterLength(std::string_view text) {
			const auto byte = [&](size_t at) { return at < text.size() ? static_cast<uint8_t>(text[at]) : uint8_t{0}; };
			const uint8_t lead = byte(0);
			if (lead < 0x80) {
				return text.empty() ? 0 : 1;
			}
			if (lead < 0xC2 || lead > 0xF4) {
				return 0;
			}
			// These limits keep out overlong forms, surrogates and codes above U+10FFFF.
			const uint8_t least = lead == 0xE0 ? 0xA0 : lead == 0xF0 ? 0x90 : 0x80;
			const uint8_t most = lead == 0xED ? 0x9F : lead == 0xF4 ? 0x8F : 0xBF;
			if (byte(1) < least || byte(1) > most) {
				return 0;
			}
			const size_t length = lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
			for (size_t at = 2; at < length; ++at) {
				if ((byte(at) & 0xC0) != 0x80) {
					return 0;
				}
			}
			return length;
		}

		std::string byteName(char byte) {
			return std::format("byte 0x{:02X}", static_cast<uint8_t>(byte));
		}

		/// Walks through RON text once. Every error is a SyntaxError with the line number.
		class Reader {
		public:
			explicit Reader(std::string_view text) : text(text) {
				checkEncoding();
				skipSpace();
				while (take("#!")) {
					pos = std::min(text.find(']', pos), text.size() - 1) + 1;
					skipSpace();
				}
			}

			[[noreturn]] void fail(size_t at, std::string_view problem) const {
				const auto line = 1 + std::ranges::count(text.substr(0, at), '\n');
				throw SyntaxError(std::format("line {}: {}", line, problem));
			}

			[[nodiscard]] size_t position() const {
				return pos;
			}

			void end() {
				if (pos < text.size()) {
					expected("the end of the file");
				}
			}

			/// `Name(field: ..., )`; the name may be left out.
			template <typename OnField>
			void namedRecord(std::string_view name, OnField&& onField) {
				const size_t start = pos;
				if (const std::string_view written = identifier(); !written.empty() && written != name) {
					fail(start, std::format("expected {}, found {}", name, written));
				}
				if (!take("(")) {
					expected(std::format("{}(", name));
				}
				record(onField);
			}

			template <typename OnEntry>
			void list(OnEntry&& onEntry) {
				if (!take("[")) {
					expected("'['");
				}
				separated("]", onEntry);
			}

			Value value() {
				if (depth == MAX_DEPTH) {
					fail(pos, "too many values inside each other");
				}
				++depth;
				Value result = anyValue();
				--depth;
				return result;
			}

			void skipValue() {
				static_cast<void>(value());
			}

			/// Reads the value of a record's field. A field that is `None` is left out.
			void fieldInto(Fields& fields, std::string_view field) {
				Value read = value();
				if (read.name != "None") {
					fields.emplace(field, std::move(read));
				}
			}

		private:
			std::string_view text;
			size_t pos = 0;
			int depth = 0;

			[[noreturn]] void expected(std::string_view what) const {
				if (pos >= text.size()) {
					fail(text.size(), std::format("expected {}, found the end of the file", what));
				}
				const std::string_view found = text.substr(pos, characterLength(text.substr(pos)));
				const bool visible = static_cast<uint8_t>(found.front()) >= ' ';
				fail(pos, std::format("expected {}, found {}", what, visible ? std::format("'{}'", found) : byteName(found.front())));
			}

			/// Like the server, takes only UTF-8 without a byte order mark.
			void checkEncoding() const {
				if (text.starts_with("\xEF\xBB\xBF")) {
					fail(0, "the file starts with a byte order mark; save it as UTF-8 without one");
				}
				for (size_t at = 0; at < text.size();) {
					const size_t length = characterLength(text.substr(at));
					if (length == 0) {
						fail(at, std::format("{} is not valid UTF-8; save the file as UTF-8", byteName(text[at])));
					}
					at += length;
				}
			}

			[[nodiscard]] char peek(size_t ahead = 0) const {
				return pos + ahead < text.size() ? text[pos + ahead] : '\0';
			}

			void skipSpace() {
				while (pos < text.size()) {
					if (isSpace(text[pos])) {
						++pos;
					} else if (peek() == '/' && peek(1) == '/') {
						pos = std::min(text.find('\n', pos), text.size());
					} else if (peek() == '/' && peek(1) == '*') {
						skipBlockComment();
					} else {
						return;
					}
				}
			}

			void skipBlockComment() {
				const size_t start = pos;
				int open = 0;
				do {
					const std::string_view next = text.substr(pos, 2);
					if (next.size() < 2) {
						fail(start, "comment is not closed");
					}
					const bool opens = next == "/*";
					const bool closes = next == "*/";
					open += opens ? 1 : 0;
					open -= closes ? 1 : 0;
					pos += opens || closes ? 2 : 1;
				} while (open > 0);
			}

			/// Skips `token` and the space behind it.
			bool take(std::string_view token) {
				if (!text.substr(pos).starts_with(token)) {
					return false;
				}
				pos += token.size();
				skipSpace();
				return true;
			}

			[[nodiscard]] bool atRawName() const {
				return peek() == 'r' && peek(1) == '#' && isRawNameChar(peek(2));
			}

			/// "" when the next text is not a name. A raw name is given without its `r#`.
			std::string_view identifier() {
				const bool raw = atRawName();
				pos += raw ? 2 : 0;
				const size_t start = pos;
				if (raw) {
					while (isRawNameChar(peek())) {
						++pos;
					}
				} else if (isNameStart(peek())) {
					while (isNameChar(peek())) {
						++pos;
					}
				}
				const std::string_view name = text.substr(start, pos - start);
				skipSpace();
				return name;
			}

			/// Entries with commas between them up to `close`, whose opening bracket was read.
			template <typename OnEntry>
			void separated(std::string_view close, OnEntry&& onEntry) {
				while (!take(close)) {
					onEntry();
					if (!take(",")) {
						if (!take(close)) {
							expected(std::format("',' or '{}'", close));
						}
						return;
					}
				}
			}

			template <typename OnField>
			void record(OnField&& onField) {
				std::vector<std::string_view> seen;
				separated(")", [&] {
					const size_t start = pos;
					const std::string_view field = identifier();
					if (field.empty()) {
						expected("a field name or ')'");
					}
					if (std::ranges::contains(seen, field)) {
						fail(start, std::format("field {} is there twice", field));
					}
					seen.push_back(field);
					if (!take(":")) {
						expected(std::format("':' after {}", field));
					}
					onField(field);
				});
			}

			Value anyValue() {
				const char next = peek();
				if (next == '"' || (next == 'r' && !atRawName() && (peek(1) == '"' || peek(1) == '#'))) {
					return {.data = string(), .name = {}};
				}
				if (isDigit(next) || next == '-' || next == '+') {
					return number();
				}
				if (take("[")) {
					return {.data = values("]"), .name = {}};
				}
				if (take("{")) {
					return {.data = map(), .name = {}};
				}
				const std::string_view name = identifier();
				if (take("(")) {
					return group(name);
				}
				if (name.empty()) {
					expected("a value");
				}
				if (name == "true" || name == "false") {
					return {.data = name == "true", .name = {}};
				}
				return {.data = std::string(name), .name = std::string(name)};
			}

			/// `Name(...)` with fields, or with values only.
			Value group(std::string_view name) {
				const size_t start = pos;
				const bool hasFields = peek() == ')' || (!identifier().empty() && peek() == ':');
				pos = start;
				if (hasFields) {
					Fields fields;
					record([&](std::string_view field) { fieldInto(fields, field); });
					return {.data = std::move(fields), .name = std::string(name)};
				}
				std::vector<Value> entries = values(")");
				if (name == "Some" && entries.size() == 1) {
					return std::move(entries.front());
				}
				return {.data = std::move(entries), .name = std::string(name)};
			}

			std::vector<Value> values(std::string_view close) {
				std::vector<Value> entries;
				separated(close, [&] { entries.push_back(value()); });
				return entries;
			}

			Fields map() {
				Fields entries;
				separated("}", [&] {
					const size_t start = pos;
					const Value key = value();
					std::string keyText;
					if (const auto* written = std::get_if<std::string>(&key.data)) {
						keyText = *written;
					} else if (const auto* number = std::get_if<int64_t>(&key.data)) {
						keyText = std::to_string(*number);
					} else {
						fail(start, "expected a text or a number as key");
					}
					if (!take(":")) {
						expected("':'");
					}
					entries.insert_or_assign(std::move(keyText), value());
				});
				return entries;
			}

			Value number() {
				const size_t start = pos;
				while (isNameChar(peek()) || peek() == '.' || peek() == '-' || peek() == '+') {
					++pos;
				}
				const std::string_view written = text.substr(start, pos - start);
				skipSpace();
				const auto type
					= std::ranges::find_if(INTEGER_TYPES, [&](const IntegerType& entry) { return written.ends_with(entry.suffix); });
				const bool typed = type != INTEGER_TYPES.end();
				std::string digits(written.substr(0, written.size() - (typed ? type->suffix.size() : 0)));
				std::erase(digits, '_');
				const auto integer = toInteger(digits);
				if (typed && (!integer || *integer < type->least || *integer > type->most)) {
					fail(start, std::format("{} is not a number of type {}", written, type->suffix));
				}
				if (integer) {
					return {.data = *integer, .name = {}};
				}
				if (!isNumber(digits)) {
					fail(start, std::format("{} is not a number", written));
				}
				return {.data = std::string(written), .name = {}};
			}

			std::string string() {
				const size_t start = pos;
				if (peek() == 'r') {
					return rawString();
				}
				++pos;
				std::string out;
				while (true) {
					const size_t stop = text.find_first_of("\"\\", pos);
					if (stop == std::string_view::npos) {
						fail(start, "text is not closed");
					}
					out += text.substr(pos, stop - pos);
					pos = stop + 1;
					if (text[stop] == '"') {
						skipSpace();
						return out;
					}
					escape(out);
				}
			}

			std::string rawString() {
				const size_t start = pos++;
				std::string close = "\"";
				while (peek() == '#') {
					close += '#';
					++pos;
				}
				if (peek() != '"') {
					expected("'\"'");
				}
				++pos;
				const size_t stop = text.find(close, pos);
				if (stop == std::string_view::npos) {
					fail(start, "text is not closed");
				}
				std::string out(text.substr(pos, stop - pos));
				pos = stop + close.size();
				skipSpace();
				return out;
			}

			/// What follows a backslash in a text.
			void escape(std::string& out) {
				const size_t start = pos;
				const char kind = peek();
				++pos;
				switch (kind) {
					case '"':
					case '\'':
					case '\\':
						out += kind;
						return;
					case 'n':
						out += '\n';
						return;
					case 'r':
						out += '\r';
						return;
					case 't':
						out += '\t';
						return;
					case '0':
						out += '\0';
						return;
					case '\n':
					case '\r':
						while (isSpace(peek())) {
							++pos;
						}
						return;
					case 'x':
						escapedBytes(out, start);
						return;
					case 'u': {
						const bool opened = peek() == '{';
						++pos;
						const uint32_t code = opened ? hex(start, 1, 6) : 0;
						if (!opened || peek() != '}' || code > 0x10FFFF || (code >= 0xD800 && code < 0xE000)) {
							break;
						}
						++pos;
						appendUtf8(out, code);
						return;
					}
					default:
						break;
				}
				fail(start, "unknown character after '\\' in a text");
			}

			/// One character written as its UTF-8 bytes: `\xC3\xA3`. The first `\x` was read.
			void escapedBytes(std::string& out, size_t escapeStart) {
				std::string bytes(1, static_cast<char>(hex(escapeStart, 2, 2)));
				while (characterLength(bytes) == 0 && bytes.size() < 4 && text.substr(pos).starts_with("\\x")) {
					pos += 2;
					bytes += static_cast<char>(hex(escapeStart, 2, 2));
				}
				if (characterLength(bytes) == 0) {
					fail(escapeStart, "the '\\x' bytes in a text are not a UTF-8 character");
				}
				out += bytes;
			}

			uint32_t hex(size_t escapeStart, size_t fewest, size_t most) {
				const std::string_view digits = text.substr(std::min(pos, text.size()), most);
				uint32_t code = 0;
				const auto stop = std::from_chars(digits.data(), digits.data() + digits.size(), code, 16).ptr;
				const auto count = static_cast<size_t>(stop - digits.data());
				if (count < fewest) {
					fail(escapeStart, "too few digits after '\\' in a text");
				}
				pos += count;
				return code;
			}
		};

		/// A row or a change of a row before its flags are taken out of the fields.
		struct RawRow {
			uint16_t id = 0;
			size_t start = 0;
			Fields fields;
		};

		struct Change {
			RawRow row;
			std::vector<std::string> unset;
			std::vector<std::string> removeFlags;
			std::vector<std::string> addFlags;
		};

		RawRow readRow(Reader& reader, std::string_view kind) {
			RawRow row{.id = 0, .start = reader.position(), .fields = {}};
			reader.namedRecord(kind, [&](std::string_view field) { reader.fieldInto(row.fields, field); });
			const auto id = row.fields.extract("id");
			const int64_t* number = id ? std::get_if<int64_t>(&id.mapped().data) : nullptr;
			if (!number || *number < 0 || *number > std::numeric_limits<uint16_t>::max()) {
				reader.fail(row.start, std::format("{} needs an id from 0 to 65535", kind));
			}
			row.id = static_cast<uint16_t>(*number);
			return row;
		}

		/// Takes a list of plain names (`[Moveable, Stackable]`) out of the row.
		std::vector<std::string> takeNames(const Reader& reader, RawRow& row, std::string_view field) {
			const auto found = row.fields.find(field);
			if (found == row.fields.end()) {
				return {};
			}
			std::vector<std::string> names;
			const auto* entries = std::get_if<std::vector<Value>>(&found->second.data);
			if (!entries || std::ranges::any_of(*entries, [](const Value& entry) {
					return !std::holds_alternative<std::string>(entry.data) || entry.name.empty();
				})) {
				reader.fail(row.start, std::format("{} of item id {} must be a list of names", field, row.id));
			}
			for (const Value& entry : *entries) {
				names.push_back(entry.name);
			}
			row.fields.erase(found);
			return names;
		}

		/// Takes a list of flags out of the row. A misspelled one would otherwise be ignored in silence.
		std::vector<std::string> takeFlags(const Reader& reader, RawRow& row, std::string_view field) {
			std::vector<std::string> flags = takeNames(reader, row, field);
			for (const std::string& flag : flags) {
				if (!std::ranges::contains(FLAG_NAMES, flag)) {
					reader.fail(row.start, std::format("item id {} has the unknown flag {} in {}", row.id, flag, field));
				}
			}
			return flags;
		}

		/// Reads a list of rows whose ids `below` must not have.
		Catalog readItems(Reader& reader, const Catalog& below) {
			Catalog items;
			reader.list([&] {
				RawRow raw = readRow(reader, "Item");
				if (!raw.fields.contains("name")) {
					reader.fail(raw.start, std::format("item id {} has no name", raw.id));
				}
				const std::vector<std::string> flags = takeFlags(reader, raw, "flags");
				ItemRow row{.id = raw.id, .fields = std::move(raw.fields), .flags = Flags(flags.begin(), flags.end())};
				if (below.contains(raw.id) || !items.try_emplace(raw.id, std::move(row)).second) {
					reader.fail(raw.start, std::format("duplicate item id {}", raw.id));
				}
			});
			return items;
		}

		Change readChange(Reader& reader) {
			Change change;
			change.row = readRow(reader, "Change");
			change.unset = takeNames(reader, change.row, "unset");
			change.removeFlags = takeFlags(reader, change.row, "remove_flags");
			change.addFlags = takeFlags(reader, change.row, "add_flags");
			if (change.row.fields.contains("flags")) {
				reader.fail(change.row.start, std::format("change of item id {} must use add_flags and remove_flags", change.row.id));
			}
			for (const std::string_view field : {"id", "name", "flags"}) {
				if (std::ranges::contains(change.unset, field)) {
					reader.fail(change.row.start, std::format("change of item id {} cannot unset {}", change.row.id, field));
				}
			}
			return change;
		}

		/// Reads a list of changes to different rows, all of which `below` must have.
		std::vector<Change> readChanges(Reader& reader, const Catalog& below) {
			std::vector<Change> changes;
			std::set<uint16_t> seen;
			reader.list([&] {
				Change change = readChange(reader);
				const uint16_t id = change.row.id;
				if (!seen.insert(id).second) {
					reader.fail(change.row.start, std::format("item id {} is changed twice", id));
				}
				if (!below.contains(id)) {
					reader.fail(change.row.start, std::format("changes item id {}, which the catalog below does not have", id));
				}
				changes.push_back(std::move(change));
			});
			return changes;
		}

		void applyChange(ItemRow& row, Change change) {
			for (const std::string& field : change.unset) {
				row.fields.erase(field);
			}
			for (const std::string& flag : change.removeFlags) {
				row.flags.erase(flag);
			}
			row.flags.insert(change.addFlags.begin(), change.addFlags.end());
			for (auto& [field, value] : change.row.fields) {
				row.fields.insert_or_assign(field, std::move(value));
			}
		}

		const Value* findField(const ItemRow& row, std::string_view field) {
			const auto found = row.fields.find(field);
			return found == row.fields.end() ? nullptr : &found->second;
		}
	} // namespace

	std::optional<int64_t> ItemRow::integer(std::string_view field) const {
		const Value* value = findField(*this, field);
		const auto* number = value ? std::get_if<int64_t>(&value->data) : nullptr;
		return number ? std::optional(*number) : std::nullopt;
	}

	std::string_view ItemRow::text(std::string_view field) const {
		const Value* value = findField(*this, field);
		const auto* written = value ? std::get_if<std::string>(&value->data) : nullptr;
		return written ? std::string_view(*written) : std::string_view();
	}

	bool ItemRow::isTrue(std::string_view field) const {
		const Value* value = findField(*this, field);
		const auto* truth = value ? std::get_if<bool>(&value->data) : nullptr;
		return truth && *truth;
	}

	bool ItemRow::has(std::string_view flag) const {
		return flags.contains(flag);
	}

	std::expected<Catalog, std::string> ParseCatalog(std::string_view text) {
		try {
			Reader reader(text);
			const size_t start = reader.position();
			std::optional<Catalog> items;
			reader.namedRecord("ItemCatalog", [&](std::string_view field) {
				if (field == "items") {
					items = readItems(reader, {});
				} else {
					reader.skipValue();
				}
			});
			reader.end();
			if (!items) {
				reader.fail(start, "ItemCatalog has no items");
			}
			return *std::move(items);
		} catch (const SyntaxError& error) {
			return std::unexpected(error.what());
		}
	}

	std::expected<void, std::string> ApplyChanges(Catalog& catalog, std::string_view text) {
		try {
			Reader reader(text);
			const size_t start = reader.position();
			std::optional<std::vector<Change>> changed;
			std::optional<Catalog> added;
			reader.namedRecord("ItemChanges", [&](std::string_view field) {
				if (field == "changed") {
					changed = readChanges(reader, catalog);
				} else if (field == "added") {
					added = readItems(reader, catalog);
				} else {
					reader.skipValue();
				}
			});
			reader.end();
			if (!changed || !added) {
				reader.fail(start, std::format("ItemChanges has no {}", changed ? "added" : "changed"));
			}
			for (Change& change : *changed) {
				applyChange(catalog.at(change.row.id), std::move(change));
			}
			catalog.merge(*added);
			return {};
		} catch (const SyntaxError& error) {
			return std::unexpected(error.what());
		}
	}
} // namespace rme::ron
