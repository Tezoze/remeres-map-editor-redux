//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "ui/quests/quest_edit_dialog.h"

#include "ui/controls/section_box.h"
#include "ui/dialog_util.h"
#include "ui/quests/quest_field_editors.h"
#include "ui/quests/quest_numbers_panel.h"
#include "ui/theme.h"
#include "util/file_system.h"
#include "util/image_manager.h"

#include <wx/menu.h>

#include <algorithm>
#include <format>
#include <limits>
#include <string_view>
#include <variant>

using namespace rme::quest;
using rme::ui::controls::SectionBox;

namespace {

	using Kind = QuestNode::Kind;

	constexpr int CHECK_AFTER_MS = 300;

	class NodeData : public wxTreeItemData {
	public:
		explicit NodeData(const QuestNode& node) : node(node) {}
		const QuestNode node;
	};

	/// What the user can type in, from top to bottom. Each is a wxTextEntry.
	void collectTexts(wxWindow* window, std::vector<wxWindow*>& texts) {
		for (wxWindow* child : window->GetChildren()) {
			if (dynamic_cast<wxTextEntry*>(child)) {
				texts.push_back(child);
			} else {
				collectTexts(child, texts);
			}
		}
	}
	std::vector<wxWindow*> textsIn(wxWindow* window) {
		std::vector<wxWindow*> texts;
		collectTexts(window, texts);
		return texts;
	}

	std::string typingKey(const QuestNode& node, FieldId id, size_t text) {
		return std::format("{}/{}/{}/{}/{}", static_cast<int>(node.kind), node.index, node.answer, static_cast<int>(id), text);
	}

	/// The question that an answer belongs to.
	std::optional<std::string> questionBefore(const QuestFile& quest, const QuestNode& node) {
		return node.kind == Kind::Answer ? std::get<QuestTalk>(quest.steps[node.index].what).answers[node.answer].after : std::nullopt;
	}

	std::string_view versionName(uint32_t version) {
		const auto choices = VersionChoices();
		const auto choice = std::ranges::find(choices, version, &VersionChoice::version);
		return choice == choices.end() ? std::string_view("?") : choice->name;
	}

} // namespace

QuestEditDialog::QuestEditDialog(wxWindow* parent, QuestEditTask task) :
	wxDialog(parent, wxID_ANY, "Edit quest", wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
	task_(std::move(task)),
	check_timer_(this) {
	SetBackgroundColour(Theme::Get(Theme::Role::Surface));
	auto* sizer = new wxBoxSizer(wxVERTICAL);
	const wxSizerFlags flags = wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxTOP, FromDIP(8));

	auto* path = new wxStaticText(
		this,
		wxID_ANY,
		wxstr(FileSystem::PathToUtf8(task_.file.path)),
		wxDefaultPosition,
		wxDefaultSize,
		wxST_ELLIPSIZE_MIDDLE
	);
	path->SetForegroundColour(Theme::Get(Theme::Role::TextSubtle));
	sizer->Add(path, flags);
	if (task_.changes_layout) {
		auto* layout = new wxStaticText(
			this,
			wxID_ANY,
			"Saving gives this file the fixed layout of the editor, so it looks different even without a change. It means the same."
		);
		layout->SetForegroundColour(Theme::Get(Theme::Role::Warning));
		sizer->Add(layout, flags);
	}

	auto* middle = new wxBoxSizer(wxHORIZONTAL);
	middle->Add(makeTree(), wxSizerFlags().Expand().Border(wxRIGHT, FromDIP(8)));
	form_ = new wxScrolledWindow(this);
	form_->SetBackgroundColour(Theme::Get(Theme::Role::Surface));
	form_->SetScrollRate(0, FromDIP(10));
	form_->SetSizer(new wxBoxSizer(wxVERTICAL));
	middle->Add(form_, wxSizerFlags(1).Expand());
	sizer->Add(middle, wxSizerFlags(1).Expand().Border(wxLEFT | wxRIGHT | wxTOP, FromDIP(8)));

	message_list_ = new wxListBox(this, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(-1, 84)), 0, nullptr, wxLB_SINGLE | wxLB_HSCROLL);
	message_list_->SetBackgroundColour(Theme::Get(Theme::Role::Background));
	message_list_->SetForegroundColour(Theme::Get(Theme::Role::Text));
	message_list_->SetToolTip("Click a line to go to its place in the quest");
	message_list_->Bind(wxEVT_LISTBOX, [this](wxCommandEvent& event) {
		if (const auto index = static_cast<size_t>(event.GetSelection()); event.IsSelection() && index < messages_.size()) {
			goTo(messages_[index]);
			// Else a second click on the same line would do nothing.
			CallAfter([this] { message_list_->SetSelection(wxNOT_FOUND); });
		}
	});
	sizer->Add(message_list_, flags);

	auto* text = new wxStaticText(this, wxID_ANY, wxstr(notes()));
	text->SetForegroundColour(Theme::Get(Theme::Role::TextSubtle));
	sizer->Add(text, flags);
	sizer->Add(makeButtons(), wxSizerFlags().Expand().Border(wxALL, FromDIP(8)));
	SetSizer(sizer);

	SetMinSize(FromDIP(wxSize(860, 560)));
	SetSize(FromDIP(wxSize(1060, 760)));
	CenterOnParent();
	Bind(wxEVT_TIMER, [this](wxTimerEvent&) { check(); }, check_timer_.GetId());
	Bind(wxEVT_CHAR_HOOK, &QuestEditDialog::onCharHook, this);
	Bind(wxEVT_CLOSE_WINDOW, &QuestEditDialog::onClose, this);
	showAll();
}

wxSizer* QuestEditDialog::makeTree() {
	auto* sizer = new wxBoxSizer(wxVERTICAL);
	tree_ = new wxTreeCtrl(
		this,
		wxID_ANY,
		wxDefaultPosition,
		FromDIP(wxSize(300, -1)),
		wxTR_DEFAULT_STYLE | wxTR_SINGLE | wxTR_FULL_ROW_HIGHLIGHT | wxTR_NO_LINES
	);
	tree_->SetBackgroundColour(Theme::Get(Theme::Role::Background));
	tree_->SetForegroundColour(Theme::Get(Theme::Role::Text));
	tree_->Bind(wxEVT_TREE_SEL_CHANGED, &QuestEditDialog::onNodeSelected, this);
	tree_->Bind(wxEVT_TREE_ITEM_MENU, &QuestEditDialog::showTreeMenu, this);
	sizer->Add(tree_, wxSizerFlags(1).Expand().Border(wxBOTTOM, FromDIP(6)));

	auto* buttons = new wxBoxSizer(wxHORIZONTAL);
	const auto add
		= [&](const wxString& label, std::string_view icon, const wxString& tooltip, const std::function<void(wxWindow*)>& action) {
			  auto* button = new wxButton(this, wxID_ANY, label, wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
			  button->SetBitmap(IMAGE_MANAGER.GetBitmapBundle(icon));
			  button->SetToolTip(tooltip);
			  button->Bind(wxEVT_BUTTON, [action, button](wxCommandEvent&) { action(button); });
			  buttons->Add(button, wxSizerFlags().Border(wxRIGHT, FromDIP(4)));
			  return button;
		  };
	add("Add...", ICON_PLUS, "Adds a step, an answer or a mission", [this](wxWindow* button) { showAddMenu(button); });
	up_ = add("", ICON_ARROW_UP, "Move up", [this](wxWindow*) { movePart(-1); });
	down_ = add("", ICON_ARROW_DOWN, "Move down", [this](wxWindow*) { movePart(1); });
	remove_ = add("", ICON_TRASH, "Remove", [this](wxWindow*) { removePart(); });
	sizer->Add(buttons);
	return sizer;
}

wxSizer* QuestEditDialog::makeButtons() {
	auto* sizer = new wxBoxSizer(wxHORIZONTAL);
	const auto add = [&](const wxString& label, std::string_view icon, const wxString& tooltip, const std::function<void()>& action) {
		auto* button = new wxButton(this, wxID_ANY, label);
		if (!icon.empty()) {
			button->SetBitmap(IMAGE_MANAGER.GetBitmapBundle(icon));
		}
		button->SetToolTip(tooltip);
		button->Bind(wxEVT_BUTTON, [action](wxCommandEvent&) { action(); });
		sizer->Add(button, wxSizerFlags().CentreVertical().Border(wxRIGHT, FromDIP(6)));
		return button;
	};
	undo_ = add("Undo", ICON_UNDO, "Ctrl+Z", [this] { undo(); });
	redo_ = add("Redo", ICON_REDO, "Ctrl+Y", [this] { redo(); });
	status_ = new wxStaticText(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE);
	status_->SetForegroundColour(Theme::Get(Theme::Role::Text));
	sizer->Add(status_, wxSizerFlags(1).CentreVertical().Border(wxLEFT | wxRIGHT, FromDIP(6)));
	save_ = add("Save", ICON_FLOPPY_DISK, "Ctrl+S", [this] { save(); });
	add("Close", {}, "", [this] { Close(); });
	return sizer;
}

std::string QuestEditDialog::notes() const {
	std::string text;
	const std::vector<uint32_t> others = OtherVersionsOf(task_.source.root, task_.file, task_.source.files.version);
	for (size_t i = 0; i < others.size(); ++i) {
		text += (i == 0 ? "" : i + 1 == others.size() ? " and " : ", ") + std::string(versionName(others[i]));
	}
	if (!text.empty()) {
		text = std::format(
			"This file also counts for {}. It is not checked for {}.\n",
			text,
			others.size() == 1 ? "that version" : "those versions"
		);
	}
	return text + "The server checks more when it reads the file: the kinds of items, and whether two quests answer the same words.";
}

void QuestEditDialog::fillTree() {
	filling_ = true;
	const QuestFile& quest = task_.draft.quest();
	tree_->Freeze();
	tree_->DeleteAllItems();
	items_.clear();
	const auto add = [&](const wxTreeItemId& parent, const QuestNode& node) {
		const wxString title = wxstr(NodeTitle(quest, node, task_.source.lists.items));
		auto* data = new NodeData(node);
		return items_[node] = parent.IsOk() ? tree_->AppendItem(parent, title, -1, -1, data) : tree_->AddRoot(title, -1, -1, data);
	};
	const wxTreeItemId root = add({}, {});
	add(root, {.kind = Kind::Numbers});
	for (uint32_t step = 0; step < quest.steps.size(); ++step) {
		const wxTreeItemId item = add(root, {.kind = Kind::Step, .index = step});
		const uint32_t answers = CountBeside(quest, {.kind = Kind::Answer, .index = step});
		for (uint32_t answer = 0; answer < answers; ++answer) {
			add(item, {.kind = Kind::Answer, .index = step, .answer = answer});
		}
	}
	if (quest.log) {
		const wxTreeItemId item = add(root, {.kind = Kind::Log});
		for (uint32_t mission = 0; mission < quest.log->missions.size(); ++mission) {
			add(item, {.kind = Kind::Mission, .index = mission});
		}
	}
	tree_->ExpandAll();
	tree_->SelectItem(items_.at(node_));
	tree_->Thaw();
	tree_->EnsureVisible(items_.at(node_));
	filling_ = false;
}

void QuestEditDialog::showTitles() {
	for (const auto& [node, item] : items_) {
		if (const wxString title = wxstr(NodeTitle(task_.draft.quest(), node, task_.source.lists.items));
			tree_->GetItemText(item) != title) {
			tree_->SetItemText(item, title);
		}
	}
}

FieldContext QuestEditDialog::context() {
	const QuestFile& quest = task_.draft.quest();
	FieldContext context;
	context.numbers = quest.numbers;
	context.numbers.insert(context.numbers.end(), quest.uses.begin(), quest.uses.end());
	for (const NpcScript& npc : task_.source.npcs.npcs) {
		if (!std::ranges::contains(context.npcs, npc.name)) {
			context.npcs.push_back(npc.name);
		}
	}
	std::ranges::sort(context.npcs);
	if (node_.kind == Kind::Answer) {
		context.questions = QuestionsOf(quest, node_.index);
	}
	context.ask_place = on_ask_place;
	context.jump = on_jump;
	context.can_wear = [this](uint32_t item) { return CanBeWorn(item, task_.source.lists.items); };
	context.taken_numbers = [this](FieldId id) { return NumbersTaken(task_.draft.quest(), node_, id); };
	context.outfits = &task_.source.lists.outfits;
	context.look = [this]() -> std::vector<uint32_t> {
		const QuestFile& now = task_.draft.quest();
		const auto* place = node_.kind == Kind::Step ? std::get_if<PlaceStep>(&now.steps[node_.index].what) : nullptr;
		return place && on_look ? on_look(place->at) : std::vector<uint32_t>();
	};
	return context;
}

void QuestEditDialog::showForm(std::optional<FieldId> added) {
	const bool had_focus = form_->IsDescendant(wxWindow::FindFocus());
	const std::optional<Cursor> wanted = added ? Cursor{*added, std::numeric_limits<size_t>::max()} : cursor();
	filling_ = true;
	form_->Freeze();
	editors_.clear();
	numbers_ = nullptr;
	form_->GetSizer()->Clear(true);
	if (node_.kind == Kind::Numbers) {
		showNumbers();
	}
	const FieldContext choices = context();
	for (const FormGroup& group : FormOf(task_.draft.quest(), node_)) {
		SectionBox box(form_, wxstr(group.title), 100);
		for (const FormField& field : group.fields) {
			auto* editor
				= new QuestFieldEditor(box.Host(), field, choices, [this, id = field.id](const FieldValue& value, FieldChange change) {
					  onFieldChanged(id, value, change);
				  });
			editors_.emplace_back(field.id, editor);
			box.AddFormRow(wxstr(field.label), editor, true, wxstr(field.hint));
		}
		form_->GetSizer()->Add(box.Sizer(), wxSizerFlags().Expand().Border(wxBOTTOM | wxRIGHT, FromDIP(12)));
	}
	markFields();
	form_->Layout();
	form_->FitInside();
	form_->Thaw();
	if (had_focus) {
		setCursor(wanted);
	}
	filling_ = false;
}

void QuestEditDialog::showNumbers() {
	SectionBox box(form_, "Quest numbers");
	numbers_ = new QuestNumbersPanel(
		box.Host(),
		task_.draft.quest(),
		[this] { return FreeNumber(task_.source, task_.draft.quest()); },
		[this](const QuestNumbersPanel::Edit& edit) { return onNumbersEdited(edit); }
	);
	box.AddFullRow(numbers_);
	form_->GetSizer()->Add(box.Sizer(), wxSizerFlags().Expand().Border(wxRIGHT, FromDIP(12)));
}

void QuestEditDialog::redrawForm(std::optional<FieldId> added) {
	if (std::exchange(redraw_waits_, true)) {
		return;
	}
	CallAfter([this, added] {
		redraw_waits_ = false;
		int x = 0;
		int y = 0;
		form_->GetViewStart(&x, &y);
		showForm(added);
		form_->Scroll(x, y);
	});
}

std::optional<QuestEditDialog::Cursor> QuestEditDialog::cursor() const {
	if (numbers_) {
		const wxWindowList& controls = numbers_->GetChildren();
		const auto control = std::find(controls.begin(), controls.end(), wxWindow::FindFocus());
		return control == controls.end()
			? std::nullopt
			: std::optional(Cursor{std::nullopt, static_cast<size_t>(std::distance(controls.begin(), control))});
	}
	for (const auto& [id, editor] : editors_) {
		const std::vector<wxWindow*> texts = textsIn(editor);
		if (const auto text = std::ranges::find(texts, wxWindow::FindFocus()); text != texts.end()) {
			return Cursor{id, static_cast<size_t>(text - texts.begin())};
		}
	}
	return std::nullopt;
}

void QuestEditDialog::setCursor(const std::optional<Cursor>& cursor) {
	if (numbers_ && cursor && !cursor->field && cursor->index < numbers_->GetChildren().size()) {
		wxWindow* control = *std::next(numbers_->GetChildren().begin(), static_cast<ptrdiff_t>(cursor->index));
		if (control->AcceptsFocus()) {
			control->SetFocus();
			if (auto* text = dynamic_cast<wxTextEntry*>(control)) {
				text->SelectAll();
			}
			return;
		}
	}
	for (const auto& [id, editor] : editors_) {
		const std::vector<wxWindow*> texts = textsIn(editor);
		if (cursor && cursor->field == id && !texts.empty()) {
			wxWindow* text = texts[std::min(cursor->index, texts.size() - 1)];
			text->SetFocus();
			dynamic_cast<wxTextEntry&>(*text).SetInsertionPointEnd();
			return;
		}
	}
	// Without any focus the window would get no keys.
	tree_->SetFocus();
}

void QuestEditDialog::showButtons() {
	const uint32_t beside = CountBeside(task_.draft.quest(), node_);
	const uint32_t at = node_.kind == Kind::Answer ? node_.answer : node_.index;
	up_->Enable(beside > 0 && at > 0);
	down_->Enable(at + 1 < beside);
	remove_->Enable(beside > 0 || node_.kind == Kind::Log);
	undo_->Enable(task_.draft.canUndo());
	redo_->Enable(task_.draft.canRedo());
	const std::string hint = SaveHint(messages_);
	save_->Enable(hint.empty());
	status_->SetForegroundColour(Theme::Get(hint.empty() ? Theme::Role::Text : Theme::Role::Warning));
	status_->SetLabelText(wxstr(hint.empty() ? saved_note_ : hint));
	SetTitle(wxstr(std::format("Edit quest: {}{}", task_.file.relative, task_.draft.isSaved() ? "" : " *")));
}

void QuestEditDialog::showAll() {
	node_ = NearestNode(task_.draft.quest(), node_);
	fillTree();
	showForm();
	check();
}

void QuestEditDialog::selectNode(const QuestNode& node) {
	tree_->SelectItem(items_.at(NearestNode(task_.draft.quest(), node)));
}

void QuestEditDialog::EditName() {
	selectNode({});
	if (const std::vector<wxWindow*> texts = textsIn(form_); !texts.empty()) {
		texts.front()->SetFocus();
		dynamic_cast<wxTextEntry&>(*texts.front()).SelectAll();
	}
}

void QuestEditDialog::onNodeSelected(wxTreeEvent& event) {
	const auto* data = event.GetItem().IsOk() ? static_cast<const NodeData*>(tree_->GetItemData(event.GetItem())) : nullptr;
	if (filling_ || !data || data->node == node_) {
		return;
	}
	const QuestNode chosen = data->node;
	if (!commit()) {
		// The page says what is wrong. What was typed there is gone.
		CallAfter([this] { selectNode(node_); });
		return;
	}
	node_ = chosen;
	task_.draft.endTyping();
	showForm();
	showButtons();
}

void QuestEditDialog::onFieldChanged(FieldId id, const FieldValue& value, FieldChange change) {
	if (filling_) {
		return;
	}
	const bool is_typing = change == FieldChange::Typing;
	const std::optional<Cursor> at = cursor();
	const std::optional<std::string> question = questionBefore(task_.draft.quest(), node_);
	task_.draft.change(
		WithField(task_.draft.quest(), node_, id, value),
		is_typing ? typingKey(node_, id, at ? at->index : 0) : std::string()
	);
	showTitles();
	saved_note_.clear();
	showButtons();
	if (is_typing) {
		check_timer_.StartOnce(CHECK_AFTER_MS);
		return;
	}
	check();
	// A new name for a question can change the field that shows it too. Without need the form stays, for the click that ended the typing.
	const bool renamed = IsTakenWhenFinished(id) && questionBefore(task_.draft.quest(), node_) != question;
	if (change != FieldChange::Done || renamed) {
		redrawForm(change == FieldChange::Added ? std::optional(id) : std::nullopt);
	}
}

std::optional<std::string> QuestEditDialog::onNumbersEdited(const std::function<Edited(QuestFile)>& edit) {
	if (filling_) {
		return std::nullopt;
	}
	Edited quest = edit(task_.draft.quest());
	if (!quest) {
		return quest.error();
	}
	task_.draft.change(std::move(*quest));
	saved_note_.clear();
	check();
	redrawForm();
	return std::nullopt;
}

bool QuestEditDialog::commit() {
	// This may ask for a new form, but the form is never made at once.
	for (const auto& [id, editor] : editors_) {
		editor->Commit();
	}
	return !numbers_ || numbers_->Commit();
}

void QuestEditDialog::changeParts(QuestFile quest, const QuestNode& node) {
	task_.draft.change(std::move(quest));
	saved_note_.clear();
	node_ = node;
	showAll();
}

void QuestEditDialog::addPart(const std::function<std::pair<QuestFile, QuestNode>()>& make) {
	if (commit()) {
		auto [quest, node] = make();
		changeParts(std::move(quest), node);
		form_->SetFocus();
	}
}

void QuestEditDialog::fillAddMenu(wxMenu& menu) {
	const auto add = [this](wxMenu& to, const wxString& label, bool enabled, std::function<std::pair<QuestFile, QuestNode>()> make) {
		wxMenuItem* item = to.Append(wxID_ANY, label);
		item->Enable(enabled);
		to.Bind(wxEVT_MENU, [this, make = std::move(make)](wxCommandEvent&) { addPart(make); }, item->GetId());
	};
	const QuestFile& quest = task_.draft.quest();
	const bool in_step = node_.kind == Kind::Step || node_.kind == Kind::Answer;

	auto* steps = new wxMenu();
	static constexpr std::pair<const char*, StepKind> STEPS[] = {
		{"Talk to an NPC", StepKind::Talk},
		{"Use a thing", StepKind::Use},
		{"Open a chest", StepKind::Chest},
		{"Go through a door", StepKind::Door},
		{"Step on a tile", StepKind::Walk},
		{"A script does it", StepKind::Script},
	};
	// Behind the step that is selected.
	const uint32_t at = in_step ? node_.index + 1 : static_cast<uint32_t>(quest.steps.size());
	for (const auto& [label, kind] : STEPS) {
		add(*steps, label, true, [this, at, kind] {
			return std::pair(WithStep(task_.draft.quest(), at, kind), QuestNode{.kind = Kind::Step, .index = at});
		});
	}
	menu.AppendSubMenu(steps, "Add step");

	const bool is_talk = in_step && std::holds_alternative<QuestTalk>(quest.steps[node_.index].what);
	const QuestNode answer{
		.kind = Kind::Answer,
		.index = node_.index,
		.answer = node_.kind == Kind::Answer ? node_.answer + 1 : CountBeside(quest, {.kind = Kind::Answer, .index = node_.index}),
	};
	add(menu, "Add answer", is_talk, [this, answer] {
		return std::pair(WithAnswer(task_.draft.quest(), answer.index, answer.answer), answer);
	});

	const uint32_t missions = CountBeside(quest, {.kind = Kind::Mission});
	const QuestNode mission{.kind = Kind::Mission, .index = node_.kind == Kind::Mission ? node_.index + 1 : missions};
	add(menu, "Add mission", quest.log.has_value(), [this, mission] {
		return std::pair(WithMission(task_.draft.quest(), mission.index), mission);
	});
	add(menu, "Add quest log", !quest.log, [this] { return std::pair(WithLog(task_.draft.quest()), QuestNode{.kind = Kind::Log}); });
}

void QuestEditDialog::showAddMenu(wxWindow* where) {
	wxMenu menu;
	fillAddMenu(menu);
	where->PopupMenu(&menu, 0, where->GetSize().y);
}

void QuestEditDialog::showTreeMenu(wxTreeEvent& event) {
	if (event.GetItem().IsOk()) {
		tree_->SelectItem(event.GetItem());
	}
	wxMenu menu;
	fillAddMenu(menu);
	menu.AppendSeparator();
	const auto add = [&](const wxString& label, const wxButton* like, const std::function<void()>& action) {
		wxMenuItem* item = menu.Append(wxID_ANY, label);
		item->Enable(like->IsEnabled());
		menu.Bind(wxEVT_MENU, [action](wxCommandEvent&) { action(); }, item->GetId());
	};
	add("Move up", up_, [this] { movePart(-1); });
	add("Move down", down_, [this] { movePart(1); });
	menu.AppendSeparator();
	add("Remove", remove_, [this] { removePart(); });
	tree_->PopupMenu(&menu);
}

void QuestEditDialog::removePart() {
	if (commit()) {
		changeParts(Without(task_.draft.quest(), node_), node_);
	}
}

void QuestEditDialog::movePart(int by) {
	if (commit()) {
		const QuestNode to = PlaceAfterMove(task_.draft.quest(), node_, by);
		changeParts(Moved(task_.draft.quest(), node_, by), to);
	}
}

void QuestEditDialog::undo() {
	if (commit() && task_.draft.undo()) {
		saved_note_.clear();
		showAll();
	}
}

void QuestEditDialog::redo() {
	if (commit() && task_.draft.redo()) {
		saved_note_.clear();
		showAll();
	}
}

void QuestEditDialog::check() {
	check_timer_.Stop();
	messages_ = CheckDraft(task_.source, task_.file, task_.draft.quest());
	// What stops the user from saving comes first.
	std::ranges::stable_partition(messages_, &DraftMessage::stops);
	showMessages();
	markFields();
	showButtons();
}

void QuestEditDialog::showMessages() {
	wxArrayString lines;
	for (const DraftMessage& message : messages_) {
		lines.Add(wxstr(LineOf(message)));
	}
	if (lines.empty()) {
		lines.Add("No mistakes found.");
	}
	message_list_->Set(lines);
}

void QuestEditDialog::markFields() {
	for (const auto& [id, editor] : editors_) {
		editor->SetWrong(std::ranges::any_of(messages_, [&](const DraftMessage& message) {
			return message.stops && message.at == node_ && message.field == id;
		}));
	}
}

void QuestEditDialog::goTo(const DraftMessage& message) {
	const QuestNode node = message.at;
	const std::optional<FieldId> field = message.field;
	const bool unfilled = message.unfilled;
	selectNode(node);
	if (field) {
		// When this event is over, or the control that was clicked would take the focus back.
		CallAfter([this, node, field, unfilled] {
			if (node_ == node) {
				showField(*field, unfilled);
			}
		});
	}
}

void QuestEditDialog::showField(FieldId field, bool at_empty_text) {
	const auto shown = std::ranges::find(editors_, field, &std::pair<FieldId, QuestFieldEditor*>::first);
	if (shown == editors_.end()) {
		return;
	}
	QuestFieldEditor* editor = shown->second;
	int unit = 0;
	form_->GetScrollPixelsPerUnit(nullptr, &unit);
	const int top = editor->GetScreenPosition().y - form_->GetScreenPosition().y;
	if (unit > 0 && (top < 0 || top + editor->GetSize().y > form_->GetClientSize().y)) {
		form_->Scroll(wxDefaultCoord, std::max(0, form_->GetViewStart().y + (top - FromDIP(20)) / unit));
	}
	const std::vector<wxWindow*> texts = textsIn(editor);
	if (texts.empty()) {
		return;
	}
	const auto empty = std::ranges::find_if(texts, [](wxWindow* text) { return dynamic_cast<wxTextEntry&>(*text).IsEmpty(); });
	setCursor(Cursor{field, at_empty_text && empty != texts.end() ? static_cast<size_t>(empty - texts.begin()) : 0});
}

bool QuestEditDialog::save() {
	if (!commit()) {
		return false;
	}
	check();
	if (const auto found = std::ranges::find_if(messages_, &DraftMessage::stops); found != messages_.end()) {
		// A copy, because the messages may be others when the dialog is closed.
		const DraftMessage wrong = *found;
		selectNode(wrong.at);
		DialogUtil::PopupDialog(
			this,
			"Save quest",
			wxstr(std::format("The server would leave this quest out, so it is not saved:\n\n{}", LineOf(wrong))),
			wxOK | wxICON_WARNING
		);
		goTo(wrong);
		return false;
	}
	const QuestFile& quest = task_.draft.quest();
	SaveResult result = task_.store.save(quest);
	if (result == SaveResult::ChangedByOthers) {
		const std::vector<std::string> choices{"Go on editing", "Overwrite the file"};
		const auto choice = DialogUtil::ChoiceDialog(
			this,
			"Save quest",
			"Another program has changed or made this file since it was opened.",
			choices,
			0
		);
		if (choice != 1) {
			return false;
		}
		result = task_.store.save(quest, true);
	}
	if (result != SaveResult::Saved) {
		DialogUtil::PopupDialog(
			this,
			"Save quest",
			wxstr(std::format("This file cannot be written, so nothing was changed:\n{}", FileSystem::PathToUtf8(task_.file.path))),
			wxOK | wxICON_ERROR
		);
		return false;
	}
	task_.draft.markSaved();
	MarkDraftSaved(task_.source, task_.file, quest);
	saved_note_ = "Saved. A server that runs reads it after \"/reload quests\".";
	showButtons();
	if (on_saved) {
		on_saved(quest.numbers.empty() ? 0 : quest.numbers.front().number);
	}
	return true;
}

bool QuestEditDialog::MayClose() {
	if (!commit()) {
		Raise();
		return false;
	}
	if (task_.draft.isSaved()) {
		return true;
	}
	Raise();
	wxMessageDialog dialog(
		this,
		wxstr(std::format("Save the changes to \"{}\"?", NodeTitle(task_.draft.quest(), {}, task_.source.lists.items))),
		"Edit quest",
		wxYES_NO | wxCANCEL | wxICON_QUESTION
	);
	dialog.SetYesNoCancelLabels("Save", "Discard", "Cancel");
	const int answer = dialog.ShowModal();
	return answer == wxID_NO || (answer == wxID_YES && save());
}

void QuestEditDialog::onCharHook(wxKeyEvent& event) {
	const int key = event.GetKeyCode();
	const int modifiers = event.GetModifiers();
	if (key == WXK_ESCAPE && modifiers == wxMOD_NONE) {
		Close();
	} else if (modifiers == wxMOD_CONTROL && key == 'Z') {
		// These make the form again, so the field that got the key must be done with it.
		runAfterKey([this] { undo(); });
	} else if ((modifiers == wxMOD_CONTROL && key == 'Y') || (modifiers == (wxMOD_CONTROL | wxMOD_SHIFT) && key == 'Z')) {
		runAfterKey([this] { redo(); });
	} else if (modifiers == wxMOD_CONTROL && key == 'S') {
		runAfterKey([this] { save(); });
	} else {
		event.Skip();
	}
}

void QuestEditDialog::runAfterKey(std::function<void()> action) {
	CallAfter([this, action = std::move(action)] {
		if (!key_runs_) {
			key_runs_ = true;
			action();
			key_runs_ = false;
		}
	});
}

void QuestEditDialog::onClose(wxCloseEvent& event) {
	if (event.CanVeto() && !MayClose()) {
		event.Veto();
		return;
	}
	Destroy();
}
