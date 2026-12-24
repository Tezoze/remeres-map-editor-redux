//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_QUESTS_QUEST_PLAY_BAR_H_
#define RME_UI_QUESTS_QUEST_PLAY_BAR_H_

#include <wx/wx.h>

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

/// Starts and ends playing a quest, and says how far the player is.
class QuestPlayBar : public wxPanel {
public:
	explicit QuestPlayBar(wxWindow* parent);

	/// With several starts there is a choice.
	void ShowReady(const std::vector<std::string>& starts);
	void ShowPlaying(const std::string& status, bool can_undo);
	/// There is no quest, or nobody has walked through it yet.
	void ShowNothing();

	/// The index into the starts.
	std::function<void(size_t start)> on_play;
	std::function<void()> on_undo;
	std::function<void()> on_restart;
	std::function<void()> on_stop;

private:
	/// Owned by this window.
	wxButton* play_ = nullptr;
	wxChoice* starts_ = nullptr;
	wxStaticText* status_ = nullptr;
	wxButton* undo_ = nullptr;
	wxButton* restart_ = nullptr;
	wxButton* stop_ = nullptr;

	void show(bool ready, bool playing);
};

#endif // RME_UI_QUESTS_QUEST_PLAY_BAR_H_
