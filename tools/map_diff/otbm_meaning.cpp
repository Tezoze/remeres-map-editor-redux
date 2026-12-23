#include "otbm_meaning.h"

#include "compare_lists.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <string_view>
#include <utility>

namespace rme::map_diff {
	namespace {
		constexpr uint8_t kEscape = 0xFD;
		constexpr uint8_t kNodeStart = 0xFE;
		constexpr uint8_t kNodeEnd = 0xFF;

		enum NodeType : uint8_t {
			kMapData = 2,
			kTileArea = 4,
			kTile = 5,
			kItem = 6,
			kTowns = 12,
			kTown = 13,
			kHouseTile = 14,
			kWaypoints = 15,
			kWaypoint = 16
		};

		enum MapAttribute : uint8_t { kDescription = 1, kSpawnFile = 11, kHouseFile = 13 };

		enum TileAttribute : uint8_t { kTileFlags = 3, kTileItem = 9 };

		enum class Shape : uint8_t { U8, U16, U32, Text, Position, Unknown };

		struct ItemAttributeInfo {
			uint8_t number;
			Shape shape;
			std::string_view name;
		};

		constexpr std::array kItemAttributes{
			ItemAttributeInfo{4, Shape::U16, "action id"},
			ItemAttributeInfo{5, Shape::U16, "unique id"},
			ItemAttributeInfo{6, Shape::Text, "text"},
			ItemAttributeInfo{7, Shape::Text, "description"},
			ItemAttributeInfo{8, Shape::Position, "teleport target"},
			ItemAttributeInfo{10, Shape::U16, "depot number"},
			ItemAttributeInfo{12, Shape::U8, "rune charges"},
			ItemAttributeInfo{14, Shape::U8, "house door number"},
			ItemAttributeInfo{15, Shape::U8, "count"},
			ItemAttributeInfo{16, Shape::U32, "duration"},
			ItemAttributeInfo{17, Shape::U8, "decaying state"},
			ItemAttributeInfo{18, Shape::U32, "written date"},
			ItemAttributeInfo{19, Shape::Text, "written by"},
			ItemAttributeInfo{20, Shape::U32, "sleeper"},
			ItemAttributeInfo{21, Shape::U32, "sleep start"},
			ItemAttributeInfo{22, Shape::U16, "charges"},
			ItemAttributeInfo{23, Shape::U16, "key number"},
			ItemAttributeInfo{24, Shape::U16, "keyhole number"},
			ItemAttributeInfo{25, Shape::U16, "door quest number"},
			ItemAttributeInfo{26, Shape::U16, "door quest value"},
			ItemAttributeInfo{27, Shape::U16, "door level"},
			ItemAttributeInfo{28, Shape::U16, "chest quest number"},
		};

		ItemAttributeInfo InfoOf(uint8_t number) {
			const auto found = std::ranges::find(kItemAttributes, number, &ItemAttributeInfo::number);
			return found == kItemAttributes.end() ? ItemAttributeInfo{number, Shape::Unknown, "unknown"} : *found;
		}

		struct Position {
			uint16_t x;
			uint16_t y;
			uint8_t z;

			auto operator<=>(const Position&) const = default;
		};

		struct Item {
			uint16_t id = 0;
			KeyedValues<uint8_t> attributes; // sorted by number; the value as it stands in the file, without escapes
			std::vector<Item> children;

			bool operator==(const Item&) const = default;
		};

		struct Tile {
			std::optional<uint32_t> house;
			std::vector<uint32_t> flags; // every value the file gives, normally none or one
			std::vector<Item> items;
		};

		// Maps have millions of tiles, so only this is kept of each one.
		struct TileEntry {
			Position position;
			size_t offset;
			uint64_t hash;
		};

		struct MapContents {
			KeyedValues<std::string> header;
			std::vector<TileEntry> tiles; // sorted by position
			KeyedValues<uint32_t> towns; // in file order
			KeyedValues<std::string> waypoints; // in file order
		};

		struct Unreadable {
			size_t offset;
			std::string message;
		};

		// Walks through the nodes of a file from front to back.
		class NodeReader {
		public:
			explicit NodeReader(std::span<const uint8_t> file, size_t offset = 0) : data(file), place(offset) {}

			[[nodiscard]] size_t offset() const {
				return place;
			}

			[[nodiscard]] bool atEnd() const {
				return place >= data.size();
			}

			[[nodiscard]] bool atNode() const {
				return !atEnd() && data[place] == kNodeStart;
			}

			[[nodiscard]] bool atValue() const {
				return !atEnd() && data[place] != kNodeStart && data[place] != kNodeEnd;
			}

			[[noreturn]] void fail(std::string message) const {
				throw Unreadable{place, std::move(message)};
			}

			[[noreturn]] static void failUnknownNode(uint8_t type, std::string_view parent, size_t start) {
				throw Unreadable{start, std::format("unknown node {} in {}", type, parent)};
			}

			uint8_t openNode() {
				if (!atNode()) {
					fail("a node was expected");
				}
				if (data.size() - place < 2) {
					fail("the file ends too early");
				}
				place += 2;
				return data[place - 1];
			}

			// Calls read_child(type, offset of the child) for every child, then closes the node.
			void children(auto read_child) {
				if (atValue()) {
					fail("more values than expected");
				}
				while (atNode()) {
					const size_t start = place;
					const uint8_t type = openNode();
					read_child(type, start);
				}
				if (atEnd()) {
					fail("the file ends too early");
				}
				if (atValue()) {
					fail("a value after a child node");
				}
				++place;
			}

			void noChildren(std::string_view parent) {
				children([&](uint8_t type, size_t start) { failUnknownNode(type, parent, start); });
			}

			uint8_t u8() {
				if (atEnd()) {
					fail("the file ends too early");
				}
				if (!atValue()) {
					fail("a value is cut off");
				}
				if (data[place] == kEscape) {
					++place;
					if (atEnd()) {
						fail("the file ends too early");
					}
				}
				return data[place++];
			}

			uint16_t u16() {
				const uint16_t low = u8();
				return static_cast<uint16_t>(low | u8() << 8);
			}

			uint32_t u32() {
				const uint32_t low = u16();
				return low | static_cast<uint32_t>(u16()) << 16;
			}

			std::string text(size_t length) {
				std::string bytes;
				for (; length > 0; --length) {
					bytes += static_cast<char>(u8());
				}
				return bytes;
			}

			std::string text() {
				return text(u16());
			}

			Position position() {
				const uint16_t x = u16();
				const uint16_t y = u16();
				return {x, y, u8()};
			}

		private:
			std::span<const uint8_t> data;
			size_t place;
		};

		std::string ReadAttributeValue(NodeReader& reader, uint8_t number) {
			switch (InfoOf(number).shape) {
				case Shape::U8:
					return reader.text(1);
				case Shape::U16:
					return reader.text(2);
				case Shape::U32:
					return reader.text(4);
				case Shape::Position:
					return reader.text(5);
				case Shape::Text:
					return reader.text();
				case Shape::Unknown:
					break;
			}
			// The length of an unknown attribute is unknown too, so it takes everything up to the end of the item.
			std::string rest;
			while (reader.atValue()) {
				rest += static_cast<char>(reader.u8());
			}
			return rest;
		}

		// The reading functions start behind the opening of their node and end behind its closing.
		Item ReadItem(NodeReader& reader, int depth = 0) {
			constexpr int kDeepest = 1000; // a damaged file must not overflow the stack
			if (depth > kDeepest) {
				reader.fail("items are nested too deep");
			}
			Item item;
			item.id = reader.u16();
			while (reader.atValue()) {
				const uint8_t number = reader.u8();
				item.attributes.emplace_back(number, ReadAttributeValue(reader, number));
			}
			SortByKey(item.attributes);
			reader.children([&](uint8_t type, size_t start) {
				if (type != kItem) {
					NodeReader::failUnknownNode(type, "an item", start);
				}
				item.children.push_back(ReadItem(reader, depth + 1));
			});
			return item;
		}

		// Fills `tile` and returns its place in the area. The caller keeps `tile`, so its memory is used again.
		std::pair<uint8_t, uint8_t> ReadTile(NodeReader& reader, uint8_t type, Tile& tile) {
			tile.house.reset();
			tile.flags.clear();
			tile.items.clear();
			const uint8_t x = reader.u8();
			const uint8_t y = reader.u8();
			if (type == kHouseTile) {
				tile.house = reader.u32();
			}
			while (reader.atValue()) {
				const size_t start = reader.offset();
				switch (const uint8_t number = reader.u8()) {
					case kTileFlags:
						tile.flags.push_back(reader.u32());
						break;
					case kTileItem:
						tile.items.push_back({reader.u16(), {}, {}});
						break;
					default:
						throw Unreadable{start, std::format("unknown tile attribute {}", number)};
				}
			}
			reader.children([&](uint8_t child, size_t start) {
				if (child != kItem) {
					NodeReader::failUnknownNode(child, "a tile", start);
				}
				tile.items.push_back(ReadItem(reader));
			});
			return {x, y};
		}

		class Hash {
		public:
			// Every step can be undone, so two inputs that differ in one number never meet.
			void add(uint64_t number) {
				value = (value ^ number) * 0x9E3779B97F4A7C15;
				value ^= value >> 32;
			}

			void add(const Item& item) {
				add(item.id);
				add(item.attributes.size());
				for (const auto& [number, bytes] : item.attributes) {
					add(number);
					add(bytes.size());
					for (const char byte : bytes) {
						add(static_cast<uint8_t>(byte));
					}
				}
				add(item.children.size());
				for (const Item& child : item.children) {
					add(child);
				}
			}

			void add(const Tile& tile) {
				add(tile.house ? 1 : 0);
				add(tile.house.value_or(0));
				add(tile.flags.size());
				for (const uint32_t flags : tile.flags) {
					add(flags);
				}
				add(tile.items.size());
				for (const Item& item : tile.items) {
					add(item);
				}
			}

			[[nodiscard]] uint64_t result() const {
				return value;
			}

		private:
			uint64_t value = 0x9E3779B97F4A7C15;
		};

		std::string ToText(Position position) {
			return std::format("{},{},{}", position.x, position.y, position.z);
		}

		class MapReader {
		public:
			explicit MapReader(std::span<const uint8_t> file) : data(file), reader(file, kMark) {}

			MapContents read() {
				readMark();
				const uint8_t root = reader.openNode();
				addHeader("root node", std::to_string(root));
				addHeader("version", std::to_string(reader.u32()));
				addHeader("width", std::to_string(reader.u16()));
				addHeader("height", std::to_string(reader.u16()));
				addHeader("items major", std::to_string(reader.u32()));
				addHeader("items minor", std::to_string(reader.u32()));

				bool found = false;
				reader.children([&](uint8_t type, size_t start) {
					if (type != kMapData) {
						NodeReader::failUnknownNode(type, "the file", start);
					}
					if (std::exchange(found, true)) {
						throw Unreadable{start, "a second map"};
					}
					readMap();
				});
				if (!found) {
					reader.fail("the map is missing");
				}
				if (!reader.atEnd()) {
					reader.fail("the file goes on after its end");
				}
				SortByKey(contents.header);
				sortTiles();
				return std::move(contents);
			}

		private:
			static constexpr size_t kMark = 4;

			void readMark() {
				const std::string mark(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(std::min(data.size(), kMark)));
				if (mark != "OTBM" && mark != std::string(kMark, '\0')) {
					throw Unreadable{0, "not an uncompressed OTBM file"};
				}
				addHeader("file mark", Quoted(mark));
			}

			void addHeader(std::string name, std::string value) {
				contents.header.emplace_back(std::move(name), std::move(value));
			}

			void readMap() {
				std::optional<std::string> description;
				while (reader.atValue()) {
					const size_t start = reader.offset();
					switch (const uint8_t number = reader.u8()) {
						case kDescription:
							description = reader.text();
							break;
						case kSpawnFile:
							addHeader("spawn file", Quoted(reader.text()));
							break;
						case kHouseFile:
							addHeader("house file", Quoted(reader.text()));
							break;
						default:
							throw Unreadable{start, std::format("unknown map attribute {}", number)};
					}
				}
				if (description) {
					addHeader("description", Quoted(*description));
				}

				contents.tiles.reserve(countTiles());
				reader.children([&](uint8_t type, size_t start) {
					switch (type) {
						case kTileArea:
							readArea();
							break;
						case kTowns:
							readTowns();
							break;
						case kWaypoints:
							readWaypoints();
							break;
						default:
							NodeReader::failUnknownNode(type, "the map", start);
					}
				});
			}

			// At least the number of tiles. Without it the growing list would need far more memory for a moment.
			[[nodiscard]] size_t countTiles() const {
				size_t count = 0;
				for (size_t place = 1; place < data.size(); ++place) {
					count += data[place - 1] == kNodeStart && (data[place] == kTile || data[place] == kHouseTile);
				}
				return count;
			}

			void readArea() {
				const Position corner = reader.position();
				Tile tile;
				reader.children([&](uint8_t type, size_t start) {
					if (type != kTile && type != kHouseTile) {
						NodeReader::failUnknownNode(type, "a tile area", start);
					}
					const auto [x, y] = ReadTile(reader, type, tile);
					if (corner.x + x > 0xFFFF || corner.y + y > 0xFFFF) {
						throw Unreadable{start, "a tile outside the map"};
					}
					Hash hash;
					hash.add(tile);
					const Position position{static_cast<uint16_t>(corner.x + x), static_cast<uint16_t>(corner.y + y), corner.z};
					contents.tiles.push_back({position, start, hash.result()});
				});
			}

			void readTowns() {
				reader.children([&](uint8_t type, size_t start) {
					if (type != kTown) {
						NodeReader::failUnknownNode(type, "the towns", start);
					}
					const uint32_t id = reader.u32();
					const std::string name = reader.text();
					contents.towns.emplace_back(id, std::format("{} at {}", Quoted(name), ToText(reader.position())));
					reader.noChildren("a town");
				});
			}

			void readWaypoints() {
				reader.children([&](uint8_t type, size_t start) {
					if (type != kWaypoint) {
						NodeReader::failUnknownNode(type, "the waypoints", start);
					}
					const std::string name = reader.text();
					contents.waypoints.emplace_back(name, ToText(reader.position()));
					reader.noChildren("a waypoint");
				});
			}

			void sortTiles() {
				std::ranges::sort(contents.tiles, {}, [](const TileEntry& tile) { return std::pair(tile.position, tile.offset); });
				const auto twice = std::ranges::adjacent_find(contents.tiles, {}, &TileEntry::position);
				if (twice != contents.tiles.end()) {
					throw Unreadable{std::next(twice)->offset, "a second tile at " + ToText(twice->position)};
				}
			}

			std::span<const uint8_t> data;
			NodeReader reader;
			MapContents contents;
		};

		std::string ValueText(uint8_t number, const std::string& bytes) {
			const auto byte = [&](size_t place) { return static_cast<uint32_t>(static_cast<uint8_t>(bytes[place])); };
			switch (InfoOf(number).shape) {
				case Shape::U8:
					return std::to_string(byte(0));
				case Shape::U16:
					return std::to_string(byte(0) | byte(1) << 8);
				case Shape::U32:
					return std::to_string(byte(0) | byte(1) << 8 | byte(2) << 16 | byte(3) << 24);
				case Shape::Position:
					return std::format("{},{},{}", byte(0) | byte(1) << 8, byte(2) | byte(3) << 8, byte(4));
				case Shape::Text:
					return Quoted(bytes);
				case Shape::Unknown:
					break;
			}
			std::string hex;
			for (size_t place = 0; place < bytes.size(); ++place) {
				hex += std::format("{}{:02X}", place == 0 ? "" : " ", byte(place));
			}
			return hex.empty() ? "no bytes" : hex;
		}

		std::string AttributeName(uint8_t number) {
			return std::format("{} ({})", InfoOf(number).name, number);
		}

		std::string ToText(const Item& item) {
			std::string text = std::format("item {}", item.id);
			if (!item.attributes.empty()) {
				text += " with " + Joined(item.attributes, [](const auto& attribute) {
							return AttributeName(attribute.first) + " " + ValueText(attribute.first, attribute.second);
						});
			}
			if (!item.children.empty()) {
				text += std::format(" holding {} item{}", item.children.size(), item.children.size() == 1 ? "" : "s");
			}
			return text;
		}

		constexpr auto kNumberText = [](uint32_t number) { return std::to_string(number); };

		std::string HouseText(const Tile& tile) {
			return tile.house ? std::to_string(*tile.house) : std::string(kNone);
		}

		std::string FlagsText(const Tile& tile) {
			return Joined(tile.flags, kNumberText);
		}

		std::string IdsText(const std::vector<Item>& items) {
			return Joined(items, [](const Item& item) { return std::to_string(item.id); });
		}

		std::string ToText(const Tile& tile) {
			std::string text;
			if (tile.house) {
				text += "house " + HouseText(tile) + ", ";
			}
			if (!tile.flags.empty()) {
				text += "flags " + FlagsText(tile) + ", ";
			}
			return text + "items " + IdsText(tile.items);
		}

		class MapComparison {
		public:
			MapComparison(std::span<const uint8_t> before, std::span<const uint8_t> after) : before_file(before), after_file(after) {}

			std::vector<Difference> compare(const MapContents& before, const MapContents& after) {
				CompareByKey(before.header, after.header, [&](const std::string& name, const auto& old_values, const auto& new_values) {
					add(DiffKind::Header, name, Joined(old_values, std::identity{}), Joined(new_values, std::identity{}));
				});
				compareTiles(before.tiles, after.tiles);
				compareNamed(DiffKind::Town, "town", before.towns, after.towns, kNumberText);
				compareNamed(DiffKind::Waypoint, "waypoint", before.waypoints, after.waypoints, Quoted);
				return std::move(differences);
			}

		private:
			void add(DiffKind kind, std::string where, std::string before, std::string after) {
				differences.push_back({kind, std::move(where), std::move(before), std::move(after)});
			}

			// The keys that both lists have, in the order of the first one. A key counts as often as both have it.
			template <typename Key>
			static std::vector<Key> sharedKeys(const KeyedValues<Key>& values, const KeyedValues<Key>& others) {
				std::map<Key, size_t> available;
				for (const auto& other : others) {
					++available[other.first];
				}
				std::vector<Key> shared;
				for (const auto& value : values) {
					if (size_t& count = available[value.first]; count > 0) {
						--count;
						shared.push_back(value.first);
					}
				}
				return shared;
			}

			template <typename Key>
			void compareNamed(DiffKind kind, const std::string& noun, KeyedValues<Key> before, KeyedValues<Key> after, auto key_text) {
				const std::vector<Key> old_order = sharedKeys(before, after);
				const std::vector<Key> new_order = sharedKeys(after, before);
				if (old_order != new_order) {
					add(kind, "order of the " + noun + "s", Joined(old_order, key_text), Joined(new_order, key_text));
				}
				SortByKey(before);
				SortByKey(after);
				CompareByKey(before, after, [&](const Key& key, const auto& old_values, const auto& new_values) {
					add(kind, noun + " " + key_text(key), Joined(old_values, std::identity{}), Joined(new_values, std::identity{}));
				});
			}

			void compareTiles(const std::vector<TileEntry>& before, const std::vector<TileEntry>& after) {
				auto left = before.begin();
				auto right = after.begin();
				while (left != before.end() || right != after.end()) {
					if (right == after.end() || (left != before.end() && left->position < right->position)) {
						add(DiffKind::Tile, ToText(left->position), ToText(decode(before_file, *left)), std::string(kNone));
						++left;
					} else if (left == before.end() || right->position < left->position) {
						add(DiffKind::Tile, ToText(right->position), std::string(kNone), ToText(decode(after_file, *right)));
						++right;
					} else {
						if (left->hash != right->hash) {
							compareTile(ToText(left->position), decode(before_file, *left), decode(after_file, *right));
						}
						++left;
						++right;
					}
				}
			}

			static Tile decode(std::span<const uint8_t> file, const TileEntry& entry) {
				NodeReader reader(file, entry.offset);
				Tile tile;
				const uint8_t type = reader.openNode();
				ReadTile(reader, type, tile);
				return tile;
			}

			void compareTile(const std::string& where, const Tile& before, const Tile& after) {
				if (before.house != after.house) {
					add(DiffKind::HouseId, where, HouseText(before), HouseText(after));
				}
				if (before.flags != after.flags) {
					add(DiffKind::Flags, where, FlagsText(before), FlagsText(after));
				}
				compareItems(DiffKind::Item, where, before.items, after.items);
			}

			// `missing` is the kind for an item that only one side has.
			void compareItems(DiffKind missing, const std::string& where, const std::vector<Item>& before, const std::vector<Item>& after) {
				const ListMatch match = MatchLists(before, after, [](const Item& left, const Item& right) { return left.id == right.id; });
				if (match.reordered) {
					const bool ids_differ = IdsText(before) != IdsText(after);
					const auto text = [&](const Item& item) { return ids_differ ? std::to_string(item.id) : ToText(item); };
					add(DiffKind::Order, where, Joined(before, text), Joined(after, text));
				}
				for (const auto& [left, right] : match.changed) {
					const std::string item_where = std::format("{}, item {}", where, before[left].id);
					CompareByKey(
						before[left].attributes,
						after[right].attributes,
						[&](uint8_t number, const auto& old_values, const auto& new_values) {
							const auto text = [&](const std::string& bytes) { return ValueText(number, bytes); };
							add(DiffKind::Attribute,
								item_where + ", " + AttributeName(number),
								Joined(old_values, text),
								Joined(new_values, text));
						}
					);
					compareItems(DiffKind::Contents, item_where, before[left].children, after[right].children);
				}
				for (const size_t place : match.lost) {
					add(missing, where, ToText(before[place]), std::string(kNone));
				}
				for (const size_t place : match.added) {
					add(missing, where, std::string(kNone), ToText(after[place]));
				}
			}

			std::span<const uint8_t> before_file;
			std::span<const uint8_t> after_file;
			std::vector<Difference> differences;
		};

		std::expected<MapContents, std::string> ReadMap(std::span<const uint8_t> file, std::string_view name) {
			try {
				return MapReader(file).read();
			} catch (const Unreadable& error) {
				return std::unexpected(std::format("the {} map, byte {}: {}", name, error.offset, error.message));
			}
		}
	} // namespace

	std::expected<std::vector<Difference>, std::string> CompareOtbm(std::span<const uint8_t> before, std::span<const uint8_t> after) {
		const auto old_map = ReadMap(before, "first");
		if (!old_map) {
			return std::unexpected(old_map.error());
		}
		const auto new_map = ReadMap(after, "second");
		if (!new_map) {
			return std::unexpected(new_map.error());
		}
		return MapComparison(before, after).compare(*old_map, *new_map);
	}

} // namespace rme::map_diff
