//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_QUESTS_QUEST_WINDOW_H_
#define RME_UI_QUESTS_QUEST_WINDOW_H_

#include "quest/quest_flow.h"
#include "quest/quest_loader.h"
#include "quest/quest_names.h"
#include "quest/quest_play.h"
#include "quest/quest_words.h"

#include <wx/wx.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class Editor;
class MapWindow;
class NanoVGTableCtrl;
class PaletteSearchCtrl;
class QuestFindingsDialog;
class QuestFlowCanvas;
class QuestPlayBar;
class QuestStepPanel;

/// Shows the quests of the TFS-RUST server the map belongs to. Writes only names and corrections, never the files of the server.
class QuestWindow : public wxDialog {
public:
	QuestWindow(MapWindow* parent, Editor* editor);
	~QuestWindow() override;

	/// The map goes away: nothing uses it from now on.
	void DetachEditor();

	/// The list of findings goes away with the window.
	bool Show(bool show = true) override;

private:
	Editor* editor_;
	/// Owned by this window.
	PaletteSearchCtrl* search_ = nullptr;
	wxChoice* version_ = nullptr;
	wxCheckBox* show_hidden_ = nullptr;
	wxButton* read_again_ = nullptr;
	wxButton* findings_button_ = nullptr;
	NanoVGTableCtrl* list_ = nullptr;
	QuestPlayBar* play_bar_ = nullptr;
	QuestFlowCanvas* flow_ = nullptr;
	QuestStepPanel* details_ = nullptr;
	/// Made when it is wanted for the first time.
	QuestFindingsDialog* findings_ = nullptr;

	std::filesystem::path root_;
	std::string map_name_;
	/// Nothing when the file cannot be read. It is left alone then.
	std::optional<rme::quest::QuestNames> names_;

	/// The book is in the list.
	bool listed_ = false;
	/// The quest that is selected is in the middle.
	bool drawn_ = false;
	std::vector<std::string> search_texts_;
	std::vector<rme::quest::FindingGroup> finding_groups_;
	/// The findings of all walks are among them.
	bool all_checked_ = false;
	/// A number of the quest that is selected, or CHESTS. It stays when the quests are grouped in another way.
	std::optional<uint64_t> selected_;
	std::optional<uint32_t> step_;
	/// Finds the step again in a new book.
	std::optional<rme::quest::StepSource> step_source_;
	/// The boxes of the selected quest, without the marks of a game.
	std::vector<rme::quest::FlowRow> rows_;
	std::vector<rme::quest::Given> starts_;

	/// Behind the others, so its thread ends before the rest goes away.
	rme::quest::QuestLoader loader_;
	/// Points into the book of the loader, so it goes first. Nothing while nobody plays.
	std::unique_ptr<rme::quest::QuestPlay> play_;

	[[nodiscard]] wxSizer* makeLeftSide();
	void read();
	[[nodiscard]] bool loadNames();
	[[nodiscard]] rme::quest::Corrections corrections() const;
	void forgetBook();
	void onNews();

	void fillList();
	void drawSelected();
	void selectQuest(uint64_t id);
	void showStep(uint32_t step);
	/// Without a selected box: what to do, or what the player has.
	void showNoStep();

	void showStarts();
	void play(size_t start);
	void showGame();
	/// The moves of the step that are possible now, as indexes into QuestPlay::possible.
	[[nodiscard]] std::vector<size_t> movesOf(uint32_t step) const;
	void makeMove(size_t result);
	/// Enter or a double click on a box.
	void activate(uint32_t step);
	void undo();
	void stopPlaying();
	void jumpTo(const Position& position);
	void openFile(const rme::quest::StepSource& source);

	void check();
	void showFindings();
	void showQuestOf(uint32_t number);

	[[nodiscard]] const rme::quest::Quest* selectedQuest() const;
	/// Changes the names, saves them and groups the quests again.
	void correct(const std::function<void(rme::quest::QuestNames&)>& change);
	void showQuestMenu(const wxPoint& at);
	void renameQuest();
	void joinQuest();
	void takeQuestApart();
	void showRowMenu(uint32_t row, const wxPoint& at);
	void joinRow(uint32_t row);
	void chooseDoor();

	void onClose(wxCloseEvent& event);
	void onCharHook(wxKeyEvent& event);
};

#endif // RME_UI_QUESTS_QUEST_WINDOW_H_
