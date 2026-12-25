//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_loader.h"

#include "quest/quest_talk.h"
#include "quest/whole_file.h"

#include <exception>
#include <utility>

namespace rme::quest {

	QuestLoader::QuestLoader(std::function<void()> on_news) : on_news_(std::move(on_news)) {}

	QuestLoader::~QuestLoader() {
		stop();
	}

	void QuestLoader::read(QuestSource source, Corrections corrections) {
		stop();
		source_ = std::move(source);
		start(std::nullopt, std::move(corrections));
	}

	void QuestLoader::readAgain(Corrections corrections) {
		stop();
		start(std::nullopt, std::move(corrections));
	}

	void QuestLoader::rebuild(Corrections corrections) {
		stop();
		// Without a book the files were not read to the end.
		start(
			book_ ? std::optional(
						FilesRead{std::move(files_), std::move(book_->npcs), std::move(book_->scripts), std::move(book_->quest_files)}
					)
				  : std::nullopt,
			std::move(corrections)
		);
	}

	void QuestLoader::clear() {
		stop();
		walks_.clear();
		findings_.clear();
		book_.reset();
		files_ = {};
		error_.clear();
	}

	void QuestLoader::stop() {
		thread_.request_stop();
		if (thread_.joinable()) {
			thread_.join();
		}
		busy_ = false;
	}

	const QuestBook* QuestLoader::book() const {
		const std::scoped_lock lock(mutex_);
		return book_.get();
	}

	const ServerFiles& QuestLoader::files() const {
		// Like the findings, they change only together with the book.
		const std::scoped_lock lock(mutex_);
		return files_;
	}

	const std::vector<Finding>& QuestLoader::findings() const {
		// They change only together with the book, never while it is there.
		const std::scoped_lock lock(mutex_);
		return findings_;
	}

	const QuestWalks* QuestLoader::walksOf(size_t quest) const {
		const std::scoped_lock lock(mutex_);
		return quest < walks_.size() ? walks_[quest].get() : nullptr;
	}

	bool QuestLoader::isBusy() const {
		const std::scoped_lock lock(mutex_);
		return busy_;
	}

	std::string QuestLoader::error() const {
		const std::scoped_lock lock(mutex_);
		return error_;
	}

	void QuestLoader::start(std::optional<FilesRead> files, Corrections corrections) {
		clear();
		busy_ = true;
		thread_ = std::jthread([this, files = std::move(files), corrections = std::move(corrections)](std::stop_token stop) mutable {
			std::string error;
			try {
				work(std::move(files), corrections, stop);
			} catch (const std::exception& exception) {
				error = exception.what();
			}
			if (stop.stop_requested()) {
				return;
			}
			{
				const std::scoped_lock lock(mutex_);
				busy_ = false;
				error_ = std::move(error);
			}
			on_news_();
		});
	}

	void QuestLoader::work(std::optional<FilesRead> files, const Corrections& corrections, std::stop_token stop) {
		if (!files) {
			ServerFiles list = ListServerFiles(source_.root, source_.version);
			NpcSet npcs = ReadNpcs(list, ReadWholeFile, stop);
			QuestFileSet quest_files = ReadQuestFiles(list, ReadWholeFile, npcs, stop);
			JoinTalks(npcs, quest_files);
			ScriptSet scripts = ReadScripts(list, ReadWholeFile, stop);
			files = {
				.files = std::move(list),
				.npcs = std::move(npcs),
				.scripts = std::move(scripts),
				.quest_files = std::move(quest_files),
			};
		}
		if (stop.stop_requested()) {
			return;
		}
		auto made = std::make_unique<QuestBook>(
			BuildQuestBook(std::move(files->npcs), std::move(files->scripts), std::move(files->quest_files), source_.places, corrections)
		);
		// Nobody changes it while this thread runs.
		const QuestBook& book = *made;
		std::vector<Finding> findings = CheckBook(book);
		{
			const std::scoped_lock lock(mutex_);
			walks_.resize(book.quests.size());
			findings_ = std::move(findings);
			files_ = std::move(files->files);
			book_ = std::move(made);
		}
		on_news_();
		for (size_t quest = 0; quest < book.quests.size(); ++quest) {
			auto walks = std::make_unique<const QuestWalks>(WalkQuest(book, book.quests[quest], stop));
			if (stop.stop_requested()) {
				return;
			}
			{
				const std::scoped_lock lock(mutex_);
				walks_[quest] = std::move(walks);
			}
			on_news_();
		}
	}

} // namespace rme::quest
