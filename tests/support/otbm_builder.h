#ifndef RME_TESTS_SUPPORT_OTBM_BUILDER_H_
#define RME_TESTS_SUPPORT_OTBM_BUILDER_H_

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

// Writes small OTBM maps for tests. Uses nothing of the editor, so the maps do not depend on the code under test.
namespace rme::test {

	using Bytes = std::vector<uint8_t>;

	struct MapPosition {
		uint16_t x = 0;
		uint16_t y = 0;
		uint8_t z = 0;
	};

	// One node of the file. `properties` are not escaped yet.
	struct OtbmNode {
		uint8_t type = 0;
		Bytes properties;
		std::vector<OtbmNode> children;
	};

	// An item inside another item. `attributes` as for OtbmBuilder::item.
	struct ContainedItem {
		uint16_t id = 0;
		Bytes attributes = {};
		std::vector<ContainedItem> children = {};
	};

	inline void AppendU16(Bytes& bytes, uint16_t value) {
		bytes.push_back(static_cast<uint8_t>(value));
		bytes.push_back(static_cast<uint8_t>(value >> 8));
	}

	inline void AppendU32(Bytes& bytes, uint32_t value) {
		AppendU16(bytes, static_cast<uint16_t>(value));
		AppendU16(bytes, static_cast<uint16_t>(value >> 16));
	}

	inline void AppendText(Bytes& bytes, std::string_view text) {
		AppendU16(bytes, static_cast<uint16_t>(text.size()));
		for (const char character : text) {
			bytes.push_back(static_cast<uint8_t>(character));
		}
	}

	inline void AppendPosition(Bytes& bytes, MapPosition position) {
		AppendU16(bytes, position.x);
		AppendU16(bytes, position.y);
		bytes.push_back(position.z);
	}

	// Attribute bytes for OtbmBuilder::item. Several attributes: Attributes({ U16Attribute(4, 1000), TextAttribute(6, "x") }).
	[[nodiscard]] inline Bytes U8Attribute(uint8_t number, uint8_t value) {
		return {number, value};
	}

	[[nodiscard]] inline Bytes U16Attribute(uint8_t number, uint16_t value) {
		Bytes bytes{number};
		AppendU16(bytes, value);
		return bytes;
	}

	[[nodiscard]] inline Bytes TextAttribute(uint8_t number, std::string_view text) {
		Bytes bytes{number};
		AppendText(bytes, text);
		return bytes;
	}

	[[nodiscard]] inline Bytes PositionAttribute(uint8_t number, MapPosition position) {
		Bytes bytes{number};
		AppendPosition(bytes, position);
		return bytes;
	}

	[[nodiscard]] inline Bytes Attributes(std::initializer_list<Bytes> parts) {
		Bytes joined;
		for (const Bytes& part : parts) {
			joined.insert(joined.end(), part.begin(), part.end());
		}
		return joined;
	}

	inline void AppendNode(Bytes& bytes, const OtbmNode& node) {
		constexpr uint8_t kEscape = 0xFD;
		constexpr uint8_t kNodeStart = 0xFE;
		constexpr uint8_t kNodeEnd = 0xFF;
		bytes.push_back(kNodeStart);
		bytes.push_back(node.type);
		for (const uint8_t byte : node.properties) {
			if (byte >= kEscape) {
				bytes.push_back(kEscape);
			}
			bytes.push_back(byte);
		}
		for (const OtbmNode& child : node.children) {
			AppendNode(bytes, child);
		}
		bytes.push_back(kNodeEnd);
	}

	[[nodiscard]] inline Bytes OtbmFile(const OtbmNode& root) {
		Bytes bytes(4, 0);
		AppendNode(bytes, root);
		return bytes;
	}

	// Header version 2, items 2.7. Tiles come in the order of the calls; items belong to the last tile.
	class OtbmBuilder {
	public:
		OtbmBuilder& size(uint16_t new_width, uint16_t new_height) {
			width = new_width;
			height = new_height;
			return *this;
		}

		// Attributes of the map, in the order of the calls: any number of descriptions, the names of the companion files.
		OtbmBuilder& description(std::string_view text) {
			return mapText(1, text);
		}

		OtbmBuilder& spawnFile(std::string_view name) {
			return mapText(11, name);
		}

		OtbmBuilder& houseFile(std::string_view name) {
			return mapText(13, name);
		}

		// Starts a new group of tiles. Without it, a group begins when a tile does not fit into the last one.
		OtbmBuilder& area(MapPosition corner) {
			area_corner = corner;
			OtbmNode node{kTileArea, {}, {}};
			AppendPosition(node.properties, corner);
			areas.push_back(std::move(node));
			return *this;
		}

		// Flags 0 are not written, like the editor does.
		OtbmBuilder& tile(MapPosition position, uint32_t flags = 0, std::optional<uint32_t> house_id = std::nullopt) {
			if (areas.empty() || !fitsArea(position)) {
				area({static_cast<uint16_t>(position.x & 0xFF00), static_cast<uint16_t>(position.y & 0xFF00), position.z});
			}
			OtbmNode node{house_id ? kHouseTile : kTile, {}, {}};
			node.properties.push_back(static_cast<uint8_t>(position.x - area_corner.x));
			node.properties.push_back(static_cast<uint8_t>(position.y - area_corner.y));
			if (house_id) {
				AppendU32(node.properties, *house_id);
			}
			if (flags != 0) {
				node.properties.push_back(kTileFlags);
				AppendU32(node.properties, flags);
			}
			areas.back().children.push_back(std::move(node));
			return *this;
		}

		// An item as a bare id in the tile, the form for a ground without attributes. In the file it stands before all other items.
		OtbmBuilder& inlineItem(uint16_t id) {
			Bytes& properties = areas.back().children.back().properties;
			properties.push_back(kTileItem);
			AppendU16(properties, id);
			return *this;
		}

		OtbmBuilder& item(uint16_t id, const Bytes& attributes = {}, const std::vector<ContainedItem>& children = {}) {
			areas.back().children.back().children.push_back(itemNode({id, attributes, children}));
			return *this;
		}

		OtbmBuilder& town(uint32_t id, std::string_view name, MapPosition temple) {
			OtbmNode node{kTown, {}, {}};
			AppendU32(node.properties, id);
			AppendText(node.properties, name);
			AppendPosition(node.properties, temple);
			towns.push_back(std::move(node));
			return *this;
		}

		OtbmBuilder& waypoint(std::string_view name, MapPosition position) {
			OtbmNode node{kWaypoint, {}, {}};
			AppendText(node.properties, name);
			AppendPosition(node.properties, position);
			waypoints.push_back(std::move(node));
			return *this;
		}

		// The nodes of the file, for tests that need a damaged map: change them and pass them to OtbmFile.
		// The root has one child, the map. The children of the map are the tile areas, then the towns, then the waypoints.
		[[nodiscard]] OtbmNode tree() const {
			OtbmNode root{0, {}, {}};
			AppendU32(root.properties, 2);
			AppendU16(root.properties, width);
			AppendU16(root.properties, height);
			AppendU32(root.properties, 2);
			AppendU32(root.properties, 7);

			OtbmNode map{kMapData, map_attributes, areas};
			map.children.push_back({kTowns, {}, towns});
			if (!waypoints.empty()) {
				map.children.push_back({kWaypoints, {}, waypoints});
			}
			root.children.push_back(std::move(map));
			return root;
		}

		[[nodiscard]] Bytes bytes() const {
			return OtbmFile(tree());
		}

	private:
		static constexpr uint8_t kMapData = 2;
		static constexpr uint8_t kTileArea = 4;
		static constexpr uint8_t kTile = 5;
		static constexpr uint8_t kItem = 6;
		static constexpr uint8_t kTowns = 12;
		static constexpr uint8_t kTown = 13;
		static constexpr uint8_t kHouseTile = 14;
		static constexpr uint8_t kWaypoints = 15;
		static constexpr uint8_t kWaypoint = 16;
		static constexpr uint8_t kTileFlags = 3;
		static constexpr uint8_t kTileItem = 9;

		OtbmBuilder& mapText(uint8_t number, std::string_view text) {
			map_attributes.push_back(number);
			AppendText(map_attributes, text);
			return *this;
		}

		[[nodiscard]] bool fitsArea(MapPosition position) const {
			return position.z == area_corner.z && position.x >= area_corner.x && position.x - area_corner.x <= 0xFF
				&& position.y >= area_corner.y && position.y - area_corner.y <= 0xFF;
		}

		[[nodiscard]] static OtbmNode itemNode(const ContainedItem& item) {
			OtbmNode node{kItem, {}, {}};
			AppendU16(node.properties, item.id);
			node.properties.insert(node.properties.end(), item.attributes.begin(), item.attributes.end());
			for (const ContainedItem& child : item.children) {
				node.children.push_back(itemNode(child));
			}
			return node;
		}

		uint16_t width = 1024;
		uint16_t height = 1024;
		Bytes map_attributes;
		std::vector<OtbmNode> areas;
		MapPosition area_corner;
		std::vector<OtbmNode> towns;
		std::vector<OtbmNode> waypoints;
	};

} // namespace rme::test

#endif
