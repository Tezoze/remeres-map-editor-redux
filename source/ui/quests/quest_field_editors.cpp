//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "ui/quests/quest_field_editors.h"

#include "item_definitions/core/item_definition_store.h"
#include "ui/controls/choice_wheel_guard.h"
#include "ui/controls/section_box.h"
#include "ui/dialog_util.h"
#include "ui/find_item_window.h"
#include "ui/icons/ui_sprite_factory.h"
#include "ui/numbertextctrl.h"
#include "ui/position_paste.h"
#include "ui/theme.h"
#include "util/number_input.h"
#include "quest/log_text.h"
#include "quest/server_outfits.h"

#include <wx/dcclient.h>
#include <wx/menu.h>
#include <wx/valtext.h>
#include <wx/weakref.h>

#include <algorithm>
#include <cstring>
#include <format>
#include <limits>
#include <utility>

using namespace rme::quest;
using rme::ui::controls::DisableMouseWheelOnDropdown;
using rme::ui::controls::SectionBox;

namespace {

	constexpr int64_t LARGEST_VALUE = std::numeric_limits<int32_t>::max();
	constexpr size_t LONG_TEXT = 100;
	/// How thick the frame of a wrong field is, in DIP.
	constexpr int FRAME = 2;

	std::string itemLabel(uint32_t id) {
		if (id == 0) {
			return "Choose...";
		}
		const auto item = g_item_definitions.get(id);
		const std::string_view name = item ? item.name() : std::string_view();
		return name.empty() ? std::format("item {}", id) : std::format("{} ({})", name, id);
	}

	/// Not valid when the item has no picture.
	wxBitmap itemPicture(uint32_t id, int size) {
		const rme::ui::SpriteFrame& frame = rme::ui::UiSpriteFactory::Item(id, std::nullopt, 0);
		if (!frame || !frame.visible) {
			return {};
		}
		wxImage image(frame.width, frame.height, false);
		image.InitAlpha();
		const size_t pixels = static_cast<size_t>(frame.width) * frame.height;
		for (size_t i = 0; i < pixels; ++i) {
			std::memcpy(image.GetData() + i * 3, frame.rgba.get() + i * 4, 3);
			image.GetAlpha()[i] = frame.rgba[i * 4 + 3];
		}
		if (const int longest = std::max(frame.width, frame.height); longest != size) {
			image.Rescale(std::max(1, frame.width * size / longest), std::max(1, frame.height * size / longest));
		}
		return wxBitmap(image);
	}

	void dressInput(wxWindow* input) {
		input->SetBackgroundColour(Theme::Get(Theme::Role::Background));
		input->SetForegroundColour(Theme::Get(Theme::Role::Text));
	}

	/// Whole, not negative and not over `largest`.
	std::optional<int64_t> numberIn(const wxString& text, int64_t largest) {
		const int64_t number = ResolveNumberInput(text.utf8_string(), -1, std::numeric_limits<int64_t>::max(), -1);
		return number >= 0 && number <= largest ? std::optional(number) : std::nullopt;
	}

	template <typename T>
	std::optional<T> narrowed(std::optional<int64_t> number) {
		return number ? std::optional(static_cast<T>(*number)) : std::nullopt;
	}

	/// Everything about an item but its kind and count.
	class QuestItemDialog : public wxDialog {
	public:
		QuestItemDialog(wxWindow* parent, QuestItem item) :
			wxDialog(
				parent,
				wxID_ANY,
				wxstr(itemLabel(item.id)),
				wxDefaultPosition,
				wxDefaultSize,
				wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER
			),
			item_(std::move(item)) {
			SetBackgroundColour(Theme::Get(Theme::Role::Surface));
			auto* sizer = new wxBoxSizer(wxVERTICAL);
			page_ = new wxScrolledWindow(this);
			page_->SetBackgroundColour(Theme::Get(Theme::Role::Surface));
			page_->SetScrollRate(0, FromDIP(10));
			page_->SetSizer(new wxBoxSizer(wxVERTICAL));
			sizer->Add(page_, wxSizerFlags(1).Expand().Border(wxALL, FromDIP(8)));
			sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), wxSizerFlags().Expand().Border(wxBOTTOM | wxRIGHT, FromDIP(8)));
			SetSizer(sizer);
			fill();
			SetMinSize(FromDIP(wxSize(460, 300)));
			SetSize(FromDIP(wxSize(560, 400)));
			CenterOnParent();
			Bind(
				wxEVT_BUTTON,
				[this](wxCommandEvent& event) {
					commit();
					event.Skip();
				},
				wxID_OK
			);
		}

		[[nodiscard]] const QuestItem& Item() const {
			return item_;
		}

	private:
		QuestItem item_;
		wxScrolledWindow* page_ = nullptr;
		std::vector<QuestFieldEditor*> editors_;
		bool filling_ = false;

		void commit() {
			for (QuestFieldEditor* editor : editors_) {
				editor->Commit();
			}
		}

		void fill() {
			filling_ = true;
			editors_.clear();
			page_->GetSizer()->Clear(true);
			SectionBox box(page_, "About this item");
			const auto add = [&](const std::string& label, const wxString& hint, FieldValue value, int64_t largest, const auto& set) {
				const FormField field{.id = {}, .label = label, .hint = {}, .value = std::move(value), .largest = largest, .longest = 0};
				auto* editor = new QuestFieldEditor(box.Host(), field, {}, [this, set](const FieldValue& changed, FieldChange change) {
					if (filling_) {
						return;
					}
					set(changed);
					if (change == FieldChange::Redraw || change == FieldChange::Added) {
						CallAfter([this] {
							commit();
							fill();
						});
					}
				});
				editors_.push_back(editor);
				box.AddFormRow(wxstr(label), editor, true, hint);
			};
			const auto text_or_none = [](const FieldValue& value) {
				const auto& text = std::get<std::string>(value);
				return text.empty() ? std::nullopt : std::optional(text);
			};
			constexpr int64_t LARGEST_KEY = std::numeric_limits<uint32_t>::max();
			add("Key number",
				"Which doors this key opens",
				std::optional<int64_t>(item_.key),
				LARGEST_KEY,
				[this](const FieldValue& value) { item_.key = narrowed<uint32_t>(std::get<std::optional<int64_t>>(value)); });
			add("Charges", "", std::optional<int64_t>(item_.charges), LARGEST_VALUE, [this](const FieldValue& value) {
				item_.charges = narrowed<uint32_t>(std::get<std::optional<int64_t>>(value));
			});
			add("Fluid",
				"What is in it, such as water, or its number",
				item_.fluid.value_or(""),
				0,
				[this, text_or_none](const FieldValue& value) { item_.fluid = text_or_none(value); });
			add("Text", "What is written on it", item_.text.value_or(""), 0, [this, text_or_none](const FieldValue& value) {
				item_.text = text_or_none(value);
			});
			add("Inside", "Items that lie in it", item_.inside, 0, [this](const FieldValue& value) {
				item_.inside = std::get<std::vector<QuestItem>>(value);
			});
			page_->GetSizer()->Add(box.Sizer(), wxSizerFlags().Expand());
			page_->Layout();
			page_->FitInside();
			filling_ = false;
		}
	};

} // namespace

QuestFieldEditor::QuestFieldEditor(wxWindow* parent, const FormField& field, const FieldContext& context, OnChange on_change) :
	wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL | wxFULL_REPAINT_ON_RESIZE),
	id_(field.id),
	value_(field.value),
	context_(context),
	on_change_(std::move(on_change)) {
	SetBackgroundColour(parent->GetBackgroundColour());
	// The title of the section around it is bold.
	SetFont(Theme::GetFont(9, false));
	// The room for the frame is always there, so that nothing moves when it comes and goes.
	auto* sizer = new wxBoxSizer(wxVERTICAL);
	rows_ = new wxBoxSizer(wxVERTICAL);
	sizer->Add(rows_, wxSizerFlags(1).Expand().Border(wxALL, FromDIP(FRAME + 1)));
	SetSizer(sizer);
	Bind(wxEVT_PAINT, &QuestFieldEditor::onPaint, this);
	std::visit([&](const auto& value) { build(value, field); }, field.value);
}

void QuestFieldEditor::Commit() {
	for (const std::function<void()>& commit : commits_) {
		if (!outdated_) {
			commit();
		}
	}
}

void QuestFieldEditor::SetWrong(bool wrong) {
	if (wrong_ != wrong) {
		wrong_ = wrong;
		Refresh();
	}
}

void QuestFieldEditor::onPaint(wxPaintEvent&) {
	wxPaintDC dc(this);
	if (!wrong_) {
		return;
	}
	dc.SetPen(*wxTRANSPARENT_PEN);
	dc.SetBrush(wxBrush(Theme::Get(Theme::Role::Error)));
	const wxSize size = GetClientSize();
	const int line = FromDIP(FRAME);
	dc.DrawRectangle(0, 0, size.x, line);
	dc.DrawRectangle(0, size.y - line, size.x, line);
	dc.DrawRectangle(0, 0, line, size.y);
	dc.DrawRectangle(size.x - line, 0, line, size.y);
}

void QuestFieldEditor::tell(FieldChange change) {
	outdated_ = outdated_ || change == FieldChange::Redraw || change == FieldChange::Added;
	on_change_(value_, change);
}

void QuestFieldEditor::addCommit(wxWindow* control, std::function<void()> commit) {
	commits_.push_back(commit);
	control->Bind(wxEVT_KILL_FOCUS, [this, commit = std::move(commit)](wxFocusEvent& event) {
		if (!outdated_) {
			commit();
		}
		event.Skip();
	});
}

void QuestFieldEditor::build(const std::string& text, const FormField& field) {
	if (field.id != FieldId::Npc) {
		addText(addRow(), text, field.longest, IsTakenWhenFinished(field.id), [this](std::string typed) { value_ = std::move(typed); });
		return;
	}
	wxArrayString names;
	for (const std::string& npc : context_.npcs) {
		names.Add(wxstr(npc));
	}
	auto* npc = new wxComboBox(this, wxID_ANY, wxstr(text), wxDefaultPosition, wxDefaultSize, names);
	DisableMouseWheelOnDropdown(npc);
	const auto take = [this, npc](wxCommandEvent&) {
		value_ = npc->GetValue().utf8_string();
		tell(FieldChange::Typing);
	};
	npc->Bind(wxEVT_TEXT, take);
	npc->Bind(wxEVT_COMBOBOX, take);
	addRow()->Add(npc, wxSizerFlags(1));
}

void QuestFieldEditor::build(const std::vector<std::string>& texts, const FormField& field) {
	for (size_t i = 0; i < texts.size(); ++i) {
		wxBoxSizer* row = addRow();
		addText(row, texts[i], field.longest, false, [this, i](std::string typed) {
			std::get<std::vector<std::string>>(value_)[i] = std::move(typed);
		});
		addRemover(row, [this, i] {
			auto& all = std::get<std::vector<std::string>>(value_);
			all.erase(all.begin() + static_cast<ptrdiff_t>(i));
		});
	}
	addAdder(field.id == FieldId::Words ? "Add words" : "Add a text", true, [this] {
		std::get<std::vector<std::string>>(value_).emplace_back();
	});
}

void QuestFieldEditor::build(const std::optional<int64_t>& number, const FormField& field) {
	addNumber(addRow(), number, "", field.largest, false, [this](std::optional<int64_t> typed) { value_ = typed; });
}

void QuestFieldEditor::build(const bool& is_on, const FormField& field) {
	auto* box = new wxCheckBox(this, wxID_ANY, wxstr(field.hint.empty() ? field.label : field.hint));
	box->SetForegroundColour(Theme::Get(Theme::Role::Text));
	box->SetValue(is_on);
	box->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& event) {
		value_ = event.IsChecked();
		tell(FieldChange::Done);
	});
	addRow()->Add(box);
}

void QuestFieldEditor::build(const std::optional<Position>& at, const FormField&) {
	if (!at) {
		addAdder("Set a place", true, [this] { value_ = std::optional(newPlace()); });
		return;
	}
	wxBoxSizer* row = addRow();
	addPlace(row, *at, [this](const Position& place) { value_ = std::optional(place); });
	addRemover(row, [this] { value_ = std::optional<Position>(); });
}

void QuestFieldEditor::build(const NumberName& number, const FormField&) {
	addNumberName(addRow(), number.number, [this](uint32_t chosen) { value_ = NumberName{chosen}; });
}

void QuestFieldEditor::build(const ItemId& item, const FormField& field) {
	wxBoxSizer* row = addRow();
	const auto set = [this](uint32_t id) { value_ = ItemId{id}; };
	addItem(row, item.id.value_or(0), set);
	if (field.id == FieldId::Thing) {
		addButton(row, "What lies there...", "Choose one of the things on the tile of this step", [this, set] { chooseFromTile(set); });
	} else if (item.id) {
		addRemover(row, [this] { value_ = ItemId(); });
	}
}

void QuestFieldEditor::build(const Question& question, const FormField&) {
	std::vector<std::string> questions = context_.questions;
	if (question.name && !std::ranges::contains(questions, *question.name)) {
		questions.push_back(*question.name);
	}
	auto* choice = new wxChoice(this, wxID_ANY);
	DisableMouseWheelOnDropdown(choice);
	choice->Append("(no question)");
	choice->SetSelection(0);
	for (const std::string& one : questions) {
		const int index = choice->Append(wxstr(one));
		if (one == question.name) {
			choice->SetSelection(index);
		}
	}
	choice->Bind(wxEVT_CHOICE, [this, questions = std::move(questions)](wxCommandEvent& event) {
		const int index = event.GetSelection();
		value_ = Question{index > 0 ? std::optional(questions[static_cast<size_t>(index) - 1]) : std::nullopt};
		tell(FieldChange::Done);
	});
	addRow()->Add(choice, wxSizerFlags(1));
}

void QuestFieldEditor::build(const std::vector<QuestNeed>& needs, const FormField&) {
	const auto need = [this](size_t i) -> QuestNeed& { return std::get<std::vector<QuestNeed>>(value_)[i]; };
	for (size_t i = 0; i < needs.size(); ++i) {
		wxBoxSizer* row = addRow();
		addNumberName(row, needs[i].number, [need, i](uint32_t number) { need(i).number = number; });
		addLabel(row, "from");
		addNumber(row, needs[i].min, "0", LARGEST_VALUE, false, [need, i](std::optional<int64_t> min) { need(i).min = min.value_or(0); });
		addLabel(row, "to");
		const auto max = needs[i].max == LARGEST_VALUE ? std::nullopt : std::optional(needs[i].max);
		addNumber(row, max, "no end", LARGEST_VALUE, false, [need, i](std::optional<int64_t> typed) {
			need(i).max = typed.value_or(LARGEST_VALUE);
		});
		addRemover(row, [this, i] {
			auto& all = std::get<std::vector<QuestNeed>>(value_);
			all.erase(all.begin() + static_cast<ptrdiff_t>(i));
		});
	}
	addAdder("Add a number", needs.size() < context_.numbers.size(), [this] {
		auto& all = std::get<std::vector<QuestNeed>>(value_);
		const uint32_t number = FirstUnused(context_.numbers, all).value_or(context_.numbers.front().number);
		all.push_back({.number = number, .min = 1, .max = LARGEST_VALUE});
	});
}

void QuestFieldEditor::build(const std::vector<QuestNumberValue>& values, const FormField& field) {
	const auto entry = [this](size_t i) -> QuestNumberValue& { return std::get<std::vector<QuestNumberValue>>(value_)[i]; };
	// The log starts with at most one.
	const bool is_list = field.id != FieldId::Starts;
	if (!is_list) {
		addStartChoice(!values.empty());
	}
	// Counting by nothing is a mistake.
	const bool counts = field.id == FieldId::Adds;
	const int64_t when_empty = counts ? 1 : 0;
	for (size_t i = 0; i < values.size(); ++i) {
		wxBoxSizer* row = addRow();
		addNumberName(row, values[i].first, [entry, i](uint32_t number) { entry(i).first = number; });
		addLabel(row, counts ? "by" : is_list ? "to" : "from");
		const wxString hint = wxstr(std::format("{}", when_empty));
		addNumber(row, values[i].second, hint, LARGEST_VALUE, false, [entry, i, when_empty](std::optional<int64_t> typed) {
			entry(i).second = typed.value_or(when_empty);
		});
		if (is_list) {
			addRemover(row, [this, i] {
				auto& all = std::get<std::vector<QuestNumberValue>>(value_);
				all.erase(all.begin() + static_cast<ptrdiff_t>(i));
			});
		}
	}
	if (is_list) {
		const auto unused = [this] {
			const std::vector<uint32_t> taken = context_.taken_numbers ? context_.taken_numbers(id_) : std::vector<uint32_t>();
			return FirstUnused(context_.numbers, std::get<std::vector<QuestNumberValue>>(value_), taken);
		};
		addAdder("Add a number", unused().has_value(), [this, unused] {
			// The other field can have changed since.
			if (const auto number = unused()) {
				std::get<std::vector<QuestNumberValue>>(value_).emplace_back(*number, 1);
			}
		});
	}
}

void QuestFieldEditor::build(const std::vector<QuestItem>& items, const FormField&) {
	for (size_t i = 0; i < items.size(); ++i) {
		wxBoxSizer* row = addRow();
		addItemWithCount(row, [this, i]() -> QuestItem& { return std::get<std::vector<QuestItem>>(value_)[i]; });
		addRemover(row, [this, i] {
			auto& all = std::get<std::vector<QuestItem>>(value_);
			all.erase(all.begin() + static_cast<ptrdiff_t>(i));
		});
	}
	addItemAdder([this](uint32_t id) { std::get<std::vector<QuestItem>>(value_).emplace_back().id = id; });
}

void QuestFieldEditor::build(const std::vector<ItemId>& items, const FormField&) {
	for (size_t i = 0; i < items.size(); ++i) {
		wxBoxSizer* row = addRow();
		addItem(row, items[i].id.value_or(0), [this, i](uint32_t id) { std::get<std::vector<ItemId>>(value_)[i].id = id; });
		addRemover(row, [this, i] {
			auto& all = std::get<std::vector<ItemId>>(value_);
			all.erase(all.begin() + static_cast<ptrdiff_t>(i));
		});
	}
	addItemAdder([this](uint32_t id) { std::get<std::vector<ItemId>>(value_).push_back({id}); });
}

void QuestFieldEditor::build(const std::optional<QuestOutfit>& outfit, const FormField&) {
	if (!outfit) {
		addAdder("Add an outfit", true, [this] { value_ = std::optional(QuestOutfit()); });
		return;
	}
	wxBoxSizer* row = addRow();
	addLook(row, *outfit, 0);
	if (!outfit->looks.empty()) {
		addLabel(row, "and");
		addLook(row, *outfit, 1);
	}
	addRemover(row, [this] { value_ = std::optional<QuestOutfit>(); });
	if (outfit->addon || !context_.outfits || context_.outfits->has_addons) {
		addAddon(addRow(), outfit->addon);
	}
}

void QuestFieldEditor::build(const std::vector<QuestDrop>& drops, const FormField&) {
	const auto drop = [this](size_t i) -> QuestDrop& { return std::get<std::vector<QuestDrop>>(value_)[i]; };
	for (size_t i = 0; i < drops.size(); ++i) {
		wxBoxSizer* row = addRow();
		addItemWithCount(row, [drop, i]() -> QuestItem& { return drop(i).item; });
		addRemover(row, [this, i] {
			auto& all = std::get<std::vector<QuestDrop>>(value_);
			all.erase(all.begin() + static_cast<ptrdiff_t>(i));
		});
		addPlace(addRow(), drops[i].at, [drop, i](const Position& at) { drop(i).at = at; });
	}
	addItemAdder([this](uint32_t id) {
		QuestDrop& drop = std::get<std::vector<QuestDrop>>(value_).emplace_back();
		drop.item.id = id;
		drop.at = newPlace();
	});
}

void QuestFieldEditor::build(const std::map<int64_t, std::string>& texts, const FormField& field) {
	using Texts = std::map<int64_t, std::string>;
	for (const auto& [from, text] : texts) {
		wxBoxSizer* row = addRow();
		addLabel(row, "from");
		addNumber(row, from, "", LARGEST_VALUE, true, [this, from](std::optional<int64_t> typed) {
			auto& all = std::get<Texts>(value_);
			// Two texts for one value cannot be. The old value is shown again.
			if (typed && !all.contains(*typed)) {
				auto moved = all.extract(from);
				moved.key() = *typed;
				all.insert(std::move(moved));
			}
		});
		addText(
			row,
			text,
			field.longest,
			false,
			[this, from](std::string typed) { std::get<Texts>(value_)[from] = std::move(typed); },
			[](const std::string& typed) { return charactersOf(LongestLogText(typed)); }
		);
		addRemover(row, [this, from] { std::get<Texts>(value_).erase(from); });
	}
	addAdder("Add a text", texts.empty() || texts.rbegin()->first < LARGEST_VALUE, [this] {
		auto& all = std::get<Texts>(value_);
		all.emplace(all.empty() ? 1 : all.rbegin()->first + 1, "");
	});
}

size_t QuestFieldEditor::charactersOf(const std::string& text) {
	return CharacterCount(text).value_or(0);
}

wxBoxSizer* QuestFieldEditor::addRow() {
	auto* row = new wxBoxSizer(wxHORIZONTAL);
	rows_->Add(row, wxSizerFlags().Expand().Border(wxBOTTOM, FromDIP(3)));
	return row;
}

void QuestFieldEditor::addLabel(wxSizer* row, const wxString& label) {
	auto* text = new wxStaticText(this, wxID_ANY, label);
	text->SetForegroundColour(Theme::Get(Theme::Role::TextSubtle));
	row->Add(text, wxSizerFlags().CentreVertical().Border(wxLEFT | wxRIGHT, FromDIP(4)));
}

void QuestFieldEditor::addText(
	wxSizer* row,
	const std::string& text,
	size_t longest,
	bool when_finished,
	std::function<void(std::string)> set,
	const std::function<size_t(const std::string&)>& characters
) {
	const bool is_long = longest >= LONG_TEXT;
	auto* control = new wxTextCtrl(
		this,
		wxID_ANY,
		wxstr(text),
		wxDefaultPosition,
		is_long ? FromDIP(wxSize(-1, 58)) : wxDefaultSize,
		is_long ? wxTE_MULTILINE | wxTE_BESTWRAP : wxTE_PROCESS_ENTER
	);
	dressInput(control);
	row->Add(control, wxSizerFlags(1));

	std::function<void()> show_left = [] {};
	if (longest > 0) {
		auto* left = new wxStaticText(this, wxID_ANY, "", wxDefaultPosition, FromDIP(wxSize(34, -1)), wxALIGN_RIGHT | wxST_NO_AUTORESIZE);
		left->SetToolTip("Characters left");
		row->Add(left, wxSizerFlags().CentreVertical().Border(wxLEFT, FromDIP(4)));
		show_left = [control, left, longest, characters] {
			const auto count = static_cast<int64_t>(longest) - static_cast<int64_t>(characters(control->GetValue().utf8_string()));
			left->SetForegroundColour(Theme::Get(count < 0 ? Theme::Role::Error : Theme::Role::TextSubtle));
			left->SetLabel(wxstr(std::format("{}", count)));
			left->Refresh();
		};
		show_left();
	}

	if (when_finished) {
		const auto commit = [this, control, set = std::move(set)] {
			std::string typed = control->GetValue().utf8_string();
			if (typed != std::get<std::string>(value_)) {
				set(std::move(typed));
				tell(FieldChange::Done);
			}
		};
		addCommit(control, commit);
		control->Bind(wxEVT_TEXT_ENTER, [commit](wxCommandEvent&) { commit(); });
		return;
	}
	control->Bind(wxEVT_TEXT, [this, control, show_left, set = std::move(set)](wxCommandEvent&) {
		if (outdated_) {
			return;
		}
		set(control->GetValue().utf8_string());
		show_left();
		tell(FieldChange::Typing);
	});
}

void QuestFieldEditor::addNumber(
	wxSizer* row,
	std::optional<int64_t> number,
	const wxString& hint,
	int64_t largest,
	bool when_finished,
	std::function<void(std::optional<int64_t>)> set
) {
	const wxString shown = number ? wxstr(std::format("{}", *number)) : wxString();
	auto* control = new wxTextCtrl(
		this,
		wxID_ANY,
		shown,
		wxDefaultPosition,
		FromDIP(wxSize(90, -1)),
		wxTE_PROCESS_ENTER,
		wxTextValidator(wxFILTER_DIGITS)
	);
	control->SetHint(hint);
	dressInput(control);
	row->Add(control, wxSizerFlags().CentreVertical().Border(wxRIGHT, FromDIP(4)));

	if (when_finished) {
		const auto commit = [this, control, number, largest, set = std::move(set)] {
			const wxString text = control->GetValue();
			const auto typed
				= text.empty() ? std::nullopt : std::optional<int64_t>(ResolveNumberInput(text.utf8_string(), 0, largest, largest));
			if (typed != number) {
				set(typed);
				tell(FieldChange::Redraw);
			} else {
				control->ChangeValue(number ? wxstr(std::format("{}", *number)) : wxString());
			}
		};
		addCommit(control, commit);
		control->Bind(wxEVT_TEXT_ENTER, [this, commit](wxCommandEvent&) {
			if (!outdated_) {
				commit();
			}
		});
		return;
	}
	control->Bind(wxEVT_TEXT, [this, control, largest, set](wxCommandEvent&) {
		const wxString text = control->GetValue();
		const auto typed = numberIn(text, largest);
		if (!outdated_ && (typed || text.empty())) {
			set(typed);
			tell(FieldChange::Typing);
		}
	});
	// A number that is too large was not taken over yet.
	addCommit(control, [control, largest] {
		const wxString text = control->GetValue();
		if (!text.empty() && !numberIn(text, largest)) {
			control->SetValue(wxstr(std::format("{}", ResolveNumberInput(text.utf8_string(), 0, largest, largest))));
		}
	});
}

void QuestFieldEditor::addStartChoice(bool has_value) {
	auto* choice = new wxChoice(this, wxID_ANY);
	DisableMouseWheelOnDropdown(choice);
	choice->Append("with its first mission");
	choice->Append("from a value on");
	choice->SetSelection(has_value ? 1 : 0);
	choice->Bind(wxEVT_CHOICE, [this, has_value](wxCommandEvent& event) {
		const bool wants_value = event.GetSelection() == 1;
		if (wants_value == has_value) {
			return;
		}
		auto& starts = std::get<std::vector<QuestNumberValue>>(value_);
		starts.clear();
		if (wants_value) {
			// Without a number the check says that one is missing.
			starts.emplace_back(context_.numbers.empty() ? 0 : context_.numbers.front().number, 1);
		}
		tell(FieldChange::Redraw);
	});
	addRow()->Add(choice, wxSizerFlags(1));
}

void QuestFieldEditor::addNumberName(wxSizer* row, std::optional<uint32_t> number, std::function<void(uint32_t)> set) {
	auto* choice = new wxChoice(this, wxID_ANY);
	DisableMouseWheelOnDropdown(choice);
	std::vector<uint32_t> numbers;
	for (const QuestNumber& one : context_.numbers) {
		const int index = choice->Append(wxstr(std::format("{} ({})", one.name, one.number)));
		numbers.push_back(one.number);
		if (one.number == number) {
			choice->SetSelection(index);
		}
	}
	choice->Bind(wxEVT_CHOICE, [this, numbers = std::move(numbers), set = std::move(set)](wxCommandEvent& event) {
		set(numbers[static_cast<size_t>(event.GetSelection())]);
		tell(FieldChange::Done);
	});
	row->Add(choice, wxSizerFlags(1).CentreVertical());
}

void QuestFieldEditor::addLook(wxSizer* row, const QuestOutfit& outfit, size_t at) {
	const std::optional<uint32_t> now = at < outfit.looks.size() ? std::optional(outfit.looks[at]) : std::nullopt;
	const auto set = [this, at](std::optional<uint32_t> look) {
		auto& value = std::get<std::optional<QuestOutfit>>(value_).value();
		value = WithLook(std::move(value), at, look, context_.outfits ? *context_.outfits : ServerOutfits());
	};
	if (!context_.outfits || !context_.outfits->isKnown()) {
		addNumber(row, now, "outfit", std::numeric_limits<uint16_t>::max(), true, [set](std::optional<int64_t> typed) {
			set(narrowed<uint32_t>(typed));
		});
		return;
	}
	auto* choice = new wxChoice(this, wxID_ANY);
	DisableMouseWheelOnDropdown(choice);
	std::vector<std::optional<uint32_t>> looks;
	const auto add = [&](std::optional<uint32_t> look, const std::string& label) {
		const int index = choice->Append(wxstr(label));
		looks.push_back(look);
		if (look == now) {
			choice->SetSelection(index);
		}
	};
	if (at > 0 || !now) {
		add(std::nullopt, at > 0 ? "(no other outfit)" : "Choose...");
	}
	for (const uint32_t look : OutfitChoices(*context_.outfits, outfit.looks)) {
		add(look, OutfitLabel(look, *context_.outfits));
	}
	choice->Bind(wxEVT_CHOICE, [this, looks = std::move(looks), set](wxCommandEvent& event) {
		set(looks[static_cast<size_t>(event.GetSelection())]);
		tell(FieldChange::Redraw);
	});
	row->Add(choice, wxSizerFlags(1).CentreVertical());
}

void QuestFieldEditor::addAddon(wxSizer* row, std::optional<int64_t> addon) {
	auto* choice = new wxChoice(this, wxID_ANY);
	DisableMouseWheelOnDropdown(choice);
	for (const char* const label : {"outfit only", "first addon", "second addon"}) {
		choice->Append(label);
	}
	choice->SetSelection(static_cast<int>(addon.value_or(0)));
	choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent& event) {
		const int chosen = event.GetSelection();
		std::get<std::optional<QuestOutfit>>(value_).value().addon = chosen > 0 ? std::optional<int64_t>(chosen) : std::nullopt;
		tell(FieldChange::Done);
	});
	row->Add(choice, wxSizerFlags().CentreVertical());
}

std::optional<uint32_t> QuestFieldEditor::chooseItem() {
	const wxWeakRef<QuestFieldEditor> self(this);
	const bool to_wear = id_ == FieldId::Wears && context_.can_wear;
	FindItemDialog dialog(wxGetTopLevelParent(this), to_wear ? "Choose something to wear" : "Choose an item");
	if (to_wear) {
		dialog.KeepOnly(context_.can_wear);
	}
	const bool is_chosen = dialog.ShowModal() == wxID_OK && dialog.getResultID() != 0;
	return is_chosen && self ? std::optional<uint32_t>(dialog.getResultID()) : std::nullopt;
}

void QuestFieldEditor::addItem(wxSizer* row, uint32_t item, std::function<void(uint32_t)> set) {
	auto* button = new wxButton(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxBU_LEFT);
	button->SetLabelText(wxstr(itemLabel(item)));
	button->SetToolTip("Choose another item");
	if (const wxBitmap picture = item == 0 ? wxBitmap() : itemPicture(item, FromDIP(24)); picture.IsOk()) {
		button->SetBitmap(picture);
	}
	button->Bind(wxEVT_BUTTON, [this, set = std::move(set)](wxCommandEvent&) {
		if (const auto chosen = chooseItem()) {
			set(*chosen);
			tell(FieldChange::Redraw);
		}
	});
	row->Add(button, wxSizerFlags(1).CentreVertical());
}

void QuestFieldEditor::addItemWithCount(wxSizer* row, const std::function<QuestItem&()>& item) {
	addItem(row, item().id, [item](uint32_t id) { item().id = id; });
	addLabel(row, wxString::FromUTF8("\xC3\x97"));
	addNumber(row, item().count, "1", LARGEST_VALUE, false, [item](std::optional<int64_t> count) { item().count = count.value_or(1); });
	const std::string details = DetailsOf(item());
	addButton(
		row,
		wxstr(details.empty() ? "More..." : details + "..."),
		"Key number, fluid, charges, text, and what lies inside",
		[this, item] {
			QuestItemDialog dialog(wxGetTopLevelParent(this), item());
			if (dialog.ShowModal() == wxID_OK && dialog.Item() != item()) {
				item() = dialog.Item();
				tell(FieldChange::Redraw);
			}
		}
	);
}

void QuestFieldEditor::addPlace(wxSizer* row, const Position& at, std::function<void(const Position&)> set) {
	const auto field = [&](int value, int largest, int width) {
		auto* control = new NumberTextCtrl(this, wxID_ANY, value, 0, largest, wxDefaultPosition, FromDIP(wxSize(width, -1)));
		dressInput(control);
		row->Add(control, wxSizerFlags().CentreVertical().Border(wxRIGHT, FromDIP(4)));
		return control;
	};
	NumberTextCtrl* x = field(at.x, MAP_MAX_WIDTH, 64);
	NumberTextCtrl* y = field(at.y, MAP_MAX_HEIGHT, 64);
	NumberTextCtrl* z = field(at.z, MAP_MAX_LAYER, 40);
	const auto shown = [x, y, z] {
		return Position(static_cast<int>(x->GetIntValue()), static_cast<int>(y->GetIntValue()), static_cast<int>(z->GetIntValue()));
	};
	const auto take = [this, shown, set = std::move(set)] {
		if (!outdated_) {
			set(shown());
			tell(FieldChange::Typing);
		}
	};
	for (NumberTextCtrl* control : {x, y, z}) {
		control->Bind(wxEVT_TEXT, [take](wxCommandEvent&) { take(); });
		addCommit(control, [control, take] {
			const wxString typed = control->GetValue();
			control->CheckRange();
			if (control->GetValue() != typed) {
				take();
			}
		});
	}
	BindPositionPaste(x, y, z, [] { return PositionBounds(); });
	addButton(row, "From the map", "The middle of the map view", [this, x, y, z] {
		if (const auto middle = context_.ask_place ? context_.ask_place() : std::nullopt) {
			x->SetIntValue(middle->x);
			y->SetIntValue(middle->y);
			z->SetIntValue(middle->z);
		}
	});
	addButton(row, "Go to", "Shows the place on the map", [this, shown] {
		if (context_.jump) {
			context_.jump(shown());
		}
	});
}

void QuestFieldEditor::addButton(wxSizer* row, const wxString& label, const wxString& tooltip, std::function<void()> action) {
	auto* button = new wxButton(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
	button->SetLabelText(label);
	button->SetToolTip(tooltip);
	button->Bind(wxEVT_BUTTON, [this, action = std::move(action)](wxCommandEvent&) {
		if (!outdated_) {
			action();
		}
	});
	row->Add(button, wxSizerFlags().CentreVertical().Border(wxLEFT, FromDIP(4)));
}

void QuestFieldEditor::addRemover(wxSizer* row, std::function<void()> remove) {
	addButton(row, wxString::FromUTF8("\xE2\x88\x92"), "Remove", [this, remove = std::move(remove)] {
		remove();
		tell(FieldChange::Redraw);
	});
}

void QuestFieldEditor::addAdder(const wxString& label, bool enabled, std::function<void()> add) {
	addUnderRows(label, enabled, [this, add = std::move(add)] {
		add();
		tell(FieldChange::Added);
	});
}

void QuestFieldEditor::addItemAdder(std::function<void(uint32_t)> add) {
	addUnderRows("Add an item", true, [this, add = std::move(add)] {
		if (const auto chosen = chooseItem()) {
			add(*chosen);
			tell(FieldChange::Added);
		}
	});
}

void QuestFieldEditor::addUnderRows(const wxString& label, bool enabled, std::function<void()> action) {
	auto* button = new wxButton(this, wxID_ANY, "+ " + label, wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
	button->Enable(enabled);
	button->Bind(wxEVT_BUTTON, [this, action = std::move(action)](wxCommandEvent&) {
		if (!outdated_) {
			action();
		}
	});
	addRow()->Add(button);
}

Position QuestFieldEditor::newPlace() const {
	return (context_.ask_place ? context_.ask_place() : std::nullopt).value_or(Position(0, 0, GROUND_LAYER));
}

void QuestFieldEditor::chooseFromTile(const std::function<void(uint32_t)>& set) {
	const std::vector<uint32_t> items = context_.look ? context_.look() : std::vector<uint32_t>();
	if (items.empty()) {
		DialogUtil::PopupDialog(
			wxGetTopLevelParent(this),
			"What lies there",
			"Nothing lies on the tile of this step.",
			wxOK | wxICON_INFORMATION
		);
		return;
	}
	wxMenu menu;
	std::optional<uint32_t> chosen;
	for (const uint32_t item : items) {
		const wxMenuItem* line = menu.Append(wxID_ANY, wxControl::EscapeMnemonics(wxstr(itemLabel(item))));
		menu.Bind(wxEVT_MENU, [&chosen, item](wxCommandEvent&) { chosen = item; }, line->GetId());
	}
	PopupMenu(&menu);
	if (chosen) {
		set(*chosen);
		tell(FieldChange::Redraw);
	}
}
