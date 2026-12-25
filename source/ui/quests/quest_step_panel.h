//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_QUESTS_QUEST_STEP_PANEL_H_
#define RME_UI_QUESTS_QUEST_STEP_PANEL_H_

#include "quest/quest_file_steps.h"
#include "quest/quest_words.h"

#include <wx/wx.h>

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

/// Tells everything about one step.
class QuestStepPanel : public wxPanel {
public:
	explicit QuestStepPanel(wxWindow* parent);

	/// `place_count`: on the map. `destinations`: where it brings the player.
	/// `has_door_choice`: the user may say which door it is behind.
	void ShowStep(
		const rme::quest::StepText& text,
		size_t place_count,
		std::vector<rme::quest::StepDestination> destinations,
		bool has_door_choice
	);
	void ShowNothing(const std::string& hint);
	/// Goes to the next place of the step. After the last one comes the first.
	void Jump();

	/// While playing, below the text: the results to choose from. Without one, `missing` says why.
	void ShowPlay(const std::vector<std::string>& results, const std::string& missing);
	void HidePlay();
	/// The keyboard goes to the choice of results.
	void FocusResults();

	std::function<void(size_t place)> on_jump;
	std::function<void(const Position& to)> on_follow;
	/// The index into the results.
	std::function<void(size_t result)> on_make;
	std::function<void()> on_open_file;
	std::function<void()> on_choose_door;

private:
	/// Owned by this window.
	wxStaticText* title_ = nullptr;
	wxTextCtrl* text_ = nullptr;
	wxStaticText* missing_ = nullptr;
	wxChoice* results_ = nullptr;
	wxButton* make_ = nullptr;
	wxButton* jump_ = nullptr;
	wxButton* follow_ = nullptr;
	wxButton* open_file_ = nullptr;
	wxButton* door_ = nullptr;
	size_t place_count_ = 0;
	size_t next_place_ = 0;
	std::vector<rme::quest::StepDestination> destinations_;
	size_t next_destination_ = 0;

	void showNextPlace();
	/// Goes to the next destination of the step. After the last one comes the first.
	void follow();
	void showNextDestination();
};

#endif // RME_UI_QUESTS_QUEST_STEP_PANEL_H_
