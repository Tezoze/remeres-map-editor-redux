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

#include "app/main.h"

#include "map/tile.h"
#include "game/spawn.h"

void Spawn::setEntries(std::vector<SpawnEntry> new_entries) {
	entries = std::move(new_entries);
	label = SpawnLabel(entries);
}

void Spawn::join(Spawn&& other) {
	if (const auto radius = other.getRadius(); radius && radius > getRadius()) {
		setSize(*radius);
	}
	auto all = std::move(entries);
	std::ranges::move(other.entries, std::back_inserter(all));
	setEntries(std::move(all));
	for (auto& attribute : other.extra) {
		// Two attributes with one name would make the file unreadable.
		if (!std::ranges::contains(extra, attribute.first, &SpawnAttributes::value_type::first)) {
			extra.push_back(std::move(attribute));
		}
	}
	file_order = std::min(file_order, other.file_order);
	selected = selected || other.selected;
}

Spawns::Spawns() {
	////
}

Spawns::~Spawns() {
	////
}

void Spawns::addSpawn(Tile* tile) {
	ASSERT(tile->spawn);

	auto it = spawns.insert(tile->getPosition());
	ASSERT(it.second);
}

void Spawns::removeSpawn(Tile* tile) {
	ASSERT(tile->spawn);
	spawns.erase(tile->getPosition());
#if 0
	SpawnPositionList::iterator iter = begin();
	while(iter != end()) {
		if(*iter == tile->getPosition()) {
			spawns.erase(iter);
			return;
		}
		++iter;
	}
	ASSERT(false);
#endif
}

std::ostream& operator<<(std::ostream& os, const Spawn& spawn) {
	os << &spawn << ":: -> " << spawn.getSize() << std::endl;
	return os;
}
