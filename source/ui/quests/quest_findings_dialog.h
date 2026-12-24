//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_QUESTS_QUEST_FINDINGS_DIALOG_H_
#define RME_UI_QUESTS_QUEST_FINDINGS_DIALOG_H_

#include "quest/quest_checks.h"

#include <wx/wx.h>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

class NanoVGTableCtrl;
class PaletteSearchCtrl;
struct TableRow;

/// Lists what is wrong or unclear in the quests. It stays open beside the quest window, and closing only hides it.
class QuestFindingsDialog : public wxDialog {
public:
	explicit QuestFindingsDialog(wxWindow* parent);

	void ShowFindings(std::vector<rme::quest::FindingGroup> groups);

	std::function<void(const Position&)> on_jump;
	std::function<void(const rme::quest::StepSource&)> on_open_file;
	/// A number of the quest.
	std::function<void(uint32_t number)> on_show_quest;

private:
	/// Owned by this window.
	PaletteSearchCtrl* search_ = nullptr;
	NanoVGTableCtrl* list_ = nullptr;
	wxTextCtrl* text_ = nullptr;
	wxButton* jump_ = nullptr;
	wxButton* open_file_ = nullptr;
	wxButton* show_quest_ = nullptr;

	std::vector<rme::quest::FindingGroup> groups_;
	std::map<rme::quest::FindingGroup::Kind, bool> folded_{{rme::quest::FindingGroup::Kind::Hints, true}};
	/// The line that is selected, or nullptr for none and for the title of a group.
	const rme::quest::FindingLine* selected_ = nullptr;

	void fillList();
	void select(const TableRow* row);
	void toggle(const TableRow& row);
	void jump();
	void openFile();
	void showQuest();
};

#endif // RME_UI_QUESTS_QUEST_FINDINGS_DIALOG_H_
