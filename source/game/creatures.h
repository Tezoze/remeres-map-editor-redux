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

#ifndef RME_CREATURES_H_
#define RME_CREATURES_H_

#include "game/outfit.h"
#include "map/map_version_id.h"
#include <wx/filename.h>
#include "ext/pugixml.hpp"

#include <map>
#include <string>
#include <string_view>
#include <vector>

class CreatureType;
class CreatureBrush;

// Ignores the case of names, so looking one up needs no copy in lower case.
struct CreatureNameLess {
	using is_transparent = void;
	[[nodiscard]] bool operator()(std::string_view a, std::string_view b) const noexcept;
};

using CreatureMap = std::map<std::string, CreatureType*, CreatureNameLess>;

class CreatureDatabase {
protected:
	CreatureMap creature_map;
	// NPCs that share the name of a monster. creature_map holds one creature for a name, and that is the monster.
	std::map<std::string, Outfit, CreatureNameLess> npc_twin_looks;

public:
	using iterator = CreatureMap::iterator;
	using const_iterator = CreatureMap::const_iterator;

	CreatureDatabase();
	~CreatureDatabase();

	void clear(bool standard_only = false);

	CreatureType* operator[](const std::string& name);
	// The unknown look when there is no such creature
	[[nodiscard]] const Outfit& lookOf(std::string_view name, bool is_npc) const;
	// Is there a monster, or an NPC, with this name?
	[[nodiscard]] bool knows(std::string_view name, bool is_npc) const;
	// Null when no brush places this creature as that kind
	[[nodiscard]] CreatureBrush* brushOf(std::string_view name, bool is_npc) const;
	CreatureType* addMissingCreatureType(const std::string& name, bool isNpc);
	CreatureType* addCreatureType(const std::string& name, bool isNpc, const Outfit& outfit);

	// A TFS-RUST server keeps its creatures in Lua, so there are no files the editor could import.
	[[nodiscard]] bool canImportMissing(MapDialect dialect) const;
	iterator begin() {
		return creature_map.begin();
	}
	iterator end() {
		return creature_map.end();
	}

	bool loadFromXML(const wxFileName& filename, bool standard, wxString& error, std::vector<std::string>& warnings);
	bool importXMLFromOT(const wxFileName& filename, wxString& error, std::vector<std::string>& warnings);

	bool saveToXML(const wxFileName& filename);
};

class CreatureType {
public:
	CreatureType();
	CreatureType(const CreatureType& ct);
	CreatureType& operator=(const CreatureType& ct);
	~CreatureType();

	bool isNpc;
	bool missing;
	bool in_other_tileset;
	bool standard;
	std::string name;
	Outfit outfit;
	CreatureBrush* brush;

	static void preserve_assign_creature_fields(CreatureType* dest, const CreatureType& src);

	static CreatureType* loadFromXML(pugi::xml_node node, std::vector<std::string>& warnings, std::string_view fallbackType = "");
	static CreatureType* loadFromOTXML(const wxFileName& filename, pugi::xml_document& node, std::vector<std::string>& warnings);
};

extern CreatureDatabase g_creatures;

#endif
