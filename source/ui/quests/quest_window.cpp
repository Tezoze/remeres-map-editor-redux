//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "ui/quests/quest_window.h"

#include "app/settings.h"
#include "editor/editor.h"
#include "io/tfs_rust_data.h"
#include "item_definitions/core/item_definition_store.h"
#include "palette/controls/palette_search_ctrl.h"
#include "rendering/ui/map_display.h"
#include "ui/dialog_util.h"
#include "ui/gui.h"
#include "ui/map_window.h"
#include "ui/quests/quest_edit_dialog.h"
#include "ui/quests/quest_findings_dialog.h"
#include "ui/quests/quest_flow_canvas.h"
#include "ui/quests/quest_play_bar.h"
#include "ui/quests/quest_step_panel.h"
#include "ui/theme.h"
#include "util/file_system.h"
#include "util/nanovg_table_ctrl.h"
#include "quest/map_quest_places.h"
#include "quest/played_log.h"
#include "quest/quest_draft_checks.h"
#include "quest/quest_file_store.h"
#include "quest/script_log_words.h"
#include "quest/server_files.h"

#include <wx/choicdlg.h>
#include <wx/menu.h>
#include <wx/settings.h>
#include <wx/textdlg.h>

#include <algorithm>
#include <cstdlib>
#include <format>
#include <limits>
#include <utility>
#include <variant>

using namespace rme::quest;

namespace {

	/// The id of "Single chests" in the list. A quest has its lowest number.
	constexpr uint64_t CHESTS = std::numeric_limits<uint64_t>::max();
	/// The id of the first quest log that a script makes, above every quest number. The others follow.
	constexpr uint64_t FIRST_LOG = uint64_t(1) << 32;
	constexpr std::string_view HINT = "Click a box to see everything about the step.\n\n"
									  "Double-click it to go to its place on the map.\n\n"
									  "\"Play\" lets you do the steps yourself, one after the other.\n\n"
									  "Right-click a quest in the list, or a row, to give it a name or to correct it.\n\n"
									  "Double-click a quest of a quest file to edit it.";

	std::string itemName(uint32_t id) {
		const auto item = g_item_definitions.get(id);
		std::string name(item ? item.name() : std::string_view());
		return name.empty() ? std::format("item {}", id) : name;
	}

	/// For the details, where an item should be found by its id.
	std::string itemNameAndId(uint32_t id) {
		const auto item = g_item_definitions.get(id);
		const std::string_view name = item ? item.name() : std::string_view();
		return name.empty() ? std::format("item {}", id) : std::format("{} ({})", name, id);
	}

	TableRow listRow(uint64_t id, std::string title, std::string steps) {
		TableRow row;
		row.id = id;
		row.cells = {std::move(title), std::move(steps)};
		return row;
	}

	/// The new name, or nothing when it stays.
	std::optional<std::string> askName(wxWindow* parent, const std::string& title, const std::string& name) {
		wxTextEntryDialog dialog(parent, "Name (leave it empty to take the name away):", wxstr(title), wxstr(name));
		if (dialog.ShowModal() != wxID_OK) {
			return std::nullopt;
		}
		std::string entered = wxString(dialog.GetValue()).Trim().Trim(false).utf8_string();
		return entered == name ? std::nullopt : std::optional(std::move(entered));
	}

	/// "227: Kevin, Chest", so that a number can be told from the others.
	std::string describeNumber(const QuestBook& book, const Quest& quest, uint32_t number) {
		std::vector<std::string> titles;
		for (const uint32_t step : quest.steps) {
			if (std::ranges::contains(book.steps[step].sets, number, &NumberAssignment::first)) {
				std::string title = StepTitle(book, step, itemName);
				if (!std::ranges::contains(titles, title)) {
					titles.push_back(std::move(title));
				}
			}
		}
		constexpr size_t MOST = 3;
		std::string text = std::format("{}", number);
		for (size_t i = 0; i < std::min(titles.size(), MOST); ++i) {
			text += (i == 0 ? ": " : ", ") + titles[i];
		}
		return text + (titles.size() > MOST ? ", ..." : "");
	}

	/// Which versions read the files of a version folder.
	std::string layerText(uint32_t layer) {
		if (layer == 0) {
			return "Every version";
		}
		std::string text;
		for (const VersionChoice& choice : VersionChoices()) {
			if (std::ranges::contains(LayersOf(choice.version), layer)) {
				text += (text.empty() ? "Only " : ", ") + std::string(choice.name);
			}
		}
		return text;
	}

} // namespace

QuestWindow::QuestWindow(MapWindow* parent, Editor* editor) :
	wxDialog(parent, wxID_ANY, "Quests", wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
	editor_(editor),
	loader_([this] { CallAfter(&QuestWindow::onNews); }) {
	SetBackgroundColour(Theme::Get(Theme::Role::Surface));
	auto* sizer = new wxBoxSizer(wxHORIZONTAL);
	sizer->Add(makeLeftSide(), wxSizerFlags().Expand().Border(wxALL, FromDIP(8)));

	auto* middle = new wxBoxSizer(wxVERTICAL);
	play_bar_ = new QuestPlayBar(this);
	play_bar_->on_play = [this](size_t start) { play(start); };
	play_bar_->on_undo = [this] { undo(); };
	play_bar_->on_restart = [this] {
		play_->restart();
		showGame();
	};
	play_bar_->on_stop = [this] { stopPlaying(); };
	middle->Add(play_bar_, wxSizerFlags().Expand().Border(wxBOTTOM, FromDIP(6)));
	flow_ = new QuestFlowCanvas(this);
	flow_->on_select = [this](std::optional<uint32_t> step) {
		if (step) {
			showStep(*step);
		} else {
			step_source_.reset();
			showNoStep();
		}
	};
	flow_->on_jump = [this](uint32_t step) { activate(step); };
	flow_->on_row_menu = [this](uint32_t row, const wxPoint& at) { showRowMenu(row, at); };
	middle->Add(flow_, wxSizerFlags(1).Expand());
	sizer->Add(middle, wxSizerFlags(1).Expand().Border(wxTOP | wxBOTTOM, FromDIP(8)));

	details_ = new QuestStepPanel(this);
	details_->SetMinSize(FromDIP(wxSize(250, -1)));
	details_->on_follow = [this](const Position& to) { jumpTo(to, this); };
	details_->on_jump = [this](size_t place) {
		if (step_ && listed_) {
			jumpTo(loader_.book()->steps[*step_].places[place], this);
		}
	};
	details_->on_make = [this](size_t result) { makeMove(result); };
	details_->on_open_file = [this] {
		if (step_source_) {
			openFile(*step_source_);
		}
	};
	details_->on_choose_door = [this] { chooseDoor(); };
	sizer->Add(details_, wxSizerFlags().Expand().Border(wxALL, FromDIP(8)));
	SetSizer(sizer);

	SetMinSize(FromDIP(wxSize(880, 480)));
	SetSize(FromDIP(wxSize(1340, 780)));
	CenterOnParent();
	Bind(wxEVT_CLOSE_WINDOW, &QuestWindow::onClose, this);
	Bind(wxEVT_CHAR_HOOK, &QuestWindow::onCharHook, this);
	aside_timer_.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { stepAside(); });

	// The window is there first, because the map takes a moment.
	flow_->ShowMessage("Reading...");
	CallAfter([this] {
		read();
		search_->SetFocus();
	});
}

QuestWindow::~QuestWindow() {
	DetachEditor();
}

bool QuestWindow::Show(bool show) {
	if (show && !aside_.empty()) {
		return false;
	}
	if (!show && findings_) {
		findings_->Hide();
	}
	return wxDialog::Show(show);
}

void QuestWindow::DetachEditor() {
	play_.reset();
	loader_.stop();
	editor_ = nullptr;
}

wxSizer* QuestWindow::makeLeftSide() {
	auto* sizer = new wxBoxSizer(wxVERTICAL);
	const wxSizerFlags flags = wxSizerFlags().Expand().Border(wxBOTTOM, FromDIP(6));

	search_ = new PaletteSearchCtrl(this);
	search_->SetDescriptiveText("Quest, number or NPC...");
	search_->SetMinSize(FromDIP(wxSize(250, -1)));
	search_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { fillList(); });
	sizer->Add(search_, flags);

	list_ = new NanoVGTableCtrl(this);
	list_->SetColumns({
		{.id = "quest", .title = "Quest", .width = 0, .align = NVG_ALIGN_LEFT, .sortable = false},
		{.id = "steps", .title = "Steps", .width = 62, .align = NVG_ALIGN_LEFT, .sortable = false},
	});
	list_->SetOnSelect([this](int, const TableRow& row) { selectQuest(row.id); });
	list_->SetOnContextMenu([this](int, const TableRow* row, const wxPoint& at) { showQuestMenu(at, row != nullptr); });
	list_->SetOnActivate([this](int, const TableRow&) { editQuest(false); });
	sizer->Add(list_, wxSizerFlags(1).Expand().Border(wxBOTTOM, FromDIP(6)));

	show_hidden_ = new wxCheckBox(this, wxID_ANY, "Show hidden quests");
	show_hidden_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { fillList(); });
	sizer->Add(show_hidden_, flags);

	hide_for_map_ = new wxCheckBox(this, wxID_ANY, "Hide when going to the map");
	hide_for_map_->SetToolTip("The quest windows make room, so that you see the marked tile. A button above the map brings them back.");
	hide_for_map_->SetValue(g_settings.getBoolean(Config::QUESTS_HIDE_FOR_MAP));
	hide_for_map_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
		g_settings.setInteger(Config::QUESTS_HIDE_FOR_MAP, hide_for_map_->GetValue());
	});
	sizer->Add(hide_for_map_, flags);

	new_quest_ = new wxButton(this, wxID_ANY, "New quest...");
	new_quest_->SetToolTip("Makes a new quest file for the server");
	new_quest_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { startEditing([this] { newQuest(); }); });
	sizer->Add(new_quest_, flags);

	findings_button_ = new wxButton(this, wxID_ANY, "");
	findings_button_->SetToolTip("Mistakes in the quests, and what cannot be read");
	findings_button_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { showFindings(); });
	findings_button_->Hide();
	sizer->Add(findings_button_, flags);

	auto* bottom = new wxBoxSizer(wxHORIZONTAL);
	version_ = new wxChoice(this, wxID_ANY);
	version_->SetToolTip("Which version of the game the server runs");
	for (const VersionChoice& choice : VersionChoices()) {
		version_->Append(wxstr(std::format("{}{}", choice.name, choice.exact ? "" : " (approximate)")));
	}
	version_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { onVersionChosen(); });
	bottom->Add(version_, wxSizerFlags(1).CentreVertical().Border(wxRIGHT, FromDIP(6)));
	read_again_ = new wxButton(this, wxID_ANY, "Read again");
	read_again_->SetToolTip("Reads the map and the files of the server again");
	read_again_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { read(); });
	bottom->Add(read_again_, wxSizerFlags().CentreVertical());
	sizer->Add(bottom, wxSizerFlags().Expand());
	return sizer;
}

void QuestWindow::read() {
	if (!editor_) {
		return;
	}
	const std::filesystem::path map(wxstr(editor_->map.getFilename()).ToStdWstring());
	const auto data = rme::tfs_rust::FindDataRoot(map);
	for (wxWindow* control : std::initializer_list<wxWindow*>{search_, version_, show_hidden_, read_again_, new_quest_}) {
		control->Enable(data.has_value());
	}
	if (!data) {
		forgetBook();
		loader_.clear();
		flow_->ShowMessage(
			"This map does not lie in the data folder of a TFS-RUST server, so there are no quests to show. "
			"Open the map from the folder of the server."
		);
		details_->ShowNothing("");
		return;
	}
	map_name_ = FileSystem::PathToUtf8(map.filename());
	const auto choices = VersionChoices();
	if (root_ != data->root) {
		root_ = data->root;
		const auto start = std::ranges::find(choices, StartVersion(root_), &VersionChoice::version);
		version_->SetSelection(start == choices.end() ? 0 : static_cast<int>(start - choices.begin()));
	}
	version_read_ = version_->GetSelection();
	open_when_read_ = nullptr;
	static_cast<void>(loadNames());
	QuestPlaces places;
	{
		const ScopedLoadingBar bar("Looking for NPCs, chests and doors...");
		places = FindQuestPlaces(editor_->map);
	}
	// Only now: news of the old book may come in while a message about the names is open.
	forgetBook();
	loader_.read({.root = root_, .version = choices[version_->GetSelection()].version, .places = std::move(places)}, corrections());
}

bool QuestWindow::loadNames() {
	const std::filesystem::path file = root_ / "editor" / "quests.json";
	auto names = QuestNames::Load(file);
	if (names) {
		names_ = std::move(*names);
		return true;
	}
	names_.reset();
	DialogUtil::PopupDialog(
		this,
		"Names of quests",
		wxstr(
			std::format(
				"{}\n\n{}\n\nThe quests are shown without their names. Nothing can be renamed or corrected until the file is repaired.",
				FileSystem::PathToUtf8(file),
				names.error()
			)
		),
		wxOK | wxICON_WARNING
	);
	return false;
}

Corrections QuestWindow::corrections() const {
	return names_ ? names_->forMap(map_name_) : Corrections();
}

void QuestWindow::forgetBook() {
	loader_.stop();
	play_.reset();
	play_bar_->ShowNothing();
	listed_ = false;
	drawn_ = false;
	step_.reset();
	search_texts_.clear();
	finding_groups_.clear();
	all_checked_ = false;
	findings_button_->Disable();
	if (findings_) {
		findings_->ShowFindings({});
	}
	list_->ClearRows();
	flow_->ShowMessage("Reading...");
	showNoStep();
}

void QuestWindow::onNews() {
	if (!editor_) {
		return;
	}
	if (const std::string error = loader_.error(); !error.empty()) {
		flow_->ShowMessage("The files of the server cannot be read: " + error);
		return;
	}
	const QuestBook* book = loader_.book();
	if (!book) {
		return;
	}
	if (!listed_) {
		listed_ = true;
		for (const Quest& quest : book->quests) {
			search_texts_.push_back(SearchText(*book, quest, itemName));
		}
		if (selected_log_) {
			const auto log = FindScriptLog(book->script_logs, *selected_log_);
			selected_ = log ? std::optional(FIRST_LOG + *log) : std::nullopt;
			if (!log) {
				selected_log_.reset();
			}
		}
		check();
		fillList();
		if (open_when_read_) {
			CallAfter([this, open = std::exchange(open_when_read_, nullptr)] { startEditing(open); });
		}
	} else if (!all_checked_ && !loader_.isBusy()) {
		check();
	}
	if (!drawn_) {
		drawSelected();
	}
}

void QuestWindow::check() {
	const QuestBook& book = *loader_.book();
	std::vector<Finding> findings = loader_.findings();
	findings.append_range(CheckPlaces(book, [this](const Position& at) { return LookAtTile(editor_->map, at); }, itemName));
	all_checked_ = !loader_.isBusy();
	for (size_t quest = 0; all_checked_ && quest < book.quests.size(); ++quest) {
		if (auto finding = CheckWalks(book, book.quests[quest], *loader_.walksOf(quest))) {
			findings.push_back(std::move(*finding));
		}
	}
	finding_groups_ = GroupFindings(findings, ReadingGaps(book), itemName);
	findings_button_->SetLabel(wxstr(FindingsLabel(finding_groups_, all_checked_)));
	findings_button_->Show(!finding_groups_.empty());
	findings_button_->Enable();
	Layout();
	if (findings_) {
		tellFindings();
		findings_->ShowFindings(finding_groups_);
	}
}

void QuestWindow::tellFindings() {
	if (findings_) {
		const Quest* quest = selectedQuest();
		findings_->ShowQuest(quest ? quest->numbers : std::vector<uint32_t>());
	}
}

void QuestWindow::showFindings() {
	if (!findings_) {
		findings_ = new QuestFindingsDialog(this);
		findings_->on_jump = [this](const Position& position) { jumpTo(position, findings_); };
		findings_->on_open_file = [this](const StepSource& source) { openFile(source); };
		findings_->on_show_quest = [this](uint32_t number) { showQuestOf(number); };
		tellFindings();
		findings_->ShowFindings(finding_groups_);
	}
	findings_->Show();
	findings_->Raise();
}

void QuestWindow::showQuestOf(uint32_t number) {
	const QuestBook* book = listed_ ? loader_.book() : nullptr;
	const Quest* quest = book ? QuestOf(*book, number) : nullptr;
	if (!quest) {
		return;
	}
	if (quest->hidden) {
		show_hidden_->SetValue(true);
	}
	search_->ChangeValue("");
	selectQuest(quest->numbers.front());
	fillList();
}

void QuestWindow::fillList() {
	const QuestBook* book = listed_ ? loader_.book() : nullptr;
	if (!book) {
		return;
	}
	const std::string wanted = search_->GetValue().Lower().Trim().Trim(false).utf8_string();
	std::vector<TableRow> rows;
	for (size_t i = 0; i < book->quests.size(); ++i) {
		const Quest& quest = book->quests[i];
		if ((quest.hidden && !show_hidden_->GetValue()) || !search_texts_[i].contains(wanted)) {
			continue;
		}
		rows.push_back(
			listRow(quest.numbers.front(), QuestTitle(quest) + (quest.hidden ? " (hidden)" : ""), std::format("{}", quest.steps.size()))
		);
	}
	if (!book->single_chests.empty() && std::string_view("single chests").contains(wanted)) {
		rows.push_back(listRow(CHESTS, "Single chests", std::format("{}", book->single_chests.size())));
	}
	const std::vector<ScriptLog>& logs = book->script_logs.logs;
	for (size_t i = 0; i < logs.size(); ++i) {
		if (SearchText(logs[i]).contains(wanted)) {
			rows.push_back(listRow(FIRST_LOG + i, ScriptLogTitle(logs[i]), ""));
		}
	}
	list_->SetRows(std::move(rows));
	if (const Quest* quest = selectedQuest()) {
		list_->SelectById(quest->numbers.front());
	} else if (selected_ == CHESTS || selectedLog()) {
		list_->SelectById(*selected_);
	} else {
		// Else it marks whatever has the old id now.
		list_->ClearSelection();
	}
}

const Quest* QuestWindow::selectedQuest() const {
	const QuestBook* book = listed_ ? loader_.book() : nullptr;
	return book && selected_ && *selected_ < FIRST_LOG ? QuestOf(*book, static_cast<uint32_t>(*selected_)) : nullptr;
}

std::optional<size_t> QuestWindow::selectedLog() const {
	const QuestBook* book = listed_ ? loader_.book() : nullptr;
	const bool is_log = book && selected_ && *selected_ >= FIRST_LOG && *selected_ - FIRST_LOG < book->script_logs.logs.size();
	return is_log ? std::optional(static_cast<size_t>(*selected_ - FIRST_LOG)) : std::nullopt;
}

void QuestWindow::selectQuest(uint64_t id) {
	if (selected_ == id && drawn_) {
		return;
	}
	selected_ = id;
	const auto log = selectedLog();
	selected_log_ = log ? std::optional(KeyOfScriptLog(loader_.book()->script_logs, *log)) : std::nullopt;
	step_source_.reset();
	drawn_ = false;
	play_.reset();
	play_bar_->ShowNothing();
	showNoStep();
	drawSelected();
	tellFindings();
}

void QuestWindow::drawSelected() {
	const QuestBook* book = listed_ ? loader_.book() : nullptr;
	if (!book) {
		return;
	}
	starts_.clear();
	if (selected_ == CHESTS) {
		rows_ = SingleChests(*book, itemName);
	} else if (const Quest* quest = selectedQuest()) {
		const QuestWalks* walks = loader_.walksOf(static_cast<size_t>(quest - book->quests.data()));
		if (!walks) {
			flow_->ShowMessage("Reading...");
			return;
		}
		rows_ = BuildFlow(*book, *quest, *walks, itemName);
		starts_ = StartsOf(*walks);
	} else if (selectedLog()) {
		drawn_ = true;
		rows_.clear();
		flow_->ShowMessage("This quest log is made by a script. It has no steps to draw.");
		showNoStep();
		return;
	} else {
		flow_->ShowMessage(book->quests.empty() ? "This server has no quests for this version." : "Choose a quest on the left.");
		return;
	}
	drawn_ = true;
	std::optional<uint32_t> step;
	for (const FlowRow& row : rows_) {
		for (const FlowLane& lane : row.lanes) {
			for (const FlowBox& box : lane.boxes) {
				if (step_source_ && !step) {
					const StepSource source = SourceOf(*book, box.step);
					step = source.path == step_source_->path && source.line == step_source_->line ? std::optional(box.step) : std::nullopt;
				}
			}
		}
	}
	flow_->ShowFlow(rows_);
	showStarts();
	if (step) {
		flow_->SelectStep(step);
		showStep(*step);
	}
}

void QuestWindow::showStep(uint32_t step) {
	const QuestBook& book = *loader_.book();
	step_ = step;
	step_source_ = SourceOf(book, step);
	const Quest* quest = selectedQuest();
	const QuestWalks* walks = quest ? loader_.walksOf(static_cast<size_t>(quest - book.quests.data())) : nullptr;
	const Step& one = book.steps[step];
	const bool has_door_choice = names_ && std::holds_alternative<ChestRef>(one.from) && !one.places.empty() && !book.places.doors.empty();
	StepText text = DescribeStep(book, quest ? *quest : Quest(), walks ? *walks : QuestWalks(), step, itemNameAndId);
	if (std::string log = playedLogText(); !log.empty()) {
		text.lines.push_back(std::move(log));
	}
	details_->ShowStep(text, one.places.size(), DestinationsOf(book, step), has_door_choice);
	if (!play_) {
		details_->HidePlay();
		return;
	}
	std::vector<const rme::quest::Move*> moves;
	for (const size_t index : movesOf(step)) {
		moves.push_back(&play_->possible()[index]);
	}
	details_->ShowPlay(ResultChoices(moves, itemName), moves.empty() ? MissingText(play_->missingFor(step), itemName) : "");
}

std::string QuestWindow::playedLogText() const {
	const Quest* quest = play_ ? selectedQuest() : nullptr;
	if (!quest || !quest->file) {
		return {};
	}
	const auto log = PlayedLogOf(loader_.book()->quest_files.quests[*quest->file], NumbersNow(play_->state(), play_->given()));
	std::string text;
	for (const std::string& line : log ? LogLines(*log) : std::vector<std::string>()) {
		text += (text.empty() ? "" : "\n") + line;
	}
	return text;
}

void QuestWindow::showNoStep() {
	step_.reset();
	details_->HidePlay();
	if (const auto log = selectedLog()) {
		const StepText text = DescribeScriptLog(*loader_.book(), *log);
		step_source_ = text.source;
		details_->ShowStep(text, 0, {}, false);
		return;
	}
	if (!play_) {
		details_->ShowNothing(std::string(HINT));
		return;
	}
	std::string text = "Click a box that is possible, and do the step.\n\n";
	const std::vector<std::string> lines = StateLines(play_->state(), play_->given(), itemName);
	text += lines.empty() ? "The player has done nothing yet." : "The player now:";
	for (const std::string& line : lines) {
		text += "\n" + line;
	}
	if (const std::string log = playedLogText(); !log.empty()) {
		text += "\n\n" + log;
	}
	details_->ShowNothing(text);
}

void QuestWindow::showStarts() {
	if (starts_.empty()) {
		play_bar_->ShowNothing();
		return;
	}
	std::vector<std::string> names;
	for (const Given& start : starts_) {
		const std::string given = GivenText(*loader_.book(), start, itemName);
		names.push_back(given.empty() ? "from the beginning" : given);
	}
	play_bar_->ShowReady(names);
}

void QuestWindow::play(size_t start) {
	const Quest* quest = selectedQuest();
	if (quest && start < starts_.size()) {
		play_ = std::make_unique<QuestPlay>(*loader_.book(), *quest, starts_[start]);
		showGame();
	}
}

void QuestWindow::showGame() {
	std::vector<FlowRow> rows = rows_;
	MarkFlow(rows, *play_);
	flow_->UpdateFlow(std::move(rows));
	play_bar_->ShowPlaying(PlayStatus(*play_), play_->movesMade() > 0);
	if (step_) {
		showStep(*step_);
	} else {
		showNoStep();
	}
	// The button that was pressed may be gone.
	flow_->SetFocus();
}

std::vector<size_t> QuestWindow::movesOf(uint32_t step) const {
	std::vector<size_t> moves;
	for (size_t i = 0; play_ && i < play_->possible().size(); ++i) {
		if (play_->possible()[i].step == step) {
			moves.push_back(i);
		}
	}
	return moves;
}

void QuestWindow::makeMove(size_t result) {
	const std::vector<size_t> moves = step_ ? movesOf(*step_) : std::vector<size_t>();
	if (result < moves.size()) {
		play_->make(moves[result]);
		showGame();
	}
}

void QuestWindow::activate(uint32_t step) {
	if (!play_) {
		details_->Jump();
		return;
	}
	const size_t results = movesOf(step).size();
	if (results == 1) {
		makeMove(0);
	} else if (results > 1) {
		details_->FocusResults();
	}
}

void QuestWindow::undo() {
	if (play_ && play_->undo()) {
		showGame();
	}
}

void QuestWindow::stopPlaying() {
	play_.reset();
	flow_->UpdateFlow(rows_);
	showStarts();
	if (step_) {
		showStep(*step_);
	} else {
		showNoStep();
	}
	flow_->SetFocus();
}

void QuestWindow::jumpTo(const Position& position, wxWindow* from) {
	if (!editor_) {
		return;
	}
	static_cast<MapWindow*>(GetParent())->ShowPlace(position);
	if (g_settings.getBoolean(Config::QUESTS_HIDE_FOR_MAP)) {
		// The second half of a double click must still find the window. On the map it would draw.
		constexpr int USUAL_DOUBLE_CLICK = 500;
		const int double_click = wxSystemSettings::GetMetric(wxSYS_DCLICK_MSEC, this);
		jumped_from_ = from;
		aside_timer_.StartOnce(double_click > 0 ? double_click : USUAL_DOUBLE_CLICK);
	}
}

void QuestWindow::stepAside() {
	auto* view = static_cast<MapWindow*>(GetParent());
	// Nobody would see the way back above a map that is not shown.
	if (!editor_ || !aside_.empty() || !view->IsShownOnScreen()) {
		return;
	}
	std::vector<wxWindow*> windows{this};
	for (wxWindow* window : std::initializer_list<wxWindow*>{findings_, edit_}) {
		if (window && window->IsShown()) {
			windows.push_back(window);
		}
	}
	// Shown last, it is above the other one.
	std::stable_partition(windows.begin() + 1, windows.end(), [&](const wxWindow* window) { return window != jumped_from_; });
	aside_.assign(windows.begin(), windows.end());
	focus_ = FindFocus();
	for (wxWindow* window : windows) {
		window->Hide();
	}
	view->ShowQuestReturnBar(true);
	view->GetCanvas()->SetFocus();
}

bool QuestWindow::ComeBack() {
	aside_timer_.Stop();
	if (aside_.empty()) {
		return false;
	}
	const auto windows = std::exchange(aside_, {});
	auto* view = static_cast<MapWindow*>(GetParent());
	view->ShowQuestReturnBar(false);
	if (!view->IsShownOnScreen()) {
		// This window comes with its tab. The edit window may have to ask about its changes now.
		if (edit_) {
			edit_->Show();
		}
		return true;
	}
	for (const auto& window : windows) {
		if (window) {
			window->Show();
		}
	}
	if (windows.back()) {
		windows.back()->Raise();
	}
	if (focus_) {
		focus_->SetFocus();
	}
	return true;
}

void QuestWindow::openFile(const StepSource& source) {
	const wxString path = wxstr(FileSystem::PathToUtf8(source.path));
	if (!wxLaunchDefaultApplication(path)) {
		DialogUtil::PopupDialog(this, "Open file", "No program could open this file:\n" + path, wxOK | wxICON_WARNING);
	}
}

void QuestWindow::correct(const std::function<void(QuestNames&)>& change) {
	if (!names_) {
		return;
	}
	const QuestNames before = *names_;
	change(*names_);
	SaveResult result = names_->save();
	if (result == SaveResult::ChangedByOthers) {
		const std::vector<std::string> choices{"Read the file again, without this change", "Overwrite the file"};
		const auto choice
			= DialogUtil::ChoiceDialog(this, "Names of quests", "Another program has changed quests.json since it was read.", choices, 0);
		if (choice == 1) {
			result = names_->save(true);
		} else if (!loadNames()) {
			result = SaveResult::Saved;
		}
	}
	if (result == SaveResult::Failed) {
		names_ = before;
		DialogUtil::PopupDialog(
			this,
			"Names of quests",
			wxstr(
				std::format(
					"This file cannot be written, so nothing was changed:\n{}",
					FileSystem::PathToUtf8(root_ / "editor" / "quests.json")
				)
			),
			wxOK | wxICON_ERROR
		);
		return;
	}
	forgetBook();
	loader_.rebuild(corrections());
}

void QuestWindow::showQuestMenu(const wxPoint& at, bool on_quest) {
	if (!listed_) {
		return;
	}
	wxMenu menu;
	const auto add = [&](const wxString& label, bool enabled, const std::function<void()>& action) {
		wxMenuItem* item = menu.Append(wxID_ANY, label);
		item->Enable(enabled);
		menu.Bind(wxEVT_MENU, [action](wxCommandEvent&) { action(); }, item->GetId());
	};
	if (const Quest* quest = on_quest ? selectedQuest() : nullptr) {
		addQuestEntries(*quest, add);
		menu.AppendSeparator();
	}
	add("New quest...", true, [this] { startEditing([this] { newQuest(); }); });
	add("Edit another file...", !loader_.files().quests.empty(), [this] { editAnotherFile(); });
	list_->PopupMenu(&menu, at);
}

void QuestWindow::addQuestEntries(const Quest& quest, const AddEntry& add) {
	const std::vector<uint32_t> numbers = quest.numbers;
	const bool hidden = quest.hidden;
	// The file says what the quest is called and what belongs to it.
	const bool open = names_ && !quest.file;
	add("Edit...", quest.file.has_value(), [this] { editQuest(false); });
	add("Rename...\tF2", open || quest.file, [this] { renameQuest(); });
	add("Join with...", open && std::ranges::count_if(loader_.book()->quests, [](const Quest& one) { return !one.file; }) > 1, [this] {
		joinQuest();
	});
	add("Take numbers apart...", open && numbers.size() > 1, [this] { takeQuestApart(); });
	add(hidden ? "Show again" : "Hide", names_.has_value(), [this, numbers, hidden] {
		correct([&](QuestNames& names) { names.hideQuest(numbers, !hidden); });
	});
}

void QuestWindow::renameQuest() {
	const Quest* quest = selectedQuest();
	if (quest && quest->file) {
		editQuest(true);
		return;
	}
	if (!quest || !names_) {
		return;
	}
	const std::vector<uint32_t> numbers = quest->numbers;
	if (const auto name = askName(this, "Rename quest", quest->name)) {
		correct([&](QuestNames& names) { names.nameQuest(numbers, *name); });
	}
}

void QuestWindow::joinQuest() {
	const Quest* quest = selectedQuest();
	if (!quest) {
		return;
	}
	const uint32_t number = quest->numbers.front();
	std::vector<std::string> titles;
	std::vector<uint32_t> numbers;
	for (const Quest& other : loader_.book()->quests) {
		if (&other != quest && !other.file && (!other.hidden || show_hidden_->GetValue())) {
			titles.push_back(QuestTitle(other));
			numbers.push_back(other.numbers.front());
		}
	}
	const auto choice
		= DialogUtil::ChoiceDialog(this, "Join quests", wxstr(std::format("Make one quest of \"{}\" and:", QuestTitle(*quest))), titles, 0);
	if (choice) {
		correct([&](QuestNames& names) { names.joinQuests(number, numbers[*choice]); });
	}
}

void QuestWindow::takeQuestApart() {
	const Quest* quest = selectedQuest();
	if (!quest) {
		return;
	}
	const std::vector<uint32_t> numbers = quest->numbers;
	wxArrayString labels;
	for (const uint32_t number : numbers) {
		labels.Add(wxstr(describeNumber(*loader_.book(), *quest, number)));
	}
	wxMultiChoiceDialog dialog(this, "These numbers become a quest of their own:", "Take numbers apart", labels);
	if (dialog.ShowModal() != wxID_OK) {
		return;
	}
	std::vector<uint32_t> taken;
	for (const int index : dialog.GetSelections()) {
		taken.push_back(numbers[index]);
	}
	// All of them are the quest as it is.
	if (!taken.empty() && taken.size() < numbers.size()) {
		correct([&](QuestNames& names) { names.takeApart(numbers, taken); });
	}
}

void QuestWindow::showRowMenu(uint32_t index, const wxPoint& at) {
	const Quest* quest = selectedQuest();
	if (!quest) {
		return;
	}
	const QuestRow row = quest->rows[index];
	const bool open = !quest->file;
	wxMenu menu;
	const auto add = [&](const wxString& label, bool enabled, const std::function<void()>& action) {
		wxMenuItem* item = menu.Append(wxID_ANY, label);
		item->Enable(names_ && enabled);
		menu.Bind(wxEVT_MENU, [action](wxCommandEvent&) { action(); }, item->GetId());
	};
	add("Rename row...", open, [this, &row] {
		if (const auto name = askName(this, "Rename row", row.name)) {
			correct([&](QuestNames& names) { names.nameRow(row.numbers, *name); });
		}
	});
	add("Join with row...", open && quest->rows.size() > 1, [this, index] { joinRow(index); });
	add("Split row", open && row.numbers.size() > 1, [this, &row] { correct([&](QuestNames& names) { names.splitRow(row.numbers); }); });
	flow_->PopupMenu(&menu, at);
}

void QuestWindow::joinRow(uint32_t index) {
	const Quest* quest = selectedQuest();
	if (!quest) {
		return;
	}
	std::vector<std::string> titles;
	std::vector<std::vector<uint32_t>> others;
	for (size_t i = 0; i < quest->rows.size(); ++i) {
		if (i != index) {
			titles.push_back(RowTitle(quest->rows[i]));
			others.push_back(quest->rows[i].numbers);
		}
	}
	const std::vector<uint32_t> numbers = quest->rows[index].numbers;
	const auto choice = DialogUtil::ChoiceDialog(
		this,
		"Join rows",
		wxstr(std::format("Make one row of \"{}\" and:", RowTitle(quest->rows[index]))),
		titles,
		0
	);
	if (choice) {
		correct([&](QuestNames& names) { names.joinRows(numbers, others[*choice]); });
	}
}

void QuestWindow::chooseDoor() {
	const QuestBook* book = listed_ ? loader_.book() : nullptr;
	if (!book || !step_ || !names_) {
		return;
	}
	const Position chest = book->steps[*step_].places.front();
	const std::optional<StepDoor>& guard = book->steps[*step_].door;
	const std::vector<uint32_t> order = DoorsByDistance(book->places, chest);
	std::vector<std::string> labels{"No door"};
	size_t now = 0;
	for (const uint32_t index : order) {
		const QuestPlaces::Door& door = book->places.doors[index];
		if (guard && guard->on_map == index) {
			now = labels.size();
		}
		labels.push_back(std::format("{} = {}, at {}", door.number, door.value, PositionText(door.at)));
	}
	const auto choice
		= DialogUtil::ChoiceDialog(this, "Behind this door", "The chest is behind (the nearest door comes first):", labels, now);
	if (!choice || *choice == now) {
		return;
	}
	const std::optional<Position> door = *choice == 0 ? std::nullopt : std::optional(book->places.doors[order[*choice - 1]].at);
	correct([&](QuestNames& names) { names.linkDoor(map_name_, chest, door); });
}

bool QuestWindow::MayClose() {
	if (!edit_) {
		return true;
	}
	// It may ask, and then the user must see what about.
	ComeBack();
	return edit_->MayClose();
}

bool QuestWindow::closeEdit() {
	if (!MayClose()) {
		return false;
	}
	if (edit_) {
		edit_->Destroy();
		edit_ = nullptr;
	}
	return true;
}

void QuestWindow::startEditing(std::function<void()> open) {
	// It may come late, when the user has gone to the map already.
	ComeBack();
	if (!closeEdit()) {
		return;
	}
	if (listed_) {
		open();
	} else {
		// The last quest file was saved just now, and the new one must fit to it.
		open_when_read_ = std::move(open);
	}
}

void QuestWindow::editQuest(bool at_name) {
	if (const Quest* quest = selectedQuest(); quest && quest->file) {
		editFile(ServerFile(loader_.book()->quest_files.files[*quest->file]), at_name);
	}
}

void QuestWindow::editFile(const ServerFile& file, bool at_name) {
	if (edit_ && edit_->File() == file.path) {
		edit_->Raise();
		edit_->SetFocus();
		if (at_name) {
			edit_->EditName();
		}
		return;
	}
	startEditing([this, file, at_name] {
		auto opened = QuestFileStore::Open(file.path);
		if (!opened) {
			const wxString text = wxstr(std::format("{} cannot be edited here.\n\n{}", FileSystem::PathToUtf8(file.path), opened.error()));
			if (DialogUtil::ConfirmDialog("Edit quest", text, "Open file")) {
				openFile({.path = file.path, .name = file.relative, .line = 0});
			}
			return;
		}
		showEdit({
			.store = std::move(opened->store),
			.draft = QuestDraft(std::move(opened->quest), false),
			.file = file,
			.source = MakeDraftSource(root_, loader_.files(), *loader_.book(), ReadWholeFile),
			.changes_layout = opened->changes_layout,
		});
		if (at_name) {
			edit_->EditName();
		}
	});
}

void QuestWindow::editAnotherFile() {
	if (!listed_) {
		return;
	}
	const std::vector<ServerFile> files = loader_.files().quests;
	std::vector<std::string> labels;
	for (const ServerFile& file : files) {
		labels.push_back(file.layer == 0 ? file.relative : std::format("versions/{}/{}", file.layer, file.relative));
	}
	const auto choice = DialogUtil::ChoiceDialog(this, "Edit another file", "The quest files that this version reads:", labels, 0);
	if (choice) {
		editFile(files[*choice], false);
	}
}

void QuestWindow::newQuest() {
	const std::vector<uint32_t> layers = ExistingLayersOf(root_, loader_.files().version);
	if (layers.empty()) {
		DialogUtil::PopupDialog(this, "New quest", "The folder of the server is gone.", wxOK | wxICON_ERROR);
		return;
	}
	const DraftSource source = MakeDraftSource(root_, loader_.files(), *loader_.book(), ReadWholeFile);
	wxTextEntryDialog dialog(this, "Name of the quest. Its file gets a name like it:", "New quest");
	while (dialog.ShowModal() == wxID_OK) {
		const std::string name = wxString(dialog.GetValue()).Trim().Trim(false).utf8_string();
		uint32_t layer = layers.front();
		if (layers.size() > 1) {
			std::vector<std::string> labels;
			for (const uint32_t one : layers) {
				labels.push_back(layerText(one));
			}
			const auto choice = DialogUtil::ChoiceDialog(this, "New quest", "Which versions have this quest?", labels, labels.size() - 1);
			if (!choice) {
				return;
			}
			layer = layers[*choice];
		}
		const auto place = PlaceOfNewQuest(source, layer, name);
		if (!place) {
			DialogUtil::PopupDialog(this, "New quest", wxstr(place.error()), wxOK | wxICON_WARNING);
			continue;
		}
		const auto number = FreeNumber(source, {});
		if (!number) {
			DialogUtil::PopupDialog(this, "New quest", "There is no free quest number left.", wxOK | wxICON_WARNING);
			return;
		}
		showEdit({
			.store = QuestFileStore::New(place->path),
			.draft = QuestDraft(NewQuest(name, *number), true),
			.file = *place,
			.source = source,
			.changes_layout = false,
		});
		return;
	}
}

void QuestWindow::showEdit(QuestEditTask task) {
	auto* dialog = new QuestEditDialog(this, std::move(task));
	dialog->on_saved = [this](uint32_t number) { onQuestSaved(number); };
	dialog->on_ask_place
		= [this] { return editor_ ? std::optional(static_cast<MapWindow*>(GetParent())->GetScreenCenterPosition()) : std::nullopt; };
	dialog->on_look = [this](const Position& at) { return editor_ ? LookAtTile(editor_->map, at).items : std::vector<uint32_t>(); };
	dialog->on_jump = [this](const Position& at) { jumpTo(at, edit_); };
	edit_ = dialog;
	dialog->Show();
}

void QuestWindow::onQuestSaved(uint32_t number) {
	if (!editor_) {
		return;
	}
	const Quest* quest = selectedQuest();
	if (number != 0 && !(quest && std::ranges::contains(quest->numbers, number))) {
		selected_ = number;
		selected_log_.reset();
		// So that the quest is in the list.
		search_->ChangeValue("");
	}
	forgetBook();
	loader_.readAgain(corrections());
}

void QuestWindow::onVersionChosen() {
	if (closeEdit()) {
		read();
	} else {
		version_->SetSelection(version_read_);
	}
}

void QuestWindow::onClose(wxCloseEvent& event) {
	if (event.CanVeto() && !MayClose()) {
		event.Veto();
		return;
	}
	DetachEditor();
	static_cast<MapWindow*>(GetParent())->ForgetQuestDialog();
	Destroy();
}

void QuestWindow::onCharHook(wxKeyEvent& event) {
	if (event.GetKeyCode() == WXK_ESCAPE && play_) {
		stopPlaying();
	} else if (event.GetKeyCode() == WXK_ESCAPE) {
		Close();
	} else if (play_ && event.GetModifiers() == wxMOD_CONTROL && event.GetKeyCode() == 'Z') {
		undo();
	} else if (event.GetKeyCode() == WXK_F2) {
		renameQuest();
	} else {
		event.Skip();
	}
}
