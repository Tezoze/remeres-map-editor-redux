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

#include <wx/timer.h>
#include <wx/weakref.h>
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
class QuestEditDialog;
class QuestFindingsDialog;
class QuestFlowCanvas;
class QuestPlayBar;
class QuestStepPanel;
struct QuestEditTask;

/// Shows the quests of the TFS-RUST server the map belongs to. It writes only names and corrections; QuestEditDialog writes quest files.
class QuestWindow : public wxDialog {
public:
	QuestWindow(MapWindow* parent, Editor* editor);
	~QuestWindow() override;

	/// The map goes away: nothing uses it from now on.
	void DetachEditor();
	/// Asks about unsaved changes to a quest file. False when the user wants to go on, so the map must stay open.
	[[nodiscard]] bool MayClose();

	/// Shows the windows again that a jump has hidden. False when none were hidden.
	bool ComeBack();

	/// The list of findings goes away with the window. Nothing is shown while a jump keeps the windows hidden.
	bool Show(bool show = true) override;

private:
	Editor* editor_;
	/// Owned by this window.
	PaletteSearchCtrl* search_ = nullptr;
	wxChoice* version_ = nullptr;
	wxCheckBox* show_hidden_ = nullptr;
	wxCheckBox* hide_for_map_ = nullptr;
	wxButton* read_again_ = nullptr;
	wxButton* new_quest_ = nullptr;
	wxButton* findings_button_ = nullptr;
	NanoVGTableCtrl* list_ = nullptr;
	QuestPlayBar* play_bar_ = nullptr;
	QuestFlowCanvas* flow_ = nullptr;
	QuestStepPanel* details_ = nullptr;
	/// Made when it is wanted for the first time.
	QuestFindingsDialog* findings_ = nullptr;
	/// At most one quest file is edited at a time. The window goes away by itself.
	wxWeakRef<QuestEditDialog> edit_;
	/// The windows that a jump has hidden, this one first. Empty while they are shown.
	std::vector<wxWeakRef<wxWindow>> aside_;
	/// Runs between a jump and stepAside.
	wxTimer aside_timer_;
	/// The window that the jump came from.
	wxWeakRef<wxWindow> jumped_from_;
	/// Where the keyboard was when the windows were hidden.
	wxWeakRef<wxWindow> focus_;
	/// Opens a quest file as soon as the book is there again.
	std::function<void()> open_when_read_;

	std::filesystem::path root_;
	std::string map_name_;
	/// The one that is chosen in the list of versions.
	int version_read_ = wxNOT_FOUND;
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
	/// A number of the quest that is selected, CHESTS, or FIRST_LOG and more. It stays when the quests are grouped in another way.
	std::optional<uint64_t> selected_;
	/// Finds the script log that is selected in a new book. Its id may be another one then.
	std::optional<rme::quest::ScriptLogKey> selected_log_;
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
	/// What the player reads in the quest log now. Empty without a game, and when the quest is not listed.
	[[nodiscard]] std::string playedLogText() const;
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
	/// `from` is this window or one of its own.
	void jumpTo(const Position& position, wxWindow* from);
	/// Hides the windows, so that the marked tile can be seen. They cannot be moved instead: Wayland tells nobody where a window is.
	void stepAside();
	void openFile(const rme::quest::StepSource& source);

	void check();
	void showFindings();
	/// Which quest is selected.
	void tellFindings();
	void showQuestOf(uint32_t number);

	[[nodiscard]] const rme::quest::Quest* selectedQuest() const;
	/// Index into ScriptLogSet::logs. Nothing while no book is listed, and when no such log is selected.
	[[nodiscard]] std::optional<size_t> selectedLog() const;
	/// Changes the names, saves them and groups the quests again.
	void correct(const std::function<void(rme::quest::QuestNames&)>& change);
	using AddEntry = std::function<void(const wxString& label, bool enabled, const std::function<void()>& action)>;
	void addQuestEntries(const rme::quest::Quest& quest, const AddEntry& add);
	void showQuestMenu(const wxPoint& at, bool on_quest);
	void renameQuest();
	void joinQuest();
	void takeQuestApart();
	void showRowMenu(uint32_t row, const wxPoint& at);
	void joinRow(uint32_t row);
	void chooseDoor();

	/// False when the user goes on with the quest file that is open.
	[[nodiscard]] bool closeEdit();
	/// Closes the quest file that is open, and then calls `open` with the book there.
	void startEditing(std::function<void()> open);
	void editQuest(bool at_name);
	void editFile(const rme::quest::ServerFile& file, bool at_name);
	void editAnotherFile();
	void newQuest();
	void showEdit(QuestEditTask task);
	void onQuestSaved(uint32_t number);
	void onVersionChosen();

	void onClose(wxCloseEvent& event);
	void onCharHook(wxKeyEvent& event);
};

#endif // RME_UI_QUESTS_QUEST_WINDOW_H_
