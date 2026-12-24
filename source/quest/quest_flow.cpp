//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_flow.h"

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>

namespace rme::quest {

	namespace {

		/// A step, and for a result of chance the number and value it led to. The search for walks counts the same as new.
		using Shown = std::set<std::tuple<uint32_t, uint32_t, std::optional<int64_t>>>;

		Shown contentOf(const WalkedMove& move) {
			Shown content{{move.step, 0, std::nullopt}};
			if (!move.chances.empty()) {
				for (const NumberChange& change : move.numbers) {
					content.emplace(move.step, change.number, change.after);
				}
			}
			return content;
		}

		class FlowBuilder {
		public:
			FlowBuilder(const QuestBook& book, const Quest& quest, const QuestWalks& walks, const ItemName& item_name) :
				book_(book), quest_(quest), walks_(walks), item_name_(item_name) {
				for (uint32_t row = 0; row < quest.rows.size(); ++row) {
					for (const uint32_t step : quest.rows[row].steps) {
						row_of_[step] = row;
					}
				}
			}

			[[nodiscard]] std::vector<FlowRow> build() {
				for (const Walk& walk : walks_.walks) {
					addWalk(walk);
				}
				addOthers();
				return std::move(flow_);
			}

		private:
			const QuestBook& book_;
			const Quest& quest_;
			const QuestWalks& walks_;
			const ItemName& item_name_;
			std::map<uint32_t, uint32_t> row_of_;
			/// What the last lane of a row needs first.
			std::map<uint32_t, std::string> given_of_;
			Shown shown_;
			std::vector<FlowRow> flow_;

			FlowRow& rowFor(uint32_t row) {
				const auto known = std::ranges::find(flow_, row, &FlowRow::row);
				return known != flow_.end() ? *known
											: flow_.emplace_back(FlowRow{.row = row, .name = RowTitle(quest_.rows[row]), .lanes = {}});
			}

			void addWalk(const Walk& walk) {
				std::vector<uint32_t> order;
				std::map<uint32_t, std::vector<const WalkedMove*>> news;
				Shown content;
				for (const WalkedMove& move : walk.moves) {
					const Shown one = contentOf(move);
					content.insert_range(one);
					if (std::ranges::includes(shown_, one)) {
						continue;
					}
					std::vector<const WalkedMove*>& moves = news[row_of_.at(move.step)];
					if (moves.empty()) {
						order.push_back(row_of_.at(move.step));
					}
					moves.push_back(&move);
				}
				shown_.merge(content);
				const std::string given = GivenText(book_, walk.given, item_name_);
				for (const uint32_t index : order) {
					FlowRow& row = rowFor(index);
					// The lane before says already what is needed.
					const bool other_way = !row.lanes.empty() && (given.empty() || given == given_of_[index]);
					row.lanes.push_back({.label = other_way ? "or" : given, .boxes = boxesOf(news[index])});
					given_of_[index] = given;
				}
			}

			[[nodiscard]] std::vector<FlowBox> boxesOf(std::span<const WalkedMove* const> moves) const {
				std::vector<FlowBox> boxes;
				const WalkedMove* left = nullptr;
				for (size_t i = 0; i < moves.size();) {
					size_t end = i + 1;
					while (end < moves.size() && moves[end]->step == moves[i]->step) {
						++end;
					}
					const WalkedMove& move = *moves[i];
					const auto same = moves.subspan(i, end - i);
					boxes.push_back({
						.step = move.step,
						.times = static_cast<uint32_t>(same.size()),
						.title = StepTitle(book_, move.step, item_name_),
						.line = SaidText(move),
						.effect = EffectText(same, item_name_),
						.beside = left && std::ranges::contains(left->possible, move.step),
						.reached = true,
						.certain = book_.steps[move.step].certain && std::ranges::all_of(same, &WalkedMove::certain),
					});
					left = &move;
					i = end;
				}
				return boxes;
			}

			/// The steps of no walk stand at the end of their rows.
			void addOthers() {
				for (uint32_t index = 0; index < quest_.rows.size(); ++index) {
					FlowLane not_reached{.label = walks_.complete ? "not reached" : "search stopped", .boxes = {}, .ordered = false};
					FlowLane computed{.label = "see script", .boxes = {}, .ordered = false};
					for (const uint32_t step : quest_.rows[index].steps) {
						if (!shown_.contains({step, 0, std::nullopt})) {
							(IsComputed(book_.steps[step]) ? computed : not_reached).boxes.push_back(boxOf(step));
						}
					}
					for (FlowLane* lane : {&computed, &not_reached}) {
						if (!lane->boxes.empty()) {
							rowFor(index).lanes.push_back(std::move(*lane));
						}
					}
				}
			}

			[[nodiscard]] FlowBox boxOf(uint32_t index) const {
				const Step& step = book_.steps[index];
				std::string effect;
				for (const std::string& part : StepEffects(book_, index, item_name_)) {
					effect += (effect.empty() ? "" : ", ") + part;
				}
				const bool computed = IsComputed(step);
				return {
					.step = index,
					.times = 1,
					.title = StepTitle(book_, index, item_name_),
					.line = {},
					.effect = std::move(effect),
					.beside = false,
					.reached = computed,
					.certain = step.certain && !computed,
				};
			}
		};

	} // namespace

	std::vector<FlowRow> BuildFlow(const QuestBook& book, const Quest& quest, const QuestWalks& walks, const ItemName& item_name) {
		return FlowBuilder(book, quest, walks, item_name).build();
	}

	FlowPicture LayOutFlow(std::span<const FlowRow> rows, float width, const FlowSizes& sizes) {
		FlowPicture picture;
		const float right = width - sizes.margin;
		float y = sizes.margin;
		for (size_t row = 0; row < rows.size(); ++row) {
			y += row > 0 ? sizes.row_gap : 0;
			picture.row_tops.push_back(y);
			y += sizes.title_height;
			for (size_t lane = 0; lane < rows[row].lanes.size(); ++lane) {
				const FlowLane& boxes = rows[row].lanes[lane];
				y += lane > 0 ? sizes.gap : 0;
				y += boxes.label.empty() ? 0 : sizes.label_height;
				float x = sizes.margin;
				for (size_t box = 0; box < boxes.boxes.size(); ++box) {
					// The first box of a line stands there even when it is too wide.
					if (x > sizes.margin && x + sizes.box_width > right) {
						x = sizes.margin;
						y += sizes.box_height + sizes.gap;
					}
					picture.boxes.push_back({
						.row = row,
						.lane = lane,
						.box = box,
						.x = x,
						.y = y,
						.width = sizes.box_width,
						.height = sizes.box_height,
					});
					x += sizes.box_width + sizes.gap;
				}
				y += sizes.box_height;
			}
		}
		picture.height = y + sizes.margin;
		return picture;
	}

	const FlowArea* BoxAt(const FlowPicture& picture, float x, float y) {
		const auto box = std::ranges::find_if(picture.boxes, [&](const FlowArea& area) {
			return x >= area.x && x < area.x + area.width && y >= area.y && y < area.y + area.height;
		});
		return box == picture.boxes.end() ? nullptr : &*box;
	}

} // namespace rme::quest
