# Writing Quest Files

## 1. Pattern & Key Files
The quest window edits [quest files](quest-files.md) of a TFS-RUST server. Everything but drawing and asking is in `source/quest/`, without wxWidgets:
- `quest_file_writer.h`: a `QuestFile` to text in one fixed layout, and which line belongs to which part (`QuestNode`).
- `quest_file_store.h`: opens, makes and saves one file. `whole_file.h`: writes a file whole or not at all; `quest_names` uses it too.
- `quest_edits.h`: adds, removes, moves and renames parts and numbers. Each gives a new quest, or a sentence that says why not.
- `quest_form.h`: the fields of each part (`FormOf`) and setting one (`WithField`).
- `quest_draft.h`: the quest that is edited, with 200 steps of undo. The undo of the map knows nothing of it.
- `quest_draft_checks.h`: what is wrong with a draft, a free number, and the place of a new file.
- `ui/quests/quest_edit_dialog`: tree, form, mistakes, buttons. `quest_field_editors`: the controls for each type of `FieldValue`. `quest_numbers_panel`: the page of the numbers.

## 2. When to Use It
Do:
- Add a new field of the format in this order: `quest_file` (read), `quest_file_writer` (write), `tests/support/quest_file_sample.h` (every field), `quest_form` (`FieldId`, `FormOf`, `WithField`). The dialog shows it by itself when its type is one of `FieldValue`. A list of items without counts is `std::vector<ItemId>`, one with counts `std::vector<QuestItem>`.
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
- A draft is checked for the version of the window only. What needs the items of the server stays with its `--check-data`; places are compared with the map after saving, in the findings.
- `DraftSource` is a copy, so reading again or choosing another quest does not touch an open dialog.
- After a form is made again, something must have the focus (`setCursor`), or the window gets no keys.
- Whoever closes a map tab asks `MapWindow::MayCloseQuestDialog` first. `CloseQuestDialog` does not ask.
