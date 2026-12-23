#ifndef RME_RON_ITEM_ROWS_H_
#define RME_RON_ITEM_ROWS_H_

#include "item_definitions/core/item_definition_rows.h"
#include "item_definitions/formats/ron/ron_item_catalog.h"

#include <optional>
#include <string>

/// Turns a row of items.ron into a row of the editor. items.ron says what an item is, the client file only how it looks.
namespace rme::ron {
	/// Names the item and the first field the editor needs but cannot use: `Item id 3280: attack must be ...`.
	/// The functions below want a row without such a field.
	[[nodiscard]] std::optional<std::string> FindUnusableField(const ItemRow& row);

	/// The client id the item is drawn as: `disguise`, else its own id.
	[[nodiscard]] ClientItemId DrawnClientId(const ItemRow& row);

	/// `drawn` is the client's entry for DrawnClientId(row).
	[[nodiscard]] ResolvedItemDefinitionRow ToDefinitionRow(const ItemRow& row, const DatItemFragment& drawn);
} // namespace rme::ron

#endif
