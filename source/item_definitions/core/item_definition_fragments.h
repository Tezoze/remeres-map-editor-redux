#ifndef RME_ITEM_DEFINITION_FRAGMENTS_H_
#define RME_ITEM_DEFINITION_FRAGMENTS_H_

#include "app/client_version.h"
#include "item_definitions/core/item_definition_rows.h"
#include "item_definitions/formats/ron/ron_item_catalog.h"

#include <unordered_map>
#include <vector>

class GraphicManager;
struct DatCatalog;

struct ItemDefinitionVersionInfo {
	uint32_t major_version = 0;
	uint32_t minor_version = 0;
	uint32_t build_number = 0;
};

struct ItemDefinitionFragments {
	std::unordered_map<ClientItemId, DatItemFragment> dat;
	std::unordered_map<ServerItemId, OtbItemFragment> otb;
	std::unordered_map<ServerItemId, XmlItemFragment> xml;
	rme::ron::Catalog ron;
	ItemDefinitionVersionInfo version;
};

struct ItemDefinitionLoadInput {
	ItemDefinitionMode mode = ItemDefinitionMode::DatOtb;
	wxFileName dat_path;
	wxFileName otb_path;
	wxFileName xml_path;
	std::vector<wxFileName> xml_paths;
	ItemCatalogSource item_catalog;
	ClientVersion* client_version = nullptr;
	GraphicManager* graphics = nullptr;
	const DatCatalog* dat_catalog = nullptr;
	size_t max_entries = 0;
};

#endif
