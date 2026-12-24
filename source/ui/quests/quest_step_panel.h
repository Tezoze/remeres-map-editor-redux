//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_QUESTS_QUEST_STEP_PANEL_H_
#define RME_UI_QUESTS_QUEST_STEP_PANEL_H_

#include "quest/quest_words.h"

#include <wx/wx.h>

#include <cstddef>
#include <functional>
#include <string>

/// Tells everything about one step.
class QuestStepPanel : public wxPanel {
public:
	explicit QuestStepPanel(wxWindow* parent);

	/// `place_count`: on the map. `has_door_choice`: the user may say which door it is behind.
	void ShowStep(const rme::quest::StepText& text, size_t place_count, bool has_door_choice);
	void ShowNothing(const std::string& hint);
	/// Goes to the next place of the step. After the last one comes the first.
	void Jump();

	std::function<void(size_t place)> on_jump;
	std::function<void()> on_open_file;
	std::function<void()> on_choose_door;

private:
	/// Owned by this window.
	wxStaticText* title_ = nullptr;
	wxTextCtrl* text_ = nullptr;
	wxButton* jump_ = nullptr;
	wxButton* open_file_ = nullptr;
	wxButton* door_ = nullptr;
	size_t place_count_ = 0;
	size_t next_place_ = 0;

	void showNextPlace();
};

#endif // RME_UI_QUESTS_QUEST_STEP_PANEL_H_
