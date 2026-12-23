//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////
// Remere's Map Editor is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// Remere's Map Editor is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <http://www.gnu.org/licenses/>.
//////////////////////////////////////////////////////////////////////

#ifndef RME_SPAWN_H_
#define RME_SPAWN_H_

#include "game/spawn_entry.h"

class Tile;

class Spawn {
public:
	// Partitioned spawn file origins this spawn was loaded from; spawns created in the editor have none
	enum Kind : uint8_t {
		MONSTERS = 1,
		NPCS = 2,
	};

	static constexpr uint32_t LAST_IN_FILE = UINT32_MAX;

	Spawn(int size = 3) :
		size(0), selected(false) {
		setSize(size);
	}
	~Spawn() { }

	std::unique_ptr<Spawn> deepCopy() {
		return std::make_unique<Spawn>(*this);
	}

	uint8_t getKinds() const {
		return kinds;
	}
	void addKind(Kind kind) {
		kinds |= kind;
	}

	// Radius of an NPC spawn centered on the same tile as a monster spawn; preserved across load/save
	int getNpcSize() const {
		return npc_size;
	}
	void setNpcSize(int newsize) {
		npc_size = newsize;
	}

	bool isSelected() const {
		return selected;
	}
	void select() {
		selected = true;
	}
	void deselect() {
		selected = false;
	}

	// Does not compare selection!
	bool operator==(const Spawn& other) {
		return size == other.size;
	}
	bool operator!=(const Spawn& other) {
		return size != other.size;
	}

	void setSize(int newsize) {
		ASSERT(newsize >= 0);
		size = newsize;
		has_radius = true;
	}
	int getSize() const {
		return size;
	}

	// Nothing when the file of a TFS-RUST map gives none; the size is 0 then
	[[nodiscard]] std::optional<int> getRadius() const {
		return has_radius ? std::optional(size) : std::nullopt;
	}
	void clearRadius() {
		size = 0;
		has_radius = false;
	}

	// Takes over what belongs to another spawn of a TFS-RUST map with the same centre
	void join(Spawn&& other);

	// Only for TFS-RUST maps, where creatures belong to a spawn and not to the tile they stand on
	[[nodiscard]] const std::vector<SpawnEntry>& getEntries() const noexcept {
		return entries;
	}
	void setEntries(std::vector<SpawnEntry> new_entries);
	// SpawnLabel() of the entries, kept because it is drawn in every frame
	[[nodiscard]] const std::string& getLabel() const noexcept {
		return label;
	}

	// Place in the spawn file
	uint32_t file_order = LAST_IN_FILE;
	SpawnAttributes extra;

protected:
	int size;
	int npc_size = 0;
	uint8_t kinds = 0;
	bool has_radius = true;
	bool selected;

private:
	std::vector<SpawnEntry> entries;
	std::string label;
};

using SpawnPositionList = std::set<Position>;
using SpawnList = std::list<Spawn*>;

class Spawns {
public:
	Spawns();
	~Spawns();

	void addSpawn(Tile* tile);
	void removeSpawn(Tile* tile);

	SpawnPositionList::iterator begin() {
		return spawns.begin();
	}
	SpawnPositionList::const_iterator begin() const {
		return spawns.begin();
	}
	SpawnPositionList::iterator end() {
		return spawns.end();
	}
	SpawnPositionList::const_iterator end() const {
		return spawns.end();
	}
	SpawnPositionList::iterator erase(SpawnPositionList::iterator iter) {
		return spawns.erase(iter);
	}
	SpawnPositionList::iterator find(Position& pos) {
		return spawns.find(pos);
	}
	SpawnPositionList::const_iterator find(const Position& pos) const {
		return spawns.find(pos);
	}
	SpawnPositionList::iterator lower_bound(const Position& pos) {
		return spawns.lower_bound(pos);
	}
	SpawnPositionList::const_iterator lower_bound(const Position& pos) const {
		return spawns.lower_bound(pos);
	}

	[[nodiscard]] bool empty() const noexcept {
		return spawns.empty();
	}
	[[nodiscard]] size_t size() const noexcept {
		return spawns.size();
	}

private:
	SpawnPositionList spawns;
};

#endif
