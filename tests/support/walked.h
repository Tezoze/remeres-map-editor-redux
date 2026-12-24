#ifndef RME_TESTS_SUPPORT_WALKED_H_
#define RME_TESTS_SUPPORT_WALKED_H_

#include "quest/quest_walk.h"
#include "support/quest_samples.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// Small quests with the walks through them.
namespace rme::quest::samples {

	inline const std::string HELLO = rule("{ situation = \"address\" }," + words("hi$"), "{ say = \"Hello.\" }");
	/// The NPC turns away.
	inline const std::string END = "{ idle = true },";

	/// A quest and the walks through it. The quest is the one with this number.
	struct Walked {
		QuestBook book;
		QuestWalks walks;

		Walked(const Sample& sample, uint32_t number) : book(sample.book()) {
			REQUIRE(QuestOf(book, number));
			walks = WalkQuest(book, quest(number), {});
		}

		[[nodiscard]] const Quest& quest(uint32_t number) const {
			return *QuestOf(book, number);
		}
		[[nodiscard]] uint32_t step(uint32_t rule, const std::string& npc = "Kevin") const {
			const auto index = stepOf(book, npc, rule);
			REQUIRE(index);
			return *index;
		}
		[[nodiscard]] std::vector<uint32_t> steps(size_t walk = 0) const {
			std::vector<uint32_t> all;
			for (const WalkedMove& move : walks.walks.at(walk).moves) {
				all.push_back(move.step);
			}
			return all;
		}
		/// The nth step with this name in a quest file.
		[[nodiscard]] uint32_t step(std::string_view title, size_t nth = 0) const {
			for (uint32_t i = 0; i < book.steps.size(); ++i) {
				if (book.steps[i].title == title && nth-- == 0) {
					return i;
				}
			}
			FAIL("no step " << title);
			return 0;
		}
		[[nodiscard]] uint32_t firstChest() const {
			for (uint32_t i = 0; i < book.steps.size(); ++i) {
				if (std::holds_alternative<ChestRef>(book.steps[i].from)) {
					return i;
				}
			}
			FAIL("no chest");
			return 0;
		}
	};

	inline Sample kevin(const std::string& rules) {
		Sample sample;
		sample.server.npc("Kevin", HELLO + rules);
		return sample;
	}

	/// A greeting NPC "Kevin" and a quest file.
	inline Sample withFile(const std::string& text, const std::string& rules = "") {
		Sample sample = kevin(rules);
		sample.server.quest("q.lua", text);
		return sample;
	}

	/// "a" sets 212 to 1 and "quest" to 2. Then he asks on: "red" is right, and "blue" leads back to 1.
	inline Sample riddler() {
		return kevin(
			rule(words("a") + asks(212, "=", 0), sets(212, 1)) + rule(words("quest") + asks(212, "=", 1), sets(212, 2) + setsTopic(1))
			+ rule(words("red") + topic(1), sets(212, 3)) + rule(words("blue") + topic(1), sets(212, 1))
		);
	}

	/// The second step needs a talk that is over by then. The third needs a value nobody sets, and the last one the third.
	inline Sample sentAwayTooEarly() {
		return kevin(
			rule(words("a") + asks(232, "=", 0), sets(232, 1) + setsTopic(1) + END)
			+ rule(words("red") + topic(1) + asks(232, "=", 1), sets(232, 2)) + rule(words("b") + asks(232, ">", 6), sets(232, 4))
			+ rule(words("c") + asks(232, "=", 4), sets(232, 5))
		);
	}

} // namespace rme::quest::samples

#endif // RME_TESTS_SUPPORT_WALKED_H_
