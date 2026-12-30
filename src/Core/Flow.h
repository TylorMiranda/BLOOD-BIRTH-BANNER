#pragma once

#include "Core/Identity.h"

#include <array>
#include <string_view>

// The menu's behaviour, without any drawing. Moving the highlight previews an option,
// Accept takes it. Nothing is highlighted at first except what the character's race decides.
namespace BBB::Core
{
	using namespace std::string_view_literals;

	enum class Step
	{
		kSpecies,
		kFirstBlood,
		kSecondBlood,
		kBirthplace,
		kBirthdate,
		kBanner,
		kBackground,
		kReview,
		kTotal
	};

	class Flow
	{
	public:
		enum class Result
		{
			kNothing,
			kChanged,
			kConfirm,          // the player answered; the choices are complete
			kChangeCharacter,  // reopen character creation
			kLater             // backed out of the first screen
		};

		struct Row
		{
			std::string label;
			std::string side;
		};

		Flow(const Catalog& a_catalog, std::string a_race, std::string a_raceName) :
			_catalog(std::addressof(a_catalog))
		{
			_pick.fill(-1);
			SetRace(std::move(a_race), std::move(a_raceName));
		}

		// Called when the menu opens again, because the player may have changed their character.
		void SetRace(std::string a_race, std::string a_raceName)
		{
			const bool same = !_race.empty() && SameEditorID(_race, a_race);
			_race = std::move(a_race);
			_raceName = std::move(a_raceName);
			_asking.clear();
			if (same) {
				return;
			}
			_step = Step::kSpecies;
			At(Step::kFirstBlood) = At(Step::kSecondBlood) = -1;
			const auto own = _catalog->BloodlinesOf(_race);
			At(Step::kSpecies) = own.empty() ? -1 : IndexOf(_catalog->species, own.front()->species);
			PresetBlood();
		}

		[[nodiscard]] bool               IsUsable() const { return !_catalog->BloodlinesOf(_race).empty(); }
		[[nodiscard]] Step               CurrentStep() const { return _step; }
		[[nodiscard]] int                Highlight() const { return At(_step); }
		[[nodiscard]] const std::string& RaceName() const { return _raceName; }
		[[nodiscard]] const std::string& Asking() const { return _asking; }  // set while the mismatch question is up
		[[nodiscard]] int                AskingButton() const { return _button; }
		[[nodiscard]] int                DateField() const { return _field; }
		[[nodiscard]] Date               Birthdate() const { return _date; }

		// 0 to 6: species, bloodline, birthplace, birthdate, banner, background, review.
		[[nodiscard]] int Position() const
		{
			const auto i = static_cast<int>(_step);
			return i <= 1 ? i : i - 1;
		}

		[[nodiscard]] std::string_view Question() const
		{
			constexpr std::array questions{ "What are you?"sv, "Whose blood do you carry?"sv, "Whose blood do you carry?"sv, "Where did you come from?"sv,
				"When were you born?"sv, "To whom do you owe allegiance?"sv, "Who were you?"sv, "This is who you were."sv };
			return questions[static_cast<std::size_t>(_step)];
		}

		[[nodiscard]] bool HasGroups() const { return Options() != nullptr; }

		[[nodiscard]] std::vector<std::string> Groups() const
		{
			std::vector<std::string> groups;
			if (const auto* options = Options()) {
				for (const auto& o : *options) {
					if (std::ranges::find(groups, o.group) == groups.end()) {
						groups.push_back(o.group);
					}
				}
			}
			return groups;
		}

		[[nodiscard]] int Group() const { return _group[static_cast<std::size_t>(_step)]; }

		// The heading above the list: a group's name, or which blood is being chosen.
		[[nodiscard]] std::string Heading() const
		{
			if (_step == Step::kFirstBlood) {
				return "First blood";
			}
			if (_step == Step::kSecondBlood) {
				return "Second blood (optional)";
			}
			const auto groups = Groups();
			return groups.empty() ? std::string{} : groups[static_cast<std::size_t>(Group())] + ", " + std::to_string(Group() + 1) + " of " + std::to_string(groups.size());
		}

		[[nodiscard]] std::vector<Row> Rows() const
		{
			std::vector<Row> rows;
			switch (_step) {
			case Step::kSpecies:
				for (const auto& s : _catalog->species) {
					rows.push_back({ s.name, IsOwnSpecies(s.id) ? "your character" : "" });
				}
				break;
			case Step::kFirstBlood:
				for (const auto* b : FirstBloods()) {
					rows.push_back({ b->name, SameEditorID(b->race, _race) ? "your character" : "" });
				}
				break;
			case Step::kSecondBlood:
				rows.push_back({ "None, pure blood", "100%" });
				for (const auto* b : SecondBloods()) {
					rows.push_back({ b->name, "50%" });
				}
				break;
			default:
				for (const auto* o : InGroup(_step)) {
					rows.push_back({ o->name, o->region });
				}
			}
			return rows;
		}

		// The option a step has now, highlighted or already taken. Null if none.
		[[nodiscard]] const Species* PickedSpecies() const
		{
			const auto i = At(Step::kSpecies);
			return i < 0 ? nullptr : std::addressof(_catalog->species[static_cast<std::size_t>(i)]);
		}

		[[nodiscard]] const Bloodline* PickedFirst() const { return Pick(FirstBloods(), At(Step::kFirstBlood)); }
		[[nodiscard]] const Bloodline* PickedSecond() const { return Pick(SecondBloods(), At(Step::kSecondBlood) - 1); }
		[[nodiscard]] const Option*    PickedOption(Step a_step) const { return Pick(InGroup(a_step), At(a_step)); }

		[[nodiscard]] Choices GetChoices() const
		{
			Choices     c;
			const auto  id = [](const auto* a_entry) { return a_entry ? a_entry->id : std::string{}; };
			c.species = id(PickedSpecies());
			if (const auto* first = PickedFirst()) {
				c.bloodlines.push_back(first->id);
			}
			if (const auto* second = PickedSecond()) {
				c.bloodlines.push_back(second->id);
			}
			c.birthplace = id(PickedOption(Step::kBirthplace));
			c.birthdate = _date;
			c.banner = id(PickedOption(Step::kBanner));
			c.background = id(PickedOption(Step::kBackground));
			return c;
		}

		// Whether Accept does something here.
		[[nodiscard]] bool CanContinue() const
		{
			return _step == Step::kReview || (_step == Step::kBirthdate ? _dateSet : Highlight() >= 0);
		}

		Result Vertical(int a_by)
		{
			if (!_asking.empty() || _step == Step::kReview) {
				return Result::kNothing;
			}
			if (_step == Step::kBirthdate) {
				_field = (_field + a_by + 3) % 3;
				return Result::kChanged;
			}
			const auto count = static_cast<int>(Rows().size());
			if (count == 0) {
				return Result::kNothing;
			}
			auto& at = At(_step);
			at = at < 0 ? (a_by > 0 ? 0 : count - 1) : (at + a_by + count) % count;
			ForgetAfter();
			return Result::kChanged;
		}

		Result Horizontal(int a_by)
		{
			if (!_asking.empty()) {
				_button = 1 - _button;
				return Result::kChanged;
			}
			if (_step == Step::kBirthdate) {
				MoveDate(a_by);
				return Result::kChanged;
			}
			const auto count = static_cast<int>(Groups().size());
			if (count < 2) {
				return Result::kNothing;
			}
			auto& group = _group[static_cast<std::size_t>(_step)];
			group = (group + a_by + count) % count;
			At(_step) = -1;
			return Result::kChanged;
		}

		// Highlights a row directly, for the mouse.
		Result Select(int a_row)
		{
			if (!_asking.empty() || _step == Step::kBirthdate || _step == Step::kReview || a_row < 0 || a_row >= static_cast<int>(Rows().size())) {
				return Result::kNothing;
			}
			At(_step) = a_row;
			ForgetAfter();
			return Result::kChanged;
		}

		Result SelectField(int a_field)
		{
			_field = std::clamp(a_field, 0, 2);
			return Result::kChanged;
		}

		Result SelectButton(int a_button)
		{
			_button = a_button;
			return Accept();
		}

		Result Accept()
		{
			if (!_asking.empty()) {
				_asking.clear();
				if (_button == 0) {
					return Result::kChangeCharacter;
				}
				// They keep their character, so the highlight goes back to it.
				if (_step == Step::kSpecies) {
					const auto own = _catalog->BloodlinesOf(_race);
					At(Step::kSpecies) = own.empty() ? -1 : IndexOf(_catalog->species, own.front()->species);
				}
				PresetBlood();
				return Result::kChanged;
			}
			if (!CanContinue()) {
				return Result::kNothing;
			}
			if (_step == Step::kReview) {
				return Result::kConfirm;
			}
			if (_step == Step::kSpecies && !IsOwnSpecies(PickedSpecies()->id)) {
				return Ask(PickedSpecies()->name);
			}
			if (_step == Step::kFirstBlood && !SameEditorID(PickedFirst()->race, _race)) {
				return Ask(PickedFirst()->name);
			}
			Move(1);
			return Result::kChanged;
		}

		Result Back()
		{
			if (!_asking.empty()) {
				_button = 1;
				return Accept();
			}
			if (_step == Step::kSpecies) {
				return Result::kLater;
			}
			Move(-1);
			return Result::kChanged;
		}

	private:
		[[nodiscard]] int&       At(Step a_step) { return _pick[static_cast<std::size_t>(a_step)]; }
		[[nodiscard]] const int& At(Step a_step) const { return _pick[static_cast<std::size_t>(a_step)]; }

		template <class T>
		[[nodiscard]] static int IndexOf(const std::vector<T>& a_list, std::string_view a_id)
		{
			const auto it = std::ranges::find(a_list, a_id, &T::id);
			return it == a_list.end() ? -1 : static_cast<int>(it - a_list.begin());
		}

		template <class T>
		[[nodiscard]] static const T* Pick(const std::vector<const T*>& a_list, int a_index)
		{
			return a_index >= 0 && a_index < static_cast<int>(a_list.size()) ? a_list[static_cast<std::size_t>(a_index)] : nullptr;
		}

		[[nodiscard]] const std::vector<Option>* OptionsOf(Step a_step) const
		{
			switch (a_step) {
			case Step::kBirthplace:
				return std::addressof(_catalog->birthplaces);
			case Step::kBanner:
				return std::addressof(_catalog->banners);
			case Step::kBackground:
				return std::addressof(_catalog->backgrounds);
			default:
				return nullptr;
			}
		}

		[[nodiscard]] const std::vector<Option>* Options() const { return OptionsOf(_step); }

		[[nodiscard]] std::vector<const Option*> InGroup(Step a_step) const
		{
			std::vector<const Option*> result;
			const auto*                options = OptionsOf(a_step);
			if (!options) {
				return result;
			}
			std::vector<std::string_view> groups;
			const auto                    wanted = static_cast<std::size_t>(_group[static_cast<std::size_t>(a_step)]);
			for (const auto& o : *options) {
				auto it = std::ranges::find(groups, o.group);
				if (it == groups.end()) {
					groups.push_back(o.group);
					it = groups.end() - 1;
				}
				if (static_cast<std::size_t>(it - groups.begin()) == wanted) {
					result.push_back(std::addressof(o));
				}
			}
			return result;
		}

		[[nodiscard]] bool IsOwnSpecies(std::string_view a_species) const
		{
			return std::ranges::any_of(_catalog->bloodlines, [&](const Bloodline& b) { return b.species == a_species && SameEditorID(b.race, _race); });
		}

		[[nodiscard]] std::vector<const Bloodline*> FirstBloods() const
		{
			std::vector<const Bloodline*> result;
			if (const auto* species = PickedSpecies()) {
				for (const auto& b : _catalog->bloodlines) {
					if (b.species == species->id) {
						result.push_back(std::addressof(b));
					}
				}
			}
			return result;
		}

		[[nodiscard]] std::vector<const Bloodline*> SecondBloods() const
		{
			std::vector<const Bloodline*> result;
			const auto*                   species = PickedSpecies();
			const auto*                   first = PickedFirst();
			if (species && first) {
				for (const auto& b : _catalog->bloodlines) {
					if (std::addressof(b) != first && std::ranges::find(species->mixesWith, b.species) != species->mixesWith.end()) {
						result.push_back(std::addressof(b));
					}
				}
			}
			return result;
		}

		// If the race leaves one possible first bloodline, it is highlighted already.
		void PresetBlood()
		{
			const auto bloods = FirstBloods();
			int        only = -1;
			int        count = 0;
			for (std::size_t i = 0; i < bloods.size(); ++i) {
				if (SameEditorID(bloods[i]->race, _race)) {
					only = static_cast<int>(i);
					++count;
				}
			}
			At(Step::kFirstBlood) = count == 1 ? only : -1;
			At(Step::kSecondBlood) = -1;
		}

		// A new species or first blood makes the later blood choices invalid.
		void ForgetAfter()
		{
			if (_step == Step::kSpecies) {
				PresetBlood();
			} else if (_step == Step::kFirstBlood) {
				At(Step::kSecondBlood) = -1;
			}
		}

		void Move(int a_by)
		{
			_step = static_cast<Step>(static_cast<int>(_step) + a_by);
			if (_step == Step::kSecondBlood && SecondBloods().empty()) {
				_step = static_cast<Step>(static_cast<int>(_step) + a_by);
			}
		}

		Result Ask(const std::string& a_name)
		{
			_asking = a_name;
			_button = 1;  // keeping the character is the safe answer
			return Result::kChanged;
		}

		void MoveDate(int a_by)
		{
			_dateSet = true;
			auto date = _date;
			if (_field == 0) {
				date.month = static_cast<std::uint8_t>((date.month - 1 + a_by + 12) % 12 + 1);
			} else if (_field == 1) {
				const int days = kMonths[date.month - 1u].days;
				date.day = static_cast<std::uint8_t>((date.day - 1 + a_by + days) % days + 1);
			} else {
				date.year = static_cast<std::uint16_t>(std::clamp(date.year + a_by, static_cast<int>(kEarliestBirth.year), static_cast<int>(kLatestBirth.year)));
			}
			date.day = (std::min)(date.day, kMonths[date.month - 1u].days);
			_date = std::clamp(date, kEarliestBirth, kLatestBirth);
		}

		const Catalog*                                          _catalog;
		std::string                                             _race;
		std::string                                             _raceName;
		std::string                                             _asking;
		std::array<int, static_cast<std::size_t>(Step::kTotal)> _pick{};
		std::array<int, static_cast<std::size_t>(Step::kTotal)> _group{};
		Step                                                    _step{ Step::kSpecies };
		Date                                                    _date{ 171, 1, 1 };
		int                                                     _field{ 0 };
		int                                                     _button{ 1 };
		bool                                                    _dateSet{ false };
	};
}
