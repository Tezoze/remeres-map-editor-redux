//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_QUESTS_QUEST_NUMBERS_PANEL_H_
#define RME_UI_QUESTS_QUEST_NUMBERS_PANEL_H_

#include "quest/quest_edits.h"

#include <wx/wx.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

/// The page with the numbers of a quest. It is made again after each change.
class QuestNumbersPanel : public wxPanel {
public:
	/// Gives the quest with a change.
	using Edit = std::function<rme::quest::Edited(rme::quest::QuestFile)>;
	/// Makes the change, or says why it cannot be made.
	using OnEdit = std::function<std::optional<std::string>(const Edit& edit)>;

	/// `free_number` finds a number for a new entry.
	QuestNumbersPanel(
		wxWindow* parent,
		const rme::quest::QuestFile& quest,
		std::function<std::optional<uint32_t>()> free_number,
		OnEdit on_edit
	);

	/// Takes over what was typed and is not finished. False when that cannot be done; the page says why.
	[[nodiscard]] bool Commit();

private:
	std::function<std::optional<uint32_t>()> free_number_;
	OnEdit on_edit_;
	std::vector<std::function<bool()>> commits_;
	wxStaticText* problem_ = nullptr;
	/// The rows no longer fit the quest, until the page is made again.
	bool outdated_ = false;

	void addNumber(wxFlexGridSizer* grid, const rme::quest::QuestNumber& number, bool own);
	/// `edit_of` gives the change for what was typed. When it cannot be made, the old text comes back.
	void addText(wxSizer* grid, const std::string& text, int width, std::function<Edit(const std::string& typed)> edit_of);
	bool edit(const Edit& change);
	void showProblem(const std::string& problem);
};

#endif // RME_UI_QUESTS_QUEST_NUMBERS_PANEL_H_
