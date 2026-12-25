//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_flow.h"

#include "quest/quest_file_steps.h"
#include "quest/quest_missions.h"

#include <algorithm>
#include <cmath>
#include <compare>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <variant>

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

		/// The first item with this action id on the map, or 0.
		uint32_t itemMarkedWith(const QuestPlaces& places, uint32_t action_id) {
			const auto marked = std::ranges::find(places.marked, action_id, &QuestPlaces::Marked::action_id);
			return marked == places.marked.end() ? 0 : marked->item;
		}

		uint32_t itemOf(const QuestBook& book, const Step& step) {
			uint32_t item = 0;
			if (const auto* chest = std::get_if<ChestRef>(&step.from)) {
				item = itemMarkedWith(book.places, book.scripts.chests[chest->chest].action_id);
			} else if (const auto* from = std::get_if<BranchRef>(&step.from)) {
				const ScriptBranch& branch = book.scripts.branches[from->branch];
				if (!branch.triggers.empty()) {
					const ScriptTrigger& trigger = branch.triggers.front();
					if (trigger.kind == ScriptTrigger::Kind::ItemId) {
						item = trigger.id;
					} else if (trigger.kind == ScriptTrigger::Kind::ActionId) {
						item = itemMarkedWith(book.places, trigger.id);
					}
				}
			} else if (const auto* file = std::get_if<FileRef>(&step.from)) {
				const auto* place = std::get_if<PlaceStep>(&book.quest_files.quests[file->at.quest].steps[file->at.step].what);
				item = place ? place->item : 0;
			}
			return item == 0 && !step.gives.empty() ? step.gives.front().item : item;
		}

		QuestPicture pictureOf(const QuestBook& book, const Step& step) {
			return step.who.empty() ? QuestPicture{.npc = {}, .item = itemOf(book, step)}
									: QuestPicture{.npc = step.who.front(), .item = 0};
		}

		std::string effectsOf(const QuestBook& book, uint32_t step, const ItemName& item_name) {
			std::string effects;
			for (const std::string& part : StepEffects(book, step, item_name)) {
				effects += (effects.empty() ? "" : ", ") + part;
			}
			return effects;
		}

		constexpr const char* NOT_REACHED = "not reached";

		/// What gets a row of its own.
		struct Section {
			/// In the order of the picture. Rows and missions never stand together.
			enum class Kind : uint8_t { Row, Mission, Others, Possible };
			Kind kind = Kind::Row;
			/// Into Quest::rows or QuestLog::missions.
			uint32_t index = 0;
			auto operator<=>(const Section&) const = default;
		};

		class FlowBuilder {
		public:
			FlowBuilder(const QuestBook& book, const Quest& quest, const QuestWalks& walks, const ItemName& item_name) :
				book_(book), quest_(quest), walks_(walks), item_name_(item_name) {
				if (quest.file && book.quest_files.quests[*quest.file].log) {
					findMissions(book.quest_files.quests[*quest.file].log->missions);
					return;
				}
				for (uint32_t row = 0; row < quest.rows.size(); ++row) {
					for (const uint32_t step : quest.rows[row].steps) {
						put(step, {.kind = Section::Kind::Row, .index = row});
					}
				}
			}

			[[nodiscard]] std::vector<FlowRow> build() {
				for (const Walk& walk : walks_.walks) {
					addWalk(walk);
				}
				addOthers();
				// The loose steps come last, whenever a player gets to them.
				std::ranges::stable_sort(flow_, {}, [](const Shelf& shelf) { return shelf.section.kind; });
				std::vector<FlowRow> rows;
				for (Shelf& shelf : flow_) {
					rows.push_back(std::move(shelf.row));
				}
				return rows;
			}

		private:
			/// A row that is being made.
			struct Shelf {
				Section section;
				FlowRow row;
				/// What its last lane needs first.
				std::string given;
			};

			const QuestBook& book_;
			const Quest& quest_;
			const QuestWalks& walks_;
			const ItemName& item_name_;
			std::map<uint32_t, Section> section_of_;
			std::map<Section, std::vector<uint32_t>> steps_of_;
			Shown shown_;
			std::vector<Shelf> flow_;

			void put(uint32_t step, const Section& section) {
				section_of_[step] = section;
				steps_of_[section].push_back(step);
			}

			void findMissions(const std::vector<QuestMission>& missions) {
				const std::map<uint32_t, uint32_t> mission_of = MissionsOfSteps(book_, quest_);
				for (const uint32_t step : quest_.steps) {
					const bool sets_mission = std::ranges::any_of(book_.steps[step].sets, [&](const NumberAssignment& set) {
						return std::ranges::contains(missions, set.first, &QuestMission::number);
					});
					const auto mission = mission_of.find(step);
					if (walks_.also_possible.contains(step) && !sets_mission) {
						put(step, {.kind = Section::Kind::Possible});
					} else if (mission != mission_of.end()) {
						put(step, {.kind = Section::Kind::Mission, .index = mission->second});
					} else {
						put(step, {.kind = Section::Kind::Others});
					}
				}
			}

			[[nodiscard]] FlowRow rowOf(const Section& section) const {
				switch (section.kind) {
					case Section::Kind::Row:
						return {.row = section.index, .name = RowTitle(quest_.rows[section.index]), .lanes = {}};
					case Section::Kind::Mission:
						return {
							.row = std::nullopt,
							.name = book_.quest_files.quests[*quest_.file].log->missions[section.index].name,
							.lanes = {}
						};
					case Section::Kind::Others:
						return {.row = std::nullopt, .name = "Other steps", .lanes = {}, .folds = true};
					case Section::Kind::Possible:
						return {.row = std::nullopt, .name = "Also possible", .lanes = {}, .folds = true};
				}
				return {};
			}

			Shelf& shelfFor(const Section& section) {
				const auto known = std::ranges::find(flow_, section, &Shelf::section);
				return known != flow_.end() ? *known : flow_.emplace_back(Shelf{.section = section, .row = rowOf(section), .given = {}});
			}

			void addWalk(const Walk& walk) {
				std::vector<Section> order;
				std::map<Section, std::vector<const WalkedMove*>> news;
				Shown content;
				for (const WalkedMove& move : walk.moves) {
					const Shown one = contentOf(move);
					content.insert_range(one);
					if (std::ranges::includes(shown_, one)) {
						continue;
					}
					const Section& section = section_of_.at(move.step);
					std::vector<const WalkedMove*>& moves = news[section];
					if (moves.empty()) {
						order.push_back(section);
					}
					moves.push_back(&move);
				}
				shown_.merge(content);
				const std::string given = GivenText(book_, walk.given, item_name_);
				for (const Section& section : order) {
					Shelf& shelf = shelfFor(section);
					if (section.kind == Section::Kind::Others) {
						addLoose(shelf.row.lanes, given, boxesOf(news[section]));
						continue;
					}
					// The lane before says already what is needed.
					const bool other_way = !shelf.row.lanes.empty() && (given.empty() || given == shelf.given);
					shelf.row.lanes.push_back({.label = other_way ? "or" : given, .boxes = boxesOf(news[section])});
					shelf.given = given;
				}
			}

			/// Loose steps have nothing to do with each other, so it does not matter which walk showed them.
			static void addLoose(std::vector<FlowLane>& lanes, const std::string& given, std::vector<FlowBox> boxes) {
				auto lane = std::ranges::find(lanes, given, &FlowLane::label);
				if (lane == lanes.end()) {
					lane = lanes.insert(lanes.end(), FlowLane{.label = given, .boxes = {}, .ordered = false});
				}
				lane->boxes.append_range(std::move(boxes));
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
						.picture = pictureOf(book_, book_.steps[move.step]),
						.times = static_cast<uint32_t>(same.size()),
						.title = StepTitle(book_, move.step, item_name_),
						.line = SaidText(move),
						.effect = EffectText(same, item_name_),
						.beside = left && std::ranges::contains(left->possible, move.step),
						.reached = true,
						.certain = book_.steps[move.step].isCertain() && std::ranges::all_of(same, &WalkedMove::certain),
					});
					left = &move;
					i = end;
				}
				return boxes;
			}

			/// The steps of no walk stand at the end of their rows.
			void addOthers() {
				for (const auto& [section, steps] : steps_of_) {
					FlowLane not_reached{.label = NOT_REACHED, .boxes = {}, .ordered = false};
					FlowLane stopped{.label = "search stopped", .boxes = {}, .ordered = false};
					FlowLane possible{
						.label = section.kind == Section::Kind::Possible ? "" : "also possible",
						.boxes = {},
						.ordered = false
					};
					FlowLane computed{.label = "see script", .boxes = {}, .ordered = false};
					FlowLane scripted{.label = "done by a script", .boxes = {}, .ordered = false};
					for (const uint32_t step : steps) {
						if (shown_.contains({step, 0, std::nullopt})) {
							continue;
						}
						if (const auto move = walks_.also_possible.find(step); move != walks_.also_possible.end()) {
							possible.boxes.push_back(boxOf(move->second));
						} else if (IsComputed(book_.steps[step])) {
							computed.boxes.push_back(boxOf(step));
						} else if (IsLeftToScript(book_.quest_files, book_.steps[step])) {
							scripted.boxes.push_back(boxOf(step));
						} else {
							const bool sure = walks_.complete || walks_.out_of_reach.contains(step);
							(sure ? not_reached : stopped).boxes.push_back(boxOf(step));
						}
					}
					for (FlowLane* lane : {&computed, &scripted, &possible, &stopped, &not_reached}) {
						if (!lane->boxes.empty()) {
							shelfFor(section).row.lanes.push_back(std::move(*lane));
						}
					}
				}
			}

			[[nodiscard]] FlowBox boxOf(const Move& move) const {
				FlowBox box = boxOf(move.step);
				box.line = SaidText(move);
				box.effect = ResultText(move, item_name_);
				box.reached = true;
				box.certain = move.certain;
				return box;
			}

			[[nodiscard]] FlowBox boxOf(uint32_t index) const {
				const Step& step = book_.steps[index];
				const bool in_script = IsComputed(step) || IsLeftToScript(book_.quest_files, step);
				return {
					.step = index,
					.picture = pictureOf(book_, step),
					.times = 1,
					.title = StepTitle(book_, index, item_name_),
					.line = {},
					.effect = effectsOf(book_, index, item_name_),
					.beside = false,
					.reached = in_script,
					.certain = step.isCertain() && !in_script,
				};
			}
		};

	} // namespace

	std::vector<FlowRow> BuildFlow(const QuestBook& book, const Quest& quest, const QuestWalks& walks, const ItemName& item_name) {
		return FlowBuilder(book, quest, walks, item_name).build();
	}

	void MarkFlow(std::span<FlowRow> rows, const QuestPlay& play) {
		std::set<uint32_t> possible;
		for (const Move& move : play.possible()) {
			possible.insert(move.step);
		}
		for (FlowRow& row : rows) {
			for (FlowLane& lane : row.lanes) {
				for (FlowBox& box : lane.boxes) {
					box.done = play.timesDone(box.step);
					box.mark = possible.contains(box.step) ? PlayMark::Possible : box.done > 0 ? PlayMark::Done : PlayMark::Waiting;
				}
			}
		}
	}

	std::string TitleOf(const FlowRow& row) {
		if (!row.folds) {
			return row.name;
		}
		// A step can have several boxes.
		std::set<uint32_t> steps;
		std::set<uint32_t> not_reached;
		std::set<uint32_t> possible;
		for (const FlowLane& lane : row.lanes) {
			for (const FlowBox& box : lane.boxes) {
				steps.insert(box.step);
				if (lane.label == NOT_REACHED) {
					not_reached.insert(box.step);
				}
				if (box.mark == PlayMark::Possible) {
					possible.insert(box.step);
				}
			}
		}
		std::string title = std::format("{} ({}", row.name, steps.size());
		if (!not_reached.empty()) {
			title += std::format(", {} {}", not_reached.size(), NOT_REACHED);
		}
		if (!possible.empty()) {
			title += std::format(", {} possible", possible.size());
		}
		return title + ")";
	}

	std::vector<FlowRow> SingleChests(const QuestBook& book, const ItemName& item_name) {
		if (book.single_chests.empty()) {
			return {};
		}
		FlowLane lane{.label = {}, .boxes = {}, .ordered = false};
		for (const uint32_t step : book.single_chests) {
			lane.boxes.push_back({
				.step = step,
				.picture = pictureOf(book, book.steps[step]),
				.times = 1,
				.title = StepTitle(book, step, item_name),
				.line = {},
				.effect = effectsOf(book, step, item_name),
				.beside = false,
				.reached = true,
				.certain = book.steps[step].isCertain(),
			});
		}
		return {{.row = std::nullopt, .name = "Single chests", .lanes = {std::move(lane)}}};
	}

	FlowPicture LayOutFlow(std::span<const FlowRow> rows, float width, const FlowSizes& sizes) {
		FlowPicture picture;
		const float right = width - sizes.margin;
		float y = sizes.margin;
		for (size_t row = 0; row < rows.size(); ++row) {
			y += row > 0 ? sizes.row_gap : 0;
			picture.row_tops.push_back(y);
			y += sizes.title_height;
			for (size_t lane = 0; !rows[row].folded && lane < rows[row].lanes.size(); ++lane) {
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

	std::optional<size_t> RowAt(const FlowPicture& picture, float y) {
		if (picture.row_tops.empty() || y < 0 || y > picture.height) {
			return std::nullopt;
		}
		const auto below = std::ranges::upper_bound(picture.row_tops, y);
		return below == picture.row_tops.begin() ? 0 : static_cast<size_t>(below - picture.row_tops.begin()) - 1;
	}

	std::optional<size_t> TitleAt(const FlowPicture& picture, float y, const FlowSizes& sizes) {
		const std::optional<size_t> row = RowAt(picture, y);
		const bool on_title = row && y >= picture.row_tops[*row] && y < picture.row_tops[*row] + sizes.title_height;
		return on_title ? row : std::nullopt;
	}

	size_t NextBox(const FlowPicture& picture, size_t from, Direction direction) {
		const std::vector<FlowArea>& boxes = picture.boxes;
		if (direction == Direction::Left) {
			return from == 0 ? from : from - 1;
		}
		if (direction == Direction::Right) {
			return std::min(from + 1, boxes.size() - 1);
		}
		// Up or down: the nearest box of the nearest line.
		const auto distance
			= [&](size_t box) { return std::pair(std::abs(boxes[box].y - boxes[from].y), std::abs(boxes[box].x - boxes[from].x)); };
		size_t next = from;
		for (size_t box = 0; box < boxes.size(); ++box) {
			const bool there = direction == Direction::Down ? boxes[box].y > boxes[from].y : boxes[box].y < boxes[from].y;
			if (there && (next == from || distance(box) < distance(next))) {
				next = box;
			}
		}
		return next;
	}

} // namespace rme::quest
