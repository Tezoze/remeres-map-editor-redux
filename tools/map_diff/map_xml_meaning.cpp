#include "map_xml_meaning.h"

#include "compare_lists.h"

#include "ext/pugixml.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <format>
#include <map>
#include <optional>
#include <system_error>
#include <utility>

namespace rme::map_diff {
	namespace {
		// An element, or something else that stands between elements: a comment, a text, the line <?xml ...?>. Their names begin with #.
		struct Element {
			std::string name;
			KeyedValues<std::string> attributes; // sorted by name; the text of a comment has the name "content"
			std::vector<Element> children;

			bool operator==(const Element&) const = default;

			[[nodiscard]] std::string_view attribute(std::string_view wanted) const {
				const auto found = std::ranges::find(attributes, wanted, &std::pair<std::string, std::string>::first);
				return found == attributes.end() ? std::string_view() : std::string_view(found->second);
			}
		};

		// The two kinds of file: <spawns> with <spawn>, and <houses> with <house>.
		struct FileKind {
			std::string_view root;
			DiffKind block; // the root, and what stands directly in it
			DiffKind inner; // everything deeper
			std::string (*block_name)(const Element&);
		};

		std::string SpawnName(const Element& block) {
			if (block.name != "spawn") {
				return block.name;
			}
			return std::format("spawn {},{},{}", block.attribute("centerx"), block.attribute("centery"), block.attribute("centerz"));
		}

		std::string HouseName(const Element& block) {
			return block.name == "house" ? std::format("house {}", block.attribute("houseid")) : block.name;
		}

		constexpr FileKind kSpawnFile{"spawns", DiffKind::Spawn, DiffKind::SpawnEntry, SpawnName};
		constexpr FileKind kHouseFile{"houses", DiffKind::House, DiffKind::House, HouseName};

		std::string InnerName(const Element& element) {
			const std::string_view name = element.attribute("name");
			return name.empty() ? element.name : std::format("{} {}", element.name, name);
		}

		constexpr std::string_view kSpace = " \t\r\n";

		std::string Trimmed(std::string_view text) {
			const size_t first = text.find_first_not_of(kSpace);
			return first == std::string_view::npos ? std::string()
												   : std::string(text.substr(first, text.find_last_not_of(kSpace) - first + 1));
		}

		std::string_view NameOf(const pugi::xml_node& node) {
			switch (node.type()) {
				case pugi::node_comment:
					return "#comment";
				case pugi::node_pcdata:
				case pugi::node_cdata:
					return "#text";
				case pugi::node_declaration:
					return "#xml declaration";
				case pugi::node_pi:
					return "#processing instruction";
				default:
					return node.name();
			}
		}

		Element ToElement(const pugi::xml_node& node) {
			Element element;
			element.name = NameOf(node);
			for (const pugi::xml_attribute& attribute : node.attributes()) {
				element.attributes.emplace_back(attribute.name(), attribute.value());
			}
			if (node.type() == pugi::node_pi) {
				element.attributes.emplace_back("name", node.name());
			}
			if (*node.value() != '\0') {
				element.attributes.emplace_back("content", Trimmed(node.value()));
			}
			SortByKey(element.attributes);
			for (const pugi::xml_node& child : node.children()) {
				element.children.push_back(ToElement(child));
			}
			return element;
		}

		std::string ToText(const Element& element) {
			std::string text = "<" + element.name;
			for (const auto& [name, value] : element.attributes) {
				text += std::format(" {}={}", name, Quoted(value));
			}
			if (element.children.empty()) {
				return text + "/>";
			}
			text += ">";
			for (const Element& child : element.children) {
				text += ToText(child);
			}
			return text + std::format("</{}>", element.name);
		}

		// Like MatchLists, for elements whose order has no meaning.
		ListMatch
		MatchBlocks(const std::vector<Element>& before, const std::vector<Element>& after, std::string (*name_of)(const Element&)) {
			ListMatch match;
			for (size_t place = 0; place < before.size(); ++place) {
				match.lost.push_back(place);
			}
			for (size_t place = 0; place < after.size(); ++place) {
				match.added.push_back(place);
			}
			// Pairs what has the same key, in file order, and takes it out of `lost` and `added`.
			const auto pair_by = [&](const auto& key_of, const auto& found_pair) {
				std::map<std::string, std::deque<size_t>> places;
				for (const size_t place : match.added) {
					places[key_of(after[place])].push_back(place);
				}
				std::vector<bool> taken(after.size());
				std::erase_if(match.lost, [&](size_t place) {
					const auto found = places.find(key_of(before[place]));
					if (found == places.end() || found->second.empty()) {
						return false;
					}
					found_pair(place, found->second.front());
					taken[found->second.front()] = true;
					found->second.pop_front();
					return true;
				});
				std::erase_if(match.added, [&](size_t place) { return taken[place]; });
			};
			pair_by([](const Element& element) { return ToText(element); }, [](size_t, size_t) {});
			pair_by(name_of, [&](size_t left, size_t right) { match.changed.emplace_back(left, right); });
			return match;
		}

		class XmlComparison {
		public:
			explicit XmlComparison(const FileKind& file_kind) : file(file_kind) {}

			std::vector<Difference> compare(const Element& before, const Element& after) {
				const auto element_name = [](const Element& element) { return element.name; };
				compareBlocks(
					before.children,
					after.children,
					element_name,
					[&](const std::string& root, const Element& old_root, const Element& new_root) {
						compareAttributes(file.block, root, old_root, new_root);
						compareBlocks(
							old_root.children,
							new_root.children,
							file.block_name,
							[&](const std::string& block, const Element& old_block, const Element& new_block) {
								compareAttributes(file.block, block, old_block, new_block);
								compareInner(block, old_block.children, new_block.children);
							}
						);
					}
				);
				return std::move(differences);
			}

		private:
			void add(DiffKind kind, std::string where, std::string before, std::string after) {
				differences.push_back({kind, std::move(where), std::move(before), std::move(after)});
			}

			void compareAttributes(DiffKind kind, const std::string& where, const Element& before, const Element& after) {
				CompareByKey(
					before.attributes,
					after.attributes,
					[&](const std::string& name, const auto& old_values, const auto& new_values) {
						add(kind, where + ", " + name, Joined(old_values, Quoted), Joined(new_values, Quoted));
					}
				);
			}

			void compareBlocks(
				const std::vector<Element>& before,
				const std::vector<Element>& after,
				std::string (*name_of)(const Element&),
				auto compare_changed
			) {
				const ListMatch match = MatchBlocks(before, after, name_of);
				for (const auto& [left, right] : match.changed) {
					compare_changed(name_of(before[left]), before[left], after[right]);
				}
				for (const size_t place : match.lost) {
					add(file.block, name_of(before[place]), ToText(before[place]), std::string(kNone));
				}
				for (const size_t place : match.added) {
					add(file.block, name_of(after[place]), std::string(kNone), ToText(after[place]));
				}
			}

			// Inside a block the order counts.
			void compareInner(const std::string& where, const std::vector<Element>& before, const std::vector<Element>& after) {
				const ListMatch match = MatchLists(before, after, [](const Element& left, const Element& right) {
					return InnerName(left) == InnerName(right);
				});
				if (match.reordered) {
					add(file.inner, where + ", order", Joined(before, InnerName), Joined(after, InnerName));
				}
				for (const auto& [left, right] : match.changed) {
					const std::string name = where + ", " + InnerName(before[left]);
					compareAttributes(file.inner, name, before[left], after[right]);
					compareInner(name, before[left].children, after[right].children);
				}
				for (const size_t place : match.lost) {
					add(file.inner, where, ToText(before[place]), std::string(kNone));
				}
				for (const size_t place : match.added) {
					add(file.inner, where, std::string(kNone), ToText(after[place]));
				}
			}

			const FileKind& file;
			std::vector<Difference> differences;
		};

		struct XmlFault {
			size_t place;
			std::string_view message;
		};

		// Whether the text begins with a reference such as &amp; or &#65; to a character other than zero.
		bool BeginsWithReference(std::string_view text) {
			constexpr std::array<std::string_view, 5> kNames{"amp", "lt", "gt", "quot", "apos"};
			const size_t end = text.find(';');
			if (end == std::string_view::npos) {
				return false;
			}
			const std::string_view name = text.substr(1, end - 1);
			if (!name.starts_with('#')) {
				return std::ranges::contains(kNames, name);
			}
			const bool is_hex = name.starts_with("#x");
			const std::string_view digits = name.substr(is_hex ? 2 : 1);
			const char* const digits_end = digits.data() + digits.size();
			uint32_t number = 0;
			const auto [rest, error] = std::from_chars(digits.data(), digits_end, number, is_hex ? 16 : 10);
			return error == std::errc() && rest == digits_end && number != 0;
		}

		// Finds what the server refuses and pugixml changes or skips without an error. Needs a text that pugixml has accepted.
		class XmlCheck {
		public:
			explicit XmlCheck(std::string_view xml) : text(xml), place(xml.starts_with("\xEF\xBB\xBF") ? 3 : 0) {}

			std::optional<XmlFault> run() {
				while (!fault && place < text.size()) {
					const std::string_view rest = text.substr(place);
					if (!rest.starts_with('<')) {
						readText();
					} else if (rest.starts_with("<!--")) {
						skipPast("-->", 4);
					} else if (rest.starts_with("<?")) {
						skipPast("?>", 2);
					} else if (rest.starts_with("<![CDATA[")) {
						if (depth == 0) {
							refuse(place, kTextOutside);
						}
						skipPast("]]>", 9);
					} else if (rest.starts_with("<!")) {
						refuse(place, "a document type");
					} else {
						readTag();
					}
				}
				return fault;
			}

		private:
			static constexpr std::string_view kTextOutside = "text outside of the root element";

			void refuse(size_t at, std::string_view message) {
				if (!fault) {
					fault = XmlFault{at, message};
				}
			}

			void skipPast(std::string_view closing, size_t opening_size) {
				const size_t found = text.find(closing, place + opening_size);
				place = found == std::string_view::npos ? text.size() : found + closing.size();
			}

			void checkReference(size_t at) {
				if (text[at] == '&' && !BeginsWithReference(text.substr(at))) {
					refuse(at, "& without a known name or number");
				}
			}

			void readText() {
				for (; !fault && place < text.size() && text[place] != '<'; ++place) {
					if (depth == 0 && !kSpace.contains(text[place])) {
						refuse(place, kTextOutside);
					}
					checkReference(place);
				}
			}

			void readTag() {
				constexpr int kDeepest = 1000; // a damaged file must not overflow the stack
				const size_t start = place;
				char quote = '\0';
				for (++place; !fault && place < text.size() && (quote != '\0' || text[place] != '>'); ++place) {
					const char character = text[place];
					if (quote == '\0') {
						quote = character == '"' || character == '\'' ? character : '\0';
					} else if (character == quote) {
						quote = '\0';
					} else if (character == '<') {
						refuse(place, "< inside a value");
					} else {
						checkReference(place);
					}
				}
				if (text[start + 1] == '/') {
					--depth;
				} else if (depth == kDeepest) {
					refuse(start, "elements are nested too deep");
				} else if (text[place - 1] != '/') {
					++depth;
				}
				++place;
			}

			std::string_view text;
			size_t place;
			int depth = 0;
			std::optional<XmlFault> fault;
		};

		// The whole document as one element. The error names the file and the place in it.
		std::expected<Element, std::string> ReadXml(std::string_view text, const FileKind& file, std::string_view name) {
			const auto refuse = [&](std::ptrdiff_t offset, std::string_view message) {
				return std::unexpected(std::format("the {} file, byte {}: {}", name, offset, message));
			};
			// pugixml stops at a zero byte without an error.
			if (const size_t zero = text.find('\0'); zero != std::string_view::npos) {
				return refuse(static_cast<std::ptrdiff_t>(zero), "a zero byte in the text");
			}
			pugi::xml_document document;
			const pugi::xml_parse_result result = document.load_buffer(text.data(), text.size(), pugi::parse_full);
			if (!result) {
				return refuse(result.offset, result.description());
			}
			if (const std::optional<XmlFault> fault = XmlCheck(text).run()) {
				return refuse(static_cast<std::ptrdiff_t>(fault->place), fault->message);
			}
			size_t roots = 0;
			for (const pugi::xml_node& node : document.children()) {
				if (node.type() == pugi::node_element && (node.name() != file.root || ++roots > 1)) {
					return refuse(node.offset_debug(), std::format("one element <{}> was expected, not <{}>", file.root, node.name()));
				}
			}
			if (roots == 0) {
				return refuse(0, std::format("<{}> is missing", file.root));
			}
			return ToElement(document);
		}

		std::expected<std::vector<Difference>, std::string>
		CompareXml(std::string_view before, std::string_view after, const FileKind& file) {
			const auto old_document = ReadXml(before, file, "first");
			if (!old_document) {
				return std::unexpected(old_document.error());
			}
			const auto new_document = ReadXml(after, file, "second");
			if (!new_document) {
				return std::unexpected(new_document.error());
			}
			return XmlComparison(file).compare(*old_document, *new_document);
		}
	} // namespace

	std::expected<std::vector<Difference>, std::string> CompareSpawnXml(std::string_view before, std::string_view after) {
		return CompareXml(before, after, kSpawnFile);
	}

	std::expected<std::vector<Difference>, std::string> CompareHouseXml(std::string_view before, std::string_view after) {
		return CompareXml(before, after, kHouseFile);
	}

} // namespace rme::map_diff
