# Writing Quest Files

## 1. Pattern & Key Files
The quest window edits [quest files](quest-files.md) of a TFS-RUST server. Everything but drawing and asking is in `source/quest/`, without wxWidgets:
- `quest_file_writer.h`: a `QuestFile` to text in one fixed layout, and which line belongs to which part (`QuestNode`). `QuestLayout::OneFieldPerLine` is only for the check: there `FieldAt` also gives the field of a line. The saved file never has this layout.
- `quest_file_store.h`: opens, makes and saves one file. `whole_file.h`: writes a file whole or not at all; `quest_names` uses it too.
- `quest_edits.h`: adds, removes, moves and renames parts and numbers. Each gives a new quest, or a sentence that says why not.
- `log_text.h`: everything about `{name}` in the texts of the quest log.
- `quest_form.h`: the fields of each part (`FormOf`), setting one (`WithField`), and its line in the tree (`NodeTitle`). `answer_titles.h`: what tells answers with the same words apart.
- `quest_draft.h`: the quest that is edited, with 200 steps of undo. The undo of the map knows nothing of it.
- `quest_draft_checks.h`: what is wrong with a draft (`CheckDraft`, `LineOf`, `SaveHint`), a free number, and the place of a new file.
- `ui/quests/quest_edit_dialog`: tree, form, mistakes, buttons. `quest_field_editors`: the controls for each type of `FieldValue`. `quest_numbers_panel`: the page of the numbers.

## 2. When to Use It
Do:
- Add a new field of the format in this order: `quest_file` (read), `quest_file_writer` (write), `tests/support/quest_file_sample.h` (every field), `quest_form` (`FieldId`, `FormOf`, `WithField`). The dialog shows it by itself when its type is one of `FieldValue`. A list of items without counts is `std::vector<ItemId>`, one with counts `std::vector<QuestItem>`. An outfit is `std::optional<QuestOutfit>`; what its lists offer comes from `server_outfits.h`, through `FieldContext::outfits`.
- Give a new field that must be filled in its words in `nameOfUnfilled` (`quest_draft_checks.cpp`), and let the reader set `ReadError::unfilled` for it. Otherwise the edit window shows the words of the reader, which speak of Lua.
- When a check in `quest_file_set` only knows the line of a whole step or answer, name the field in its report (`ReadError::field`). Otherwise the edit window shows the part but no red frame.
- Begin a new row of items with `addItemAdder`: it asks for the item first, so the quest never has an empty one.
- Write a quest file only through `QuestFileStore`. It refuses to open what it could not write again as it is.
Don't:
- Don't change a `QuestFile` in the dialog. Use `quest_edits` or `WithField`, with a test.
- Don't make the form inside an event of one of its controls. `redrawForm` and the keys in `onCharHook` wait until the event is over.

## 3. Minimal Usage
```cpp
auto opened = QuestFileStore::Open(path); // the error says why it cannot be edited
QuestDraft draft(std::move(opened->quest), false);
draft.change(WithField(draft.quest(), node, FieldId::Name, std::string("Ring")), "name"); // one step of undo while typing
const std::vector<DraftMessage> messages = CheckDraft(source, file, draft.quest());
if (std::ranges::none_of(messages, &DraftMessage::stops) && opened->store.save(draft.quest()) == SaveResult::Saved) {
	draft.markSaved();
}
```

## 4. Invariants & Pitfalls
- Comments are kept at the top of the file, and before or right behind the opening brace of a step, an answer or a mission; they move with it. A comment anywhere else, or something that would read differently, locks the file.
- A quest that the server would leave out, or that pushes out another one, is not saved. Notes do not stop saving. "Save" checks again and never trusts an older result.
- A draft is checked for the version of the window only. Of what needs the lists of the server only `wears` and `gives_outfit` are checked; the rest stays with its `--check-data`; places are compared with the map after saving, in the findings.
- `DraftSource` is a copy, so reading again or choosing another quest does not touch an open dialog.
- `ReadError::message` has the words of the server and stays so for the findings. Never put a name that the user gave to a number into `unfilled`.
- `DraftMessage::field` is where a click on the message leads. Only a mistake that stops saving gets the red frame (`QuestFieldEditor::SetWrong`). A mistake in the numbers of the quest has none, its page is shown.
- A number is set or counted, not both: a new row of "Sets" or "Counts up" skips what `NumbersTaken` names.
- A text of the log holds the name of a number, not the number. So renaming goes through `WithNumberNamed`, which changes the texts too. Each `{name}` counts as 10 characters, the longest number: count with `LongestLogText`.
- `AnswerTitle` only describes. It must not claim which answer the server takes.
- `FindItemDialog::KeepOnly` limits the picker. For `wears` it offers what can be worn at all; what does not go together is a mistake afterwards.
- After a form is made again, something must have the focus (`setCursor`), or the window gets no keys.
- Whoever closes a map tab asks `MapWindow::MayCloseQuestDialog` first. `CloseQuestDialog` does not ask.
