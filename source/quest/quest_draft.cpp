//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_draft.h"

#include <utility>

namespace rme::quest {

	namespace {

		constexpr size_t MOST_CHANGES = 200;

	} // namespace

	QuestDraft::QuestDraft(QuestFile quest, bool is_new) : saved_(is_new ? std::nullopt : std::optional<size_t>(0)) {
		states_.push_back(WithoutLines(std::move(quest)));
	}

	void QuestDraft::change(QuestFile quest, std::string_view typing) {
		if (quest == states_[at_]) {
			return;
		}
		if (!typing.empty() && typing == typing_ && !canRedo() && !isSaved()) {
			states_[at_] = std::move(quest);
			return;
		}
		if (saved_ && *saved_ > at_) {
			saved_.reset();
		}
		states_.resize(at_ + 1);
		states_.push_back(std::move(quest));
		++at_;
		typing_ = typing;
		if (at_ > MOST_CHANGES) {
			states_.erase(states_.begin());
			--at_;
			saved_ = saved_ && *saved_ > 0 ? std::optional(*saved_ - 1) : std::nullopt;
		}
	}

	void QuestDraft::endTyping() {
		typing_.clear();
	}

	bool QuestDraft::undo() {
		endTyping();
		if (!canUndo()) {
			return false;
		}
		--at_;
		return true;
	}

	bool QuestDraft::redo() {
		endTyping();
		if (!canRedo()) {
			return false;
		}
		++at_;
		return true;
	}

	void QuestDraft::markSaved() {
		endTyping();
		saved_ = at_;
	}

} // namespace rme::quest
