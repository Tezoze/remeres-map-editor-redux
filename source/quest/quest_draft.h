//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_DRAFT_H_
#define RME_QUEST_QUEST_DRAFT_H_

#include "quest/quest_file.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rme::quest {

	/// A quest that is being edited, with its earlier states. The undo of the map knows nothing of it.
	class QuestDraft {
	public:
		/// A new quest counts as unsaved.
		QuestDraft(QuestFile quest, bool is_new);

		[[nodiscard]] const QuestFile& quest() const {
			return states_[at_];
		}

		/// Changes with the same `typing`, one after the other, are one step of undo.
		void change(QuestFile quest, std::string_view typing = {});
		/// The next change is a step of its own.
		void endTyping();
		bool undo();
		bool redo();
		[[nodiscard]] bool canUndo() const {
			return at_ > 0;
		}
		[[nodiscard]] bool canRedo() const {
			return at_ + 1 < states_.size();
		}

		[[nodiscard]] bool isSaved() const {
			return saved_ == at_;
		}
		void markSaved();

	private:
		/// Never empty.
		std::vector<QuestFile> states_;
		size_t at_ = 0;
		/// Nothing when that state is forgotten.
		std::optional<size_t> saved_;
		std::string typing_;
	};

} // namespace rme::quest

#endif // RME_QUEST_QUEST_DRAFT_H_
