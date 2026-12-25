//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_QUESTS_QUEST_RETURN_BAR_H_
#define RME_UI_QUESTS_QUEST_RETURN_BAR_H_

#include <wx/wx.h>

#include <functional>

/// Above the map while the quest windows are hidden, so that the user finds the way back to them.
class QuestReturnBar : public wxPanel {
public:
	explicit QuestReturnBar(wxWindow* parent);

	std::function<void()> on_back;
};

#endif // RME_UI_QUESTS_QUEST_RETURN_BAR_H_
