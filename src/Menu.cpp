#include "Menu.h"

#include "Core/Flow.h"
#include "Data.h"
#include "Look.h"
#include "Storage.h"

#include <cmath>

// Drawn with the game's own menu system, so the font, the window panel and the button icons
// are whatever the installed UI mods supply. Nothing here is specific to one UI mod except the
// first entry of the panel search, which covers mods built on Dear Diary's file layout.
namespace BBB::Menu
{
	namespace
	{
		using Core::Flow;
		using Core::Step;

		constexpr auto kName = "BloodBirthBannerMenu"sv;
		constexpr auto kShell = "bloodbirthbanner"sv;
		constexpr auto kShellWithIcons = "bloodbirthbanner_art"sv;
		constexpr auto kDearDiaryPanel = "deardiary_dm/messagebox/messagebox_BG.swf"sv;

		// The window is laid out 900 units high and as wide as its shape needs, then scaled to the screen.
		constexpr double kHeight = 900;

		// Answers survive reopening character creation, and nothing else.
		std::optional<Flow> flow;
		bool                changeCharacter = false;

		[[nodiscard]] bool Exists(const std::string& a_path)
		{
			RE::BSResourceNiBinaryStream stream{ a_path };
			return stream.good();
		}

		struct Palette
		{
			std::uint32_t text;
			std::uint32_t dim;
			std::uint32_t mark;      // the highlighted row
			double        markAlpha;
			std::uint32_t markText;
			std::uint32_t accent;
		};
		constexpr Palette kOwn{ 0xEAE2D0, 0xAEB5B2, 0xE0B65A, 100, 0x1A1406, 0xE0B65A };
		constexpr Palette kBorrowed{ 0xFFFFFF, 0xB4B4B4, 0xFFFFFF, 20, 0xFFFFFF, 0xFFFFFF };

		// A movie clip with the drawing calls the menu needs.
		class Clip
		{
		public:
			Clip() = default;
			explicit Clip(RE::GFxValue a_value) :
				_clip(std::move(a_value)) {}

			[[nodiscard]] bool          Valid() const { return _clip.IsDisplayObject(); }
			[[nodiscard]] RE::GFxValue& Value() { return _clip; }

			void Set(const char* a_name, double a_value) { _clip.SetMember(a_name, RE::GFxValue{ a_value }); }
			void Set(const char* a_name, bool a_value) { _clip.SetMember(a_name, RE::GFxValue{ a_value }); }

			[[nodiscard]] double Get(const char* a_name) const
			{
				RE::GFxValue value;
				return _clip.GetMember(a_name, std::addressof(value)) && value.IsNumber() ? value.GetNumber() : 0;
			}

			[[nodiscard]] Clip Child(const char* a_name) const
			{
				RE::GFxValue value;
				_clip.GetMember(a_name, std::addressof(value));
				return Clip{ std::move(value) };
			}

			Clip Empty()
			{
				RE::GFxValue child;
				const auto   name = "c" + std::to_string(_next);
				_clip.CreateEmptyMovieClip(std::addressof(child), name.c_str(), _next++);
				return Clip{ std::move(child) };
			}

			Clip Attach(const char* a_symbol)
			{
				RE::GFxValue child;
				const auto   name = "c" + std::to_string(_next);
				_clip.AttachMovie(std::addressof(child), a_symbol, name.c_str(), _next++);
				return Clip{ std::move(child) };
			}

			template <class... Args>
			void Call(const char* a_name, Args... a_args)
			{
				if constexpr (sizeof...(Args) == 0) {
					_clip.Invoke(a_name);
				} else {
					const std::array<RE::GFxValue, sizeof...(Args)> args{ RE::GFxValue{ a_args }... };
					_clip.Invoke(a_name, nullptr, args.data(), args.size());
				}
			}

			void Rect(double a_x, double a_y, double a_w, double a_h, std::uint32_t a_colour, double a_alpha = 100)
			{
				Call("beginFill", static_cast<double>(a_colour), a_alpha);
				Path({ a_x, a_y, a_x + a_w, a_y, a_x + a_w, a_y + a_h, a_x, a_y + a_h, a_x, a_y });
				Call("endFill");
			}

			void Fill(const std::vector<std::vector<double>>& a_paths, std::uint32_t a_colour, double a_alpha = 100)
			{
				Call("beginFill", static_cast<double>(a_colour), a_alpha);
				for (const auto& path : a_paths) {
					Path(path);
				}
				Call("endFill");
			}

			void Line(const std::vector<std::vector<double>>& a_paths, double a_width, std::uint32_t a_colour, double a_alpha = 100)
			{
				Call("lineStyle", a_width, static_cast<double>(a_colour), a_alpha);
				for (const auto& path : a_paths) {
					Path(path);
				}
				_clip.Invoke("lineStyle");  // no arguments turns the line off
			}

		private:
			void Path(const std::vector<double>& a_points)
			{
				for (std::size_t i = 0; i + 1 < a_points.size(); i += 2) {
					Call(i == 0 ? "moveTo" : "lineTo", a_points[i], a_points[i + 1]);
				}
			}

			RE::GFxValue _clip;
			std::int32_t _next{ 1 };
		};

		enum class Hit
		{
			kRow,
			kPreviousGroup,
			kNextGroup,
			kField,
			kEarlier,
			kLater,
			kAccept,
			kBack,
			kButton
		};

		struct Area
		{
			double x, y, w, h;
			Hit    what;
			int    index;
		};

		class View :
			public RE::IMenu,
			public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			View()
			{
				using Flag = RE::UI_MENU_FLAGS;
				menuFlags.set(Flag::kPausesGame, Flag::kUsesCursor, Flag::kUsesMenuContext, Flag::kModal, Flag::kDisablePauseMenu, Flag::kUpdateUsesCursor);
				inputContext = Context::kMenuMode;
				depthPriority = RE::UI_DEPTH_PRIORITY::kPauseMenu;

				_icons = Exists("Interface/skyui/buttonart.swf");
				auto*      loader = RE::BSScaleformManager::GetSingleton();
				const auto setup = [](RE::GFxMovieDef*) {};
				bool       loaded = loader->LoadMovieEx(this, _icons ? kShellWithIcons : kShell, RE::GFxMovieView::ScaleModeType::kNoScale, 0.0F, setup);
				if (!loaded && _icons) {
					_icons = false;
					loaded = loader->LoadMovieEx(this, kShell, RE::GFxMovieView::ScaleModeType::kNoScale, 0.0F, setup);
				}
				if (!loaded || !uiMovie) {
					REX::ERROR("The menu's base file did not load");
					return;
				}
				uiMovie->SetViewScaleMode(RE::GFxMovieView::ScaleModeType::kNoScale);

				RE::GFxValue root;
				uiMovie->GetVariable(std::addressof(root), "_root");
				_root = Clip{ std::move(root) };
				if (auto* input = RE::BSInputDeviceManager::GetSingleton()) {
					input->AddEventSink(this);
					_gamepad = input->IsGamepadEnabled();
				}
				Layout();
				StartPanel();
				_dirty = true;
			}

			~View() override
			{
				if (auto* input = RE::BSInputDeviceManager::GetSingleton()) {
					input->RemoveEventSink(this);
				}
			}

			static RE::IMenu* Create() { return new View(); }

			void AdvanceMovie(float a_interval, std::uint32_t a_time) override
			{
				if (!uiMovie || !_root.Valid() || !flow) {
					Close();  // never leave the player in front of an empty, paused screen
					return;
				}
				WaitForPanel(a_interval);
				if (_dirty) {
					_dirty = false;
					Draw();
				}
				RE::IMenu::AdvanceMovie(a_interval, a_time);
			}

			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				for (auto* event = a_events ? *a_events : nullptr; event && !_closing && flow; event = event->next) {
					const auto* button = event->AsButtonEvent();
					if (!button || !button->IsPressed()) {
						continue;
					}
					const bool gamepad = button->GetDevice() == RE::INPUT_DEVICE::kGamepad;
					if (gamepad != _gamepad) {
						_gamepad = gamepad;
						_dirty = true;
					}
					Press(*button);
				}
				return RE::BSEventNotifyControl::kContinue;
			}

		private:
			// Input

			void Press(const RE::ButtonEvent& a_button)
			{
				const auto id = a_button.GetIDCode();
				if (a_button.GetDevice() == RE::INPUT_DEVICE::kMouse) {
					if (id == 0 && a_button.IsDown()) {
						Click();
					} else if (id == 8 && a_button.IsDown()) {
						Handle(flow->Vertical(-1));
					} else if (id == 9 && a_button.IsDown()) {
						Handle(flow->Vertical(1));
					}
					return;
				}

				enum class Key
				{
					kNone,
					kUp,
					kDown,
					kLeft,
					kRight,
					kAccept,
					kBack
				} key = Key::kNone;
				if (a_button.GetDevice() == RE::INPUT_DEVICE::kKeyboard) {
					switch (id) {  // DirectInput scan codes
					case 200:
					case 17:
						key = Key::kUp;
						break;
					case 208:
					case 31:
						key = Key::kDown;
						break;
					case 203:
					case 30:
						key = Key::kLeft;
						break;
					case 205:
					case 32:
						key = Key::kRight;
						break;
					case 28:
					case 18:
					case 156:
						key = Key::kAccept;
						break;
					case 15:
					case 14:
						key = Key::kBack;
						break;
					default:
						break;
					}
				} else if (a_button.GetDevice() == RE::INPUT_DEVICE::kGamepad) {
					switch (id) {  // XInput
					case 0x0001:
						key = Key::kUp;
						break;
					case 0x0002:
						key = Key::kDown;
						break;
					case 0x0004:
					case 0x0100:
						key = Key::kLeft;
						break;
					case 0x0008:
					case 0x0200:
						key = Key::kRight;
						break;
					case 0x1000:
						key = Key::kAccept;
						break;
					case 0x2000:
						key = Key::kBack;
						break;
					default:
						break;
					}
				}
				if (key == Key::kNone) {
					return;
				}

				// Directions repeat while held. Accept and Back never do, so holding Enter cannot answer for anyone.
				if (a_button.IsDown()) {
					_repeat = 0.4F;
				} else if (key == Key::kAccept || key == Key::kBack || a_button.HeldDuration() < _repeat) {
					return;
				} else {
					_repeat = a_button.HeldDuration() + 0.07F;
				}

				switch (key) {
				case Key::kUp:
					Handle(flow->Vertical(-1));
					break;
				case Key::kDown:
					Handle(flow->Vertical(1));
					break;
				case Key::kLeft:
					Handle(flow->Horizontal(-1));
					break;
				case Key::kRight:
					Handle(flow->Horizontal(1));
					break;
				case Key::kAccept:
					Handle(flow->Accept());
					break;
				default:
					Handle(flow->Back());
				}
			}

			void Click()
			{
				RE::GFxValue x;
				RE::GFxValue y;
				uiMovie->GetVariable(std::addressof(x), "_root._xmouse");
				uiMovie->GetVariable(std::addressof(y), "_root._ymouse");
				if (!x.IsNumber() || !y.IsNumber()) {
					return;
				}
				const auto px = (x.GetNumber() - _x) / _scale;
				const auto py = (y.GetNumber() - _y) / _scale;
				for (const auto& a : _areas) {
					if (px < a.x || py < a.y || px >= a.x + a.w || py >= a.y + a.h) {
						continue;
					}
					switch (a.what) {
					case Hit::kRow:
						Handle(a.index == flow->Highlight() ? flow->Accept() : flow->Select(a.index));
						break;
					case Hit::kPreviousGroup:
						Handle(flow->Horizontal(-1));
						break;
					case Hit::kNextGroup:
						Handle(flow->Horizontal(1));
						break;
					case Hit::kField:
						Handle(flow->SelectField(a.index));
						break;
					case Hit::kEarlier:
						flow->SelectField(a.index);
						Handle(flow->Horizontal(-1));
						break;
					case Hit::kLater:
						flow->SelectField(a.index);
						Handle(flow->Horizontal(1));
						break;
					case Hit::kAccept:
						Handle(flow->Accept());
						break;
					case Hit::kBack:
						Handle(flow->Back());
						break;
					case Hit::kButton:
						Handle(flow->SelectButton(a.index));
						break;
					}
					return;
				}
			}

			void Handle(Flow::Result a_result)
			{
				switch (a_result) {
				case Flow::Result::kNothing:
					return;
				case Flow::Result::kChanged:
					RE::PlaySound("UIMenuFocus");
					_dirty = true;
					return;
				case Flow::Result::kConfirm:
					{
						const auto problems = Storage::Confirm(flow->GetChoices());
						for (const auto problem : problems) {
							REX::ERROR("The answers were refused: {}", Core::ToString(problem));
						}
						if (problems.empty()) {
							REX::INFO("Identity confirmed");
							RE::PlaySound("UIMenuOK");
						}
						break;
					}
				case Flow::Result::kChangeCharacter:
					changeCharacter = true;
					break;
				case Flow::Result::kLater:
					REX::INFO("Menu closed without an answer. It opens again after character creation, or with BBBMenu in the console.");
					break;
				}
				Close();
			}

			void Close()
			{
				if (!_closing) {
					_closing = true;
					RE::UIMessageQueue::GetSingleton()->AddMessage(kName, RE::UI_MESSAGE_TYPE::kHide, nullptr);
				}
			}

			// The window

			void Layout()
			{
				const auto   rect = uiMovie->GetVisibleFrameRect();
				const double sw = rect.right - rect.left;
				const double sh = rect.bottom - rect.top;
				// Two thirds of the screen's area. Larger on small screens so text stays readable, and never wider than 2.1 to 1.
				const auto part = (std::max)(std::sqrt(2.0 / 3.0), (std::min)(0.94, 760 / sh));
				_h = sh * part;
				_w = (std::min)(sw * part, _h * 2.1);
				_x = rect.left + (sw - _w) / 2;
				_y = rect.top + (sh - _h) / 2;
				_scale = _h / kHeight;
				_width = _w / _scale;
				_screen = { rect.left, rect.top, sw, sh };
				REX::INFO("Screen {}x{}, window {}x{}", sw, sh, _w, _h);
			}

			// Borrows the message box panel of the installed UI. Every full UI replacement restyles it.
			void StartPanel()
			{
				_back = _root.Empty();
				_panel = _root.Empty();
				_holder = _panel.Empty();
				_panel.Set("_visible", false);
				_whole = Exists("Interface/" + std::string(kDearDiaryPanel));
				_holder.Call("loadMovie", _whole ? kDearDiaryPanel.data() : "messagebox.swf");
				_waiting = true;
			}

			void WaitForPanel(float a_interval)
			{
				if (!_waiting) {
					return;
				}
				_waited += a_interval > 0 ? a_interval : 1.0F / 60.0F;

				Clip panel;
				if (_whole) {
					panel = _holder;
				} else {
					for (const auto* path : { "MessageMenu", "MessageBoxMenu", "" }) {
						auto       parent = *path ? _holder.Child(path) : _holder;
						const auto found = parent.Valid() ? parent.Child("Background_mc") : Clip{};
						if (found.Valid()) {
							HideOthers(parent);
							panel = found;
							break;
						}
					}
				}

				if (panel.Valid() && panel.Get("_width") > 1 && panel.Get("_height") > 1) {
					_waiting = false;
					_borrowed = true;
					panel.Set("_width", _w);
					panel.Set("_height", _h);
					Align(panel);
					_panel.Set("_visible", true);
					REX::INFO("Using the installed UI's panel ({})", _whole ? kDearDiaryPanel : "messagebox.swf"sv);
					_dirty = true;
				} else if (_waited > 2.0F) {
					_waiting = false;
					REX::WARN("The installed UI's panel could not be used, so the menu keeps its own");
				}
			}

			// Hides everything in the message box except its background.
			static void HideOthers(Clip& a_parent)
			{
				std::vector<std::string> names{ "MessageText", "Divider", "ButtonContainer", "MessageButtons" };
				a_parent.Value().VisitMembers([&](const char* a_name, const RE::GFxValue& a_value) {
					if (a_name && a_value.IsDisplayObject()) {
						names.emplace_back(a_name);
					}
				});
				for (const auto& name : names) {
					if (name == "Background_mc" || name.starts_with('_')) {
						continue;
					}
					if (auto child = a_parent.Child(name.c_str()); child.Valid()) {
						child.Set("_visible", false);
					}
				}
			}

			// A clip's origin can be anywhere in it, so place it by its real edges.
			void Align(Clip& a_panel)
			{
				RE::GFxValue       bounds;
				const RE::GFxValue target = _root.Value();
				if (!a_panel.Value().Invoke("getBounds", std::addressof(bounds), std::addressof(target), 1) || !bounds.IsObject()) {
					return;
				}
				RE::GFxValue left;
				RE::GFxValue top;
				bounds.GetMember("xMin", std::addressof(left));
				bounds.GetMember("yMin", std::addressof(top));
				if (left.IsNumber() && top.IsNumber()) {
					_panel.Set("_x", _x - left.GetNumber());
					_panel.Set("_y", _y - top.GetNumber());
				}
			}

			// Text

			double Text(Clip& a_on, std::string_view a_text, double a_x, double a_y, double a_size, std::uint32_t a_colour, double a_max = 0, double a_align = 0)
			{
				auto line = a_on.Attach("BBBLine");
				auto field = line.Child("t");
				if (!field.Valid()) {
					return 0;
				}
				auto scale = a_size / 20;
				field.Set("_width", 1600.0);
				field.Value().SetText(std::string(a_text).c_str());
				field.Set("textColor", static_cast<double>(a_colour));
				const auto natural = field.Get("textWidth") + 4;
				if (a_max > 0 && natural * scale > a_max) {
					scale = a_max / natural;  // long names from mods shrink instead of overlapping
				}
				line.Set("_xscale", scale * 100);
				line.Set("_yscale", scale * 100);
				line.Set("_x", a_x - natural * scale * a_align);
				line.Set("_y", a_y);
				return natural * scale;
			}

			// Wraps, and returns the height used.
			double Paragraph(Clip& a_on, std::string_view a_text, double a_x, double a_y, double a_width, double a_size, std::uint32_t a_colour)
			{
				auto block = a_on.Attach("BBBText");
				auto field = block.Child("t");
				if (!field.Valid()) {
					return 0;
				}
				const auto scale = a_size / 20;
				field.Set("_width", a_width / scale);
				field.Set("_height", 600.0);
				field.Value().SetText(std::string(a_text).c_str());
				field.Set("textColor", static_cast<double>(a_colour));
				block.Set("_xscale", scale * 100);
				block.Set("_yscale", scale * 100);
				block.Set("_x", a_x);
				block.Set("_y", a_y);
				return (field.Get("textHeight") + 6) * scale;
			}

			// A button's icon from the installed UI, or its name. Returns the width used.
			double Key(Clip& a_on, double a_x, double a_y, std::uint32_t a_keyboard, std::uint32_t a_pad, std::string_view a_name, std::string_view a_padName)
			{
				if (_icons) {
					auto icon = a_on.Attach("BBBButton");
					if (icon.Valid()) {
						icon.Call("gotoAndStop", static_cast<double>(_gamepad ? a_pad : a_keyboard));
						if (const auto height = icon.Get("_height"); height > 1) {
							const auto scale = 36 / height * 100;
							icon.Set("_xscale", scale);
							icon.Set("_yscale", scale);
							icon.Set("_x", a_x);
							icon.Set("_y", a_y - 3);
							return icon.Get("_width");
						}
						icon.Set("_visible", false);
					}
				}
				return Text(a_on, "[" + std::string(_gamepad ? a_padName : a_name) + "]", a_x, a_y, 21, _colours.dim);
			}

			// Pictures

			struct Picture
			{
				double width;
				double height;
			};

			static std::optional<Picture> FindArt(const std::string& a_name)
			{
				RE::BSResourceNiBinaryStream stream{ "Interface/BloodBirthBanner/art/" + a_name + ".dds" };
				std::array<std::uint32_t, 5> header{};
				if (!stream.good() || !stream.read(header.data(), 5) || header[0] != 0x20534444 || header[3] == 0 || header[4] == 0) {
					return std::nullopt;
				}
				return Picture{ static_cast<double>(header[4]), static_cast<double>(header[3]) };
			}

			// The artwork for a name if there is any, else its placeholder shape. Fits a box w wide.
			bool Draw(Clip& a_on, const std::string& a_art, const std::string& a_shape, double a_x, double a_y, double a_w, double a_h)
			{
				if (const auto art = FindArt(a_art)) {
					auto frame = a_on.Empty();
					frame.Empty().Call("loadMovie", ("BloodBirthBanner/art/" + a_art + ".dds").c_str());
					frame.Set("_x", a_x);
					frame.Set("_y", a_y);
					frame.Set("_xscale", a_w / art->width * 100);
					frame.Set("_yscale", a_h / art->height * 100);
					return true;
				}
				const auto* shape = Look::FindShape(a_shape);
				if (!shape) {
					return false;
				}
				auto       clip = a_on.Empty();
				const auto scale = a_w / shape->box[2];
				if (!shape->fill.empty()) {
					clip.Fill(shape->fill, kCream);
				}
				if (!shape->line.empty()) {
					clip.Line(shape->line, shape->width, kCream);
				}
				clip.Set("_xscale", scale * 100);
				clip.Set("_yscale", scale * 100);
				clip.Set("_x", a_x - shape->box[0] * scale);
				clip.Set("_y", a_y - shape->box[1] * scale);
				return true;
			}

			// One half of the cloth, or the whole of it, cut to the standard's outline.
			void Cloth(Clip& a_on, const std::string& a_blood, double a_left, double a_right)
			{
				const auto                       tail = [](double a_x) { return a_x <= 210 ? 890 - (a_x - 30) / 2 : 800 + (a_x - 210) / 2; };
				std::vector<double>              edge{ a_left, 76, a_right, 76, a_right, tail(a_right) };
				if (a_left < 210 && a_right > 210) {
					edge.insert(edge.end(), { 210, 800 });
				}
				edge.insert(edge.end(), { a_left, tail(a_left), a_left, 76 });

				const auto name = "bloodline/" + Look::Slug(a_blood);
				const bool modded = a_blood.find('|') != std::string::npos;
				const auto file = modded && !FindArt(name) ? "bloodline/other"s : name;
				auto       fill = a_on.Empty();
				fill.Fill({ edge }, Look::Cloth(a_blood));
				if (FindArt(file)) {
					auto picture = a_on.Empty();
					Draw(picture, file, "", 30, 76, 360, 814);
					auto mask = a_on.Empty();
					mask.Fill({ edge }, 0);
					const RE::GFxValue value = mask.Value();
					picture.Value().Invoke("setMask", nullptr, std::addressof(value), 1);
				}
			}

			[[nodiscard]] static std::string SpeciesArt(const Core::Species& a_species)
			{
				const auto name = "species/" + Look::Slug(a_species.id);
				return FindArt(name) || Look::FindShape(name) ? name : "species/other";
			}

			// The character's standard, 420 by 920, with every layer chosen so far.
			void Standard(Clip& a_on)
			{
				const auto step = flow->CurrentStep();
				a_on.Rect(10, 66, 400, 10, 0x6B5A45);
				if (FindArt("pole")) {
					Draw(a_on, "pole", "", 0, 53, 420, 36);
				}
				if (const auto* species = flow->PickedSpecies()) {
					const auto name = SpeciesArt(*species);
					Draw(a_on, name, name, 156, -20, 108, 108);
				}

				const auto* first = step >= Step::kFirstBlood ? flow->PickedFirst() : nullptr;
				const auto* second = step >= Step::kSecondBlood ? flow->PickedSecond() : nullptr;
				if (first && second) {
					Cloth(a_on, first->id, 30, 210);
					Cloth(a_on, second->id, 210, 390);
				} else if (first) {
					Cloth(a_on, first->id, 30, 390);
				} else {
					a_on.Empty().Fill({ { 30, 76, 390, 76, 390, 890, 210, 800, 30, 890, 30, 76 } }, 0x2A3439);
				}
				if (first && second) {
					std::vector<std::vector<double>> seam;
					for (double y = 84; y < 796; y += 20) {
						seam.push_back({ 210, y, 210, y + 12 });
					}
					a_on.Empty().Line(seam, 3, kCream);
				}

				if (const auto* place = step >= Step::kBirthplace ? flow->PickedOption(Step::kBirthplace) : nullptr) {
					const auto name = "border/" + Look::Slug(place->group);
					if (FindArt(name)) {
						Draw(a_on, name, "", 30, 76, 360, 814);
					} else {
						Draw(a_on, name, name, 0, 0, 420, 420);
					}
				}
				if (step >= Step::kBirthdate) {
					const auto sign = SignName();
					Draw(a_on, "constellation/" + sign, "sign/" + sign, 130, 122, 160, 160);
				}
				if (const auto* banner = step >= Step::kBanner ? flow->PickedOption(Step::kBanner) : nullptr) {
					const auto name = "banner/" + Look::Slug(banner->id);
					Draw(a_on, name, name, 49, 284, 322, 322);
				}
				if (const auto* work = step >= Step::kBackground ? flow->PickedOption(Step::kBackground) : nullptr) {
					const auto name = "background/" + Look::Slug(work->group);
					Draw(a_on, name, name, 114, 574, 192, 192);
				}
			}

			[[nodiscard]] static std::string SignName()
			{
				return Look::Slug(std::string(Core::ToString(Core::BirthsignFor(flow->Birthdate()))).substr(4));  // without "The "
			}

			// The screens

			void Draw()
			{
				if (_content.Valid()) {
					_content.Call("removeMovieClip");
				}
				_areas.clear();
				_colours = _borrowed ? kBorrowed : kOwn;

				// Behind everything: the dimmed game, then a dark window. Under a borrowed panel it only helps the text read.
				_back.Call("clear");
				_back.Rect(_screen[0], _screen[1], _screen[2], _screen[3], 0, 35);
				if (_borrowed) {
					_back.Rect(_x + _w * 0.01, _y + _h * 0.015, _w * 0.98, _h * 0.97, 0x0B0E10, 60);
				} else {
					_back.Rect(_x - 2, _y - 2, _w + 4, _h + 4, 0x6F7C80);
					_back.Rect(_x, _y, _w, _h, 0x12181C, 100);
				}

				_content = _root.Empty();
				_content.Set("_x", _x);
				_content.Set("_y", _y);
				_content.Set("_xscale", _scale * 100);
				_content.Set("_yscale", _scale * 100);

				const bool wide = _width >= 1400;
				const bool big = _width >= 1750;
				const auto size = wide ? 0.86 : 0.64;
				const auto listW = wide ? 460.0 : 400.0;
				const auto stageX = 56 + listW + 40;
				const auto stageW = _width - stageX - 56 - 420 * size - 40;

				auto standard = _content.Empty();
				standard.Set("_x", _width - 56 - 420 * size);
				standard.Set("_y", 14.0);
				standard.Set("_xscale", size * 100);
				standard.Set("_yscale", size * 100);
				Standard(standard);

				Steps(wide);
				const auto top = 112 + Paragraph(_content, flow->Question(), 56, 112, listW, 50, _colours.text) + 14;
				switch (flow->CurrentStep()) {
				case Step::kBirthdate:
					DateList(56, top, listW);
					break;
				case Step::kReview:
					Ledger(56, top, listW);
					break;
				default:
					List(56, top, listW);
				}
				if (flow->CurrentStep() == Step::kReview) {
					ReviewSide(stageX, stageW);
				} else {
					Stage(stageX, stageW, (std::min)(big ? 480.0 : 410.0, stageW), big);
				}
				Footer();
				if (!flow->Asking().empty()) {
					Question();
				}
			}

			void Steps(bool a_wide)
			{
				constexpr std::array names{ "Species"sv, "Bloodline"sv, "Birthplace"sv, "Birthdate"sv, "Banner"sv, "Background"sv, "Your standard"sv };
				const auto           now = flow->Position();
				if (!a_wide) {
					Text(_content, std::string(names[static_cast<std::size_t>(now)]) + ", " + std::to_string(now + 1) + " of 7", 56, 46, 23, _colours.accent);
					return;
				}
				double x = 56;
				for (int i = 0; i < 7; ++i) {
					const auto colour = i == now ? _colours.accent : i < now ? _colours.text : _colours.dim;
					const auto width = Text(_content, names[static_cast<std::size_t>(i)], x, 46, 21, colour);
					_content.Rect(x, 78, width, i == now ? 3 : 1, colour, i <= now ? 100 : 50);
					x += width + 24;
				}
			}

			void List(double a_x, double a_y, double a_w)
			{
				if (const auto heading = flow->Heading(); !heading.empty()) {
					_content.Rect(a_x, a_y, a_w, 1, _colours.dim, 60);
					_content.Rect(a_x, a_y + 52, a_w, 1, _colours.dim, 60);
					Text(_content, heading, a_x + a_w / 2, a_y + 10, 24, _colours.text, a_w - 110, 0.5);
					if (flow->HasGroups()) {
						Arrow(a_x + 14, a_y + 16, -1);
						Arrow(a_x + a_w - 26, a_y + 16, 1);
						_areas.push_back({ a_x, a_y, 60, 52, Hit::kPreviousGroup, 0 });
						_areas.push_back({ a_x + a_w - 60, a_y, 60, 52, Hit::kNextGroup, 0 });
					}
					a_y += 66;
				}

				constexpr double kRow = 48;
				const auto       rows = flow->Rows();
				const auto       count = static_cast<int>(rows.size());
				const auto       fits = (std::max)(1, static_cast<int>((788 - a_y) / kRow));
				const auto       at = flow->Highlight();
				// Keep the highlight in view with a row of context on either side.
				const auto first = std::clamp(at - fits / 2, 0, (std::max)(0, count - fits));
				for (int i = first; i < count && i < first + fits; ++i) {
					const auto  y = a_y + (i - first) * kRow;
					const auto& row = rows[static_cast<std::size_t>(i)];
					const bool  on = i == at;
					if (on) {
						_content.Rect(a_x, y, a_w - 10, kRow - 2, _colours.mark, _colours.markAlpha);
					}
					const auto colour = on ? _colours.markText : _colours.text;
					const auto side = row.side.empty() ? 0 : Text(_content, row.side, a_x + a_w - 24, y + 11, 19, on ? colour : _colours.dim, 180, 1);
					Text(_content, row.label, a_x + 16, y + 7, 25, colour, a_w - 60 - side);
					_areas.push_back({ a_x, y, a_w - 10, kRow, Hit::kRow, i });
				}
				if (count > fits) {
					const auto track = fits * kRow;
					_content.Rect(a_x + a_w - 3, a_y, 3, track, _colours.dim, 25);
					_content.Rect(a_x + a_w - 3, a_y + track * first / count, 3, track * fits / count, _colours.text, 80);
				}
			}

			void Arrow(double a_x, double a_y, int a_direction)
			{
				const auto tip = a_direction < 0 ? a_x : a_x + 12;
				const auto tail = a_direction < 0 ? a_x + 12 : a_x;
				_content.Empty().Line({ { tail, a_y, tip, a_y + 10, tail, a_y + 20 } }, 2.5, _colours.text);
			}

			void DateList(double a_x, double a_y, double a_w)
			{
				const auto date = flow->Birthdate();
				Text(_content, Core::ToString(date), a_x, a_y, 32, _colours.text, a_w);
				const std::array<std::pair<std::string, std::string>, 3> fields{ {
					{ "Month", std::string(Core::kMonths[date.month - 1u].name) },
					{ "Day", std::to_string(date.day) },
					{ "Year", "4E " + std::to_string(date.year) },
				} };
				for (int i = 0; i < 3; ++i) {
					const auto  y = a_y + 70 + i * 76;
					const bool  on = i == flow->DateField();
					const auto  colour = on ? _colours.markText : _colours.text;
					const auto& [label, value] = fields[static_cast<std::size_t>(i)];
					if (on) {
						_content.Rect(a_x, y, a_w, 60, _colours.mark, _colours.markAlpha);
					}
					Text(_content, label, a_x + 16, y + 15, 21, on ? colour : _colours.dim);
					Text(_content, value, a_x + a_w * 0.62, y + 13, 25, colour, a_w * 0.5, 0.5);
					Text(_content, "<", a_x + a_w * 0.31, y + 13, 25, colour);
					Text(_content, ">", a_x + a_w - 32, y + 13, 25, colour);
					_areas.push_back({ a_x + a_w * 0.27, y, a_w * 0.12, 60, Hit::kEarlier, i });
					_areas.push_back({ a_x + a_w * 0.88, y, a_w * 0.12, 60, Hit::kLater, i });
					_areas.push_back({ a_x, y, a_w, 60, Hit::kField, i });
				}
				Paragraph(_content, "You are " + std::to_string(Core::AgeOn(date, Core::kOpeningDay)) + " on the day you reach Helgen.", a_x, a_y + 312, a_w, 23, _colours.dim);
			}

			void Ledger(double a_x, double a_y, double a_w)
			{
				const auto name = [](const auto* a_entry) { return a_entry ? a_entry->name : std::string{}; };
				const auto first = name(flow->PickedFirst());
				const auto second = name(flow->PickedSecond());
				const auto* place = flow->PickedOption(Step::kBirthplace);
				const std::array<std::pair<std::string_view, std::string>, 7> lines{ {
					{ "Species", name(flow->PickedSpecies()) },
					{ "Bloodline", second.empty() ? first : "Half " + first + ", half " + second },
					{ "Birthplace", place ? place->name + (place->name == place->group ? "" : ", " + place->group) : "" },
					{ "Born", Core::ToString(flow->Birthdate()) },
					{ "Birthsign", std::string(Core::ToString(Core::BirthsignFor(flow->Birthdate()))) },
					{ "Banner", name(flow->PickedOption(Step::kBanner)) },
					{ "Background", name(flow->PickedOption(Step::kBackground)) },
				} };
				for (const auto& [label, value] : lines) {
					Text(_content, label, a_x, a_y + 12, 20, _colours.dim);
					Text(_content, value, a_x + 130, a_y + 9, 24, _colours.text, a_w - 130);
					_content.Rect(a_x, a_y + 54, a_w, 1, _colours.dim, 50);
					a_y += 58;
				}
			}

			void ReviewSide(double a_x, double a_w)
			{
				const auto width = (std::min)(a_w, 420.0);
				const auto y = 330 + Paragraph(_content, "Once you answer, this can't be changed for this character.", a_x, 330, width, 24, _colours.text) + 20;
				PushButton("This is who I am", a_x, y, width, true, Hit::kAccept, 0);
			}

			void PushButton(std::string_view a_text, double a_x, double a_y, double a_w, bool a_on, Hit a_hit, int a_index)
			{
				if (a_on) {
					_content.Empty().Rect(a_x, a_y, a_w, 60, _colours.mark, _colours.markAlpha);
				}
				_content.Empty().Line({ { a_x, a_y, a_x + a_w, a_y, a_x + a_w, a_y + 60, a_x, a_y + 60, a_x, a_y } }, 1.5, a_on ? _colours.accent : _colours.dim);
				Text(_content, a_text, a_x + a_w / 2, a_y + 13, 25, a_on ? _colours.markText : _colours.text, a_w - 24, 0.5);
				_areas.push_back({ a_x, a_y, a_w, 60, a_hit, a_index });
			}

			void Stage(double a_x, double a_w, double a_art, bool a_beside)
			{
				std::string art;
				std::string shape;
				std::string title;
				std::string text;
				std::string cloth;
				const auto  step = flow->CurrentStep();
				switch (step) {
				case Step::kSpecies:
					if (const auto* s = flow->PickedSpecies()) {
						art = shape = SpeciesArt(*s);
						title = s->name;
						text = Look::Text("species/" + s->id);
						if (text.empty()) {
							text = s->mixesWith.size() > 1 ? "Added by another mod." : "Added by another mod. One bloodline only.";
						}
					}
					break;
				case Step::kFirstBlood:
				case Step::kSecondBlood:
					{
						const auto* b = step == Step::kSecondBlood && flow->PickedSecond() ? flow->PickedSecond() : flow->PickedFirst();
						if (b) {
							cloth = b->id;
							title = b->name;
							text = Look::Text("bloodline/" + b->id);
							text += text.empty() ? "" : " ";
							text += flow->PickedSecond() ? "Both bloodlines count for half." : "Pure blood counts in full.";
						}
						break;
					}
				case Step::kBirthplace:
					{
						const auto groups = flow->Groups();
						const auto region = groups[static_cast<std::size_t>(flow->Group())];
						art = shape = "map/" + Look::Slug(region);
						const auto* place = flow->PickedOption(step);
						title = place ? place->name : region;
						text = place && !place->region.empty() ? place->region + ", " + region + "." : region + ".";
						text += " Your homeland weaves the border of your standard.";
						break;
					}
				case Step::kBirthdate:
					{
						const auto sign = Core::BirthsignFor(flow->Birthdate());
						art = shape = "sign/" + SignName();
						title = Core::ToString(sign);
						text = sign == Core::Birthsign::kSerpent ? "The Serpent wanders. You were born on one of the few days it crossed the sky." :
						                                           "The sign of " + std::string(Core::kMonths[flow->Birthdate().month - 1u].name) + ".";
						break;
					}
				case Step::kBanner:
					if (const auto* o = flow->PickedOption(step)) {
						art = shape = "banner/" + Look::Slug(o->id);
						title = o->name;
						text = "What you swore yourself to before Helgen. It doesn't bind what you do next.";
					}
					break;
				default:
					if (const auto* o = flow->PickedOption(step)) {
						art = shape = "background/" + Look::Slug(o->group);
						title = o->name;
						text = "Your trade before the farm near Bruma.";
					}
				}

				auto square = _content.Empty();
				square.Rect(a_x, 112, a_art, a_art, cloth.empty() ? 0x1C262B : Look::Cloth(cloth), cloth.empty() ? 70 : 100);
				if (!cloth.empty()) {
					const auto file = "bloodline/" + Look::Slug(cloth);
					if (const auto size = FindArt(file)) {
						auto picture = _content.Empty();
						Draw(picture, file, "", a_x, 112, a_art, a_art * size->height / size->width);
						auto mask = _content.Empty();
						mask.Rect(a_x, 112, a_art, a_art, 0);
						const RE::GFxValue value = mask.Value();
						picture.Value().Invoke("setMask", nullptr, std::addressof(value), 1);
					}
				} else if (!art.empty()) {
					Draw(_content, art, shape, a_x, 112, a_art, a_art);
				}
				_content.Empty().Line({ { a_x, 112, a_x + a_art, 112, a_x + a_art, 112 + a_art, a_x, 112 + a_art, a_x, 112 } }, 1.5, _colours.dim, 60);

				const auto x = a_beside ? a_x + a_art + 32 : a_x;
				const auto w = a_beside ? a_w - a_art - 32 : a_w;
				const auto y = a_beside ? 112.0 : 126 + a_art;
				Text(_content, title, x, y, 36, _colours.text, w);
				Paragraph(_content, text, x, y + 52, w, 22, _colours.dim);
			}

			void Footer()
			{
				const double y = 822;
				const bool   first = flow->CurrentStep() == Step::kSpecies;
				const auto   used = Key(_content, 56, y, 15, 277, "Tab", "B");
				const auto   back = Text(_content, first ? "Later" : "Back", 56 + used + 12, y, 21, _colours.text);
				_areas.push_back({ 56, y - 8, used + back + 12, 46, Hit::kBack, 0 });

				std::string_view hint = "Up and down choose";
				if (flow->CurrentStep() == Step::kReview) {
					hint = "";
				} else if (flow->CurrentStep() == Step::kBirthdate) {
					hint = "Up and down pick a line, left and right change it";
				} else if (flow->HasGroups()) {
					hint = _width >= 1400 ? "Left and right change the group, up and down choose" : "Left, right: group. Up, down: choose";
				}
				Text(_content, hint, _width / 2, y, 21, _colours.dim, _width - 620, 0.5);

				const bool ready = flow->CanContinue();
				const auto label = flow->CurrentStep() == Step::kReview ? "Answer"sv : "Continue"sv;
				const auto keyX = _width - 56 - 76;
				Key(_content, keyX, y, 28, 276, "Enter", "A");
				const auto width = Text(_content, label, keyX - 12, y, 21, ready ? _colours.text : _colours.dim, 0, 1);
				_areas.push_back({ keyX - 12 - width, y - 8, width + 88, 46, Hit::kAccept, 0 });
			}

			// "These are Breton characteristics. Your character is Nord."
			void Question()
			{
				_areas.clear();
				_content.Empty().Rect(0, 0, _width, kHeight, 0x080B0D, 85);
				const double w = 760;
				const auto   x = (_width - w) / 2;
				auto         box = _content.Empty();
				box.Rect(x, 290, w, 320, 0x1C262B, 100);
				_content.Empty().Line({ { x, 290, x + w, 290, x + w, 610, x, 610, x, 290 } }, 2, _colours.text);
				Text(_content, "These are " + flow->Asking() + " characteristics.", x + 48, 326, 38, _colours.text, w - 96);
				Paragraph(_content, "Your character is " + flow->RaceName() + ". Would you like to change your character now?", x + 48, 394, w - 96, 26, _colours.text);
				PushButton("Change my character", x + 48, 506, 320, flow->AskingButton() == 0, Hit::kButton, 0);
				PushButton("Stay " + flow->RaceName(), x + 392, 506, 320, flow->AskingButton() == 1, Hit::kButton, 1);
			}

			static constexpr std::uint32_t kCream = 0xEFE6D0;

			Clip                  _root;
			Clip                  _back;
			Clip                  _panel;
			Clip                  _holder;
			Clip                  _content;
			std::vector<Area>     _areas;
			std::array<double, 4> _screen{};
			Palette               _colours{ kOwn };
			double                _x{ 0 };
			double                _y{ 0 };
			double                _w{ 0 };
			double                _h{ 0 };
			double                _scale{ 1 };
			double                _width{ 1600 };
			float                 _waited{ 0 };
			float                 _repeat{ 0 };
			bool                  _icons{ false };
			bool                  _whole{ false };
			bool                  _waiting{ false };
			bool                  _borrowed{ false };
			bool                  _gamepad{ false };
			bool                  _dirty{ false };
			bool                  _closing{ false };
		};

		// Opens after character creation, and reopens character creation when asked to.
		class Watcher : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			static Watcher* GetSingleton()
			{
				static Watcher singleton;
				return std::addressof(singleton);
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (!a_event || a_event->opening) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (a_event->menuName == RE::RaceSexMenu::MENU_NAME) {
					SKSE::GetTaskInterface()->AddUITask([] { Open(); });
				} else if (a_event->menuName == kName && changeCharacter) {
					changeCharacter = false;
					SKSE::GetTaskInterface()->AddTask([] { ShowRaceMenu(); });
				}
				return RE::BSEventNotifyControl::kContinue;
			}

		private:
			// The console command, so RaceMenu or any other replacement opens the way it always does.
			static void ShowRaceMenu()
			{
				auto*       factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::Script>();
				auto* const script = factory ? factory->Create() : nullptr;
				if (!script) {
					REX::ERROR("Character creation could not be reopened");
					return;
				}
				script->SetCommand("showracemenu");
				script->CompileAndRun(RE::PlayerCharacter::GetSingleton());
				delete script;
			}
		};
	}

	void Register()
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui) {
			return;
		}
		Look::Load();
		ui->Register(kName, View::Create);
		ui->AddEventSink<RE::MenuOpenCloseEvent>(Watcher::GetSingleton());
	}

	bool Open()
	{
		if (!Data::IsUsable()) {
			REX::ERROR("The menu stays closed because the option files are missing or broken");
			return false;
		}
		if (Storage::Get() || Storage::IsUnreadable()) {
			return false;
		}
		const auto* player = RE::PlayerCharacter::GetSingleton();
		const auto* race = player ? player->GetRace() : nullptr;
		const auto* name = race ? race->GetFullName() : nullptr;
		const auto  id = Storage::PlayerRace();
		if (flow) {
			flow->SetRace(id, name ? name : id);
		} else {
			flow.emplace(Data::Options(), id, name ? name : id);
		}
		if (!flow->IsUsable()) {
			REX::ERROR("The menu stays closed because no bloodline uses the race {}", id);
			return false;
		}
		RE::UIMessageQueue::GetSingleton()->AddMessage(kName, RE::UI_MESSAGE_TYPE::kShow, nullptr);
		return true;
	}

	void Reset()
	{
		flow.reset();
		changeCharacter = false;
	}
}
