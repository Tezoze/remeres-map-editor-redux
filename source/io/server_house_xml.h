//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_IO_SERVER_HOUSE_XML_H_
#define RME_IO_SERVER_HOUSE_XML_H_

#include "ext/pugixml.hpp"

class Map;

/// Keeps everything that stands in the house file.
inline constexpr unsigned int kHouseParseFlags = pugi::parse_full;

/// Reads the houses of a TFS-RUST map as the server does. The map keeps a copy of `doc`, which must be read with
/// kHouseParseFlags. False when there is no <houses>.
[[nodiscard]] bool LoadServerHouses(Map& map, const pugi::xml_document& doc);

/// Fills an empty document with the file as it was read and changes only what was edited.
void WriteServerHouses(const Map& map, pugi::xml_document& doc);

#endif // RME_IO_SERVER_HOUSE_XML_H_
