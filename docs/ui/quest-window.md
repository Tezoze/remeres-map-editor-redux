# Quest Window

## 1. Pattern & Key Files
Map > Quests... shows the quests of the TFS-RUST server a map belongs to. `source/ui/quests/` only draws and asks; every decision is made in `source/quest/`, without wxWidgets and with tests.
- `quest_window`: the list, the choices, and the corrections of the user. One per map view, owned by `MapWindow`.
- `quest_flow_canvas`: draws `FlowRow`s with NanoVG. Texts are fitted to a box once, not for every frame.
- `quest_step_panel`: everything about one step, "Go to map", "Go to where it leads" for a step that moves the player, and "Open file".
- `quest_play_bar`: "Play", the choice of starts, "Undo", "Start again", "Stop playing" and how far the player is.
- `quest_return_bar`: "Back to the quest", above the map while a jump keeps the quest windows hidden.
- `quest_edit_dialog`: edits one quest file, with its own undo. See `docs/editor/quest-files-writing.md`.
- `quest_findings_dialog`: the list behind "N mistakes..." (`FindingsLabel`), or "Findings..." when nothing needs repair. It stays open beside the window; closing hides it.
- `quest/quest_loader.h`: reads, checks and walks in the background, and keeps the book and the findings.
- `quest/quest_checks.h`: finds mistakes (`CheckBook`, `CheckWalks`) and sorts them into the groups of the list (`GroupFindings`).
- `quest/quest_place_checks.h`: compares the places of quest files with the open map. See `docs/editor/quest-files.md`.
- `quest/quest_play.h`: one game of a pretend player. `MarkFlow` puts its marks on the boxes. Playing writes nothing.
- `quest/quest_flow.h`, `quest/quest_words.h`: boxes, layout, keyboard and every text. How the files are read: `docs/editor/reading-server-files.md`.

## 2. When to Use It
Do:
- Put a new text into `quest_words` and a new box or rule of layout into `quest_flow`, with a test. The text report shows them too.
- Change names through `QuestWindow::correct`. It saves at once, takes the change back when saving fails, and asks when somebody else changed the file.
- Put a new check into `quest_checks`, with a test. Mistakes hold only what somebody should repair. When nobody can say whether it is wrong, its kind is `CannotTell`; when nothing looks wrong but something was not read, `NotRead`.
- Say with words what a colour or border says: "see script", "done by a script", "not reached".
Don't:
- Don't read or walk on the main thread. Only `FindQuestPlaces` and `CheckPlaces` run there, because a map is not safe to read from another thread.
- Don't write any file of the server except `<data>/editor/quests.json`, and quest files through `QuestFileStore`.

## 3. Minimal Usage
```cpp
loader_([this] { CallAfter(&QuestWindow::onNews); })          // called in the background
loader_.read({.root = root, .version = 772, .places = FindQuestPlaces(map)}, corrections);
if (const QuestBook* book = loader_.book()) { /* fill the list */ }
if (const QuestWalks* walks = loader_.walksOf(index)) {
	flow_->ShowFlow(BuildFlow(*book, book->quests[index], *walks, itemName));
}
play_ = std::make_unique<QuestPlay>(*book, quest, StartsOf(*walks)[start]); // then MarkFlow and UpdateFlow
```

## 4. Invariants & Pitfalls
- `read`, `readAgain` and `rebuild` destroy the book. Drop every pointer and index into it first (`forgetBook`), and the game (`play_`) with them. A selection survives as a quest number and as file and line of the step.
- `on_news` may still arrive after `stop`, as a waiting `CallAfter`. It carries no result: `onNews` looks at what the loader holds now.
- The findings of the walks come at the end, so the button says "so far" until then. The list holds texts and places, no pointers into the book.
- `DetachEditor` stops the thread and must run before the map goes away. `MapTab` closes the window, `MapWindow` detaches it.
- A quest from a quest file (`Quest::file`) can be hidden and edited; F2 opens its name in the file. Joining, taking apart and the menu of its rows are off.
- Quest logs of scripts stand at the end of the list, with ids from `FIRST_LOG` on, above every quest number. The id is an index and changes when files change, so `ScriptLogKey` finds a selected log again. They have no steps: the text is on the right.
- After saving, or before another file is opened, the book may be gone. `startEditing` waits for the new one.
- Every jump goes through `QuestWindow::jumpTo` and marks its tile, see [the mark](../rendering/place-mark.md). `MapWindow::ForgetQuestDialog` takes the mark away.
- After a jump the windows hide (`stepAside`) when the double-click time is over, so that no second click draws on the map, unless "Hide when going to the map" is off or nobody sees the view. `aside_` holds them until `ComeBack`; so long `Show(true)` does nothing, because `UpdateDialogs` calls it when the tab is chosen. Call `ComeBack` before anything that asks or opens a window.
- The same step can stand in several boxes; `SelectStep` takes the first.
- To try it, open a copy of the server's `data` folder and `config.lua`, never the real one.
