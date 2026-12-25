#include "PCH.h"
#include "Menu.h"
#include "Settings.h"
#include "Pool.h"
#include "Condition.h"

#include "SKSEMenuFramework.h"

#include <deque>


namespace Menu
{
	namespace
	{
		namespace ui = ImGuiMCP;

		void Tooltip(const char* a_text)
		{
			if (ui::BeginItemTooltip()) {
				ui::PushTextWrapPos(ui::GetFontSize() * 25.0f);
				ui::TextUnformatted(a_text);
				ui::PopTextWrapPos();
				ui::EndTooltip();
			}
		}

		bool Edited()
		{
			return ui::IsItemDeactivatedAfterEdit();
		}

		struct StepLayout
		{
			float numberX;
			float buttonX;
			float columnWidth;
			float square;
		};

		StepLayout MakeStepLayout()
		{
			const float em = ui::GetFontSize();
			StepLayout  layout{};
			layout.square = ui::GetFrameHeight();
			float nameWidth = 0.0f;
			for (const auto* name : Settings::kConditionNames) {
				nameWidth = (std::max)(nameWidth, ui::CalcTextSize(name).x);
			}
			layout.numberX = nameWidth + em;
			layout.buttonX = layout.numberX + ui::CalcTextSize("64").x + 0.5f * em;
			layout.columnWidth = layout.buttonX + 2.0f * layout.square + 3.0f * em;
			return layout;
		}

		void StepRow(Settings& a_settings, const StepLayout& a_layout, std::uint32_t a_column, const char* a_name, const char* a_help, std::atomic<std::uint32_t>& a_value, std::uint32_t a_min)
		{
			const float x = a_column * a_layout.columnWidth;
			if (a_column) {
				ui::SameLine(x);
			}
			ui::PushID(&a_value);
			ui::AlignTextToFramePadding();
			ui::TextUnformatted(a_name);
			Tooltip(a_help);
			const auto value = a_value.load();
			ui::SameLine(x + a_layout.numberX);
			ui::Text("%u", value);
			ui::SameLine(x + a_layout.buttonX);
			ui::PushButtonRepeat(true);
			ui::PushStyleColor(ui::ImGuiCol_Button, *ui::GetStyleColorVec4(ui::ImGuiCol_SliderGrab));
			ui::PushStyleColor(ui::ImGuiCol_ButtonHovered, *ui::GetStyleColorVec4(ui::ImGuiCol_SliderGrabActive));
			ui::PushStyleColor(ui::ImGuiCol_ButtonActive, *ui::GetStyleColorVec4(ui::ImGuiCol_SliderGrabActive));
			const bool up = ui::Button("+", ui::ImVec2(a_layout.square, a_layout.square));
			bool       released = ui::IsItemDeactivated();
			ui::PopStyleColor(3);
			ui::SameLine();
			const bool down = ui::Button("-", ui::ImVec2(a_layout.square, a_layout.square));
			released = ui::IsItemDeactivated() || released;
			ui::PopButtonRepeat();
			if (up || down) {
				a_value = std::clamp(value + (up ? 1u : 0u) - (down ? 1u : 0u), a_min, 64u);
				Condition::Apply();
			}
			if (released) {
				a_settings.Save();
			}
			ui::PopID();
		}

		void RenderLive(Settings& a_settings)
		{
			ui::SeparatorText("Live settings");

			bool overlay = a_settings.overlay;
			if (ui::Checkbox("Slot overlay", &overlay)) {
				a_settings.overlay = overlay;
				a_settings.Save();
			}
			Tooltip("Displays the collision and footstep sound slots on screen live, read directly from the game's sound handle pools in memory.\n\n- Blue: Slot currently playing a sound.\n- Grey: Slot is available.\n- Red: Sound was cut short to make room for another.\n\nUnder each row, \"Last 5 s\" counts the sounds from the last 5 seconds:\n- Got a slot: Sounds that found a free slot.\n- Cut short: Sounds that cut an older sound short.\n- Didn't play: Sounds skipped because all slots were in use.");

			int mode = a_settings.perCondition ? 1 : 0;
			const bool global = ui::RadioButton("Global slots", &mode, 0);
			Tooltip("Uses the two slot counts below everywhere.");
			ui::SameLine();
			const bool perCondition = ui::RadioButton("Per condition slots", &mode, 1);
			Tooltip("Uses the slot counts of the player's current condition: Combat, Mount, Interior or Exterior. When several apply, Combat wins over Mount, and Mount wins over Interior or Exterior. The game is checked every 250 ms.");
			if (global || perCondition) {
				a_settings.perCondition = mode == 1;
				Condition::Apply();
				a_settings.Save();
			}

			ui::BeginDisabled(a_settings.perCondition);
			int slots = static_cast<int>(a_settings.slots.load());
			if (ui::SliderInt("Collision sound slots", &slots, 6, 64, "%d", ui::ImGuiSliderFlags_AlwaysClamp)) {
				a_settings.slots = static_cast<std::uint32_t>(slots);
				Condition::Apply();
			}
			if (Edited()) {
				a_settings.Save();
			}
			Tooltip("Controls how many collision sounds (objects hitting other objects or surfaces) can play simultaneously. If all slots are occupied, a new collision may cut off an older sound or be skipped entirely.\n\nVanilla default: 6.");

			int footsteps = static_cast<int>(a_settings.footstepSlots.load());
			if (ui::SliderInt("Footstep sound slots", &footsteps, 8, 64, "%d", ui::ImGuiSliderFlags_AlwaysClamp)) {
				a_settings.footstepSlots = static_cast<std::uint32_t>(footsteps);
				Condition::Apply();
			}
			if (Edited()) {
				a_settings.Save();
			}
			Tooltip("Controls how many footstep sounds from NPCs, creatures, and your horse can play at the same time. When all slots are occupied, new footsteps may cut off older ones or be skipped.\n\nVanilla default: 8.");
			ui::EndDisabled();

			ui::BeginDisabled(!a_settings.perCondition);
			const auto layout = MakeStepLayout();
			constexpr std::array<const char*, 4> kWhen{
				"while the player is in combat",
				"while the player is riding, outside combat",
				"inside buildings, caves and dungeons, outside combat and not riding",
				"outdoors, outside combat and not riding"
			};
			const auto rows = [&](const char* a_title, const char* a_pool, std::array<std::atomic<std::uint32_t>, 4>& a_values, std::uint32_t a_min, std::uint32_t a_vanilla) {
				ui::SeparatorText(a_title);
				for (std::uint32_t row = 0; row < 2; ++row) {
					for (std::uint32_t column = 0; column < 2; ++column) {
						const auto i = row + column * 2;
						const auto help = std::format("{} sound slots {}.\n\nVanilla default: {}.", a_pool, kWhen[i], a_vanilla);
						StepRow(a_settings, layout, column, Settings::kConditionNames[i], help.c_str(), a_values[i], a_min);
					}
				}
			};
			rows("Per condition collision slots", "Collision", a_settings.conditionSlots, 6, 6);
			rows("Per condition footstep slots", "Footstep", a_settings.conditionFootstepSlots, 8, 8);
			ui::EndDisabled();
		}

		void RenderHits(Settings& a_settings)
		{
			ui::SeparatorText("Vanilla INI settings");
			Tooltip("Vanilla INI settings control the game's built-in collision sound behavior and are applied before the collision sound handle pool. Hits muted by these settings never reach the pool or consume a slot. Lowering Softest hit or Repeat gap allows additional hits through, and each one uses a slot.");

			if (ui::SliderFloat("Softest hit", &a_settings.minSoundVel, 0.0f, 1000.0f, "%.0f", ui::ImGuiSliderFlags_AlwaysClamp)) {
				a_settings.ApplyMinSoundVel();
			}
			if (Edited()) {
				a_settings.Save();
			}
			Tooltip("fMinSoundVel\n\nSets the minimum impact speed required for an object to produce a sound. Impacts below this threshold are silent.\n\nA value of 60 is approximately 0.86 m/s, equivalent to dropping an object from around 4 cm.\n\nLower values make even gentle contacts audible. Keep in mind that soft impacts play at the same volume as harder ones, so setting this too low can fill busy scenes with loud, repetitive tapping sounds.\n\nVanilla default: 60.");

			if (ui::SliderInt("Repeat gap (ms)", &a_settings.timeDelta, 0, 1000, "%d", ui::ImGuiSliderFlags_AlwaysClamp)) {
				a_settings.ApplyTimeDelta();
			}
			if (Edited()) {
				a_settings.Save();
			}
			Tooltip("iCollisionSoundTimeDelta\n\nSets how long the same pair of materials must wait before producing another collision sound.\n\nFor example, when a wooden object hits stone, that same material pair will remain silent for the specified duration. This helps prevent rolling, rattling, or bouncing objects from producing sounds every frame.\n\nLower values allow more frequent collision sounds. Setting this to 0 removes the delay entirely, allowing repeated impacts to produce sounds in rapid succession.\n\nVanilla default: 150.");

			if (ui::SliderFloat("Heavy hit from", &a_settings.heavyThreshold, 0.0f, 1000.0f, "%.0f", ui::ImGuiSliderFlags_AlwaysClamp)) {
				a_settings.ApplyHeavyThreshold();
			}
			if (Edited()) {
				a_settings.Save();
			}
			Tooltip("fCollisionSoundHeavyThreshold\n\nSets the impact speed at which the game switches from the normal collision sound to the heavy impact sound.\n\nImpacts faster than this threshold use the heavy sound, while slower impacts use the normal sound.\n\nA value of 160 is approximately 2.3 m/s, equivalent to dropping an object from around 27 cm.\n\nThis setting only determines which sound is played; it does not affect its volume.\n\nVanilla default: 160.");
		}

		constexpr ui::ImU32 kBlue = IM_COL32(110, 165, 225, 210);
		constexpr ui::ImU32 kRed = IM_COL32(225, 110, 100, 225);
		constexpr ui::ImU32 kAmber = IM_COL32(230, 185, 95, 225);
		constexpr ui::ImU32 kEmpty = IM_COL32(160, 160, 160, 60);
		constexpr ui::ImU32 kEdge = IM_COL32(0, 0, 0, 80);
		constexpr ui::ImU32 kShadow = IM_COL32(0, 0, 0, 130);
		constexpr ui::ImU32 kName = IM_COL32(225, 225, 225, 215);
		constexpr ui::ImU32 kLabel = IM_COL32(190, 190, 190, 190);
		constexpr ui::ImU32 kNumber = IM_COL32(240, 240, 240, 225);
		constexpr float         kTextScale = 0.85f;
		constexpr std::uint32_t kPerLine = 24;
		constexpr std::uint64_t kCutFlashMs = 450;
		constexpr std::uint64_t kDropFlashMs = 600;

		struct Style
		{
			ui::ImFont* font;
			float       size;
			float       box;
			float       gap;
		};

		Style GetStyle()
		{
			const float size = ui::GetFontSize() * kTextScale;
			const float box = size * 0.6f;
			return { ui::GetFont(), size, box, box * 0.35f };
		}

		float Width(const Style& a_style, const char* a_text)
		{
			return ui::ImFontManger::CalcTextSizeA(a_style.font, a_style.size, FLT_MAX, 0.0f, a_text, nullptr, nullptr).x;
		}

		float Text(ui::ImDrawList* a_list, const Style& a_style, float a_x, float a_y, ui::ImU32 a_colour, const char* a_text)
		{
			ui::ImDrawListManager::AddText(a_list, a_style.font, a_style.size, { a_x + 1.0f, a_y + 1.0f }, kShadow, a_text);
			ui::ImDrawListManager::AddText(a_list, a_style.font, a_style.size, { a_x, a_y }, a_colour, a_text);
			return a_x + Width(a_style, a_text);
		}

		void Box(ui::ImDrawList* a_list, const Style& a_style, float a_x, float a_y, ui::ImU32 a_colour)
		{
			const float round = a_style.box * 0.3f;
			ui::ImDrawListManager::AddRectFilled(a_list, { a_x, a_y }, { a_x + a_style.box, a_y + a_style.box }, a_colour, round, 0);
			ui::ImDrawListManager::AddRect(a_list, { a_x, a_y }, { a_x + a_style.box, a_y + a_style.box }, kEdge, round, 0, 1.0f);
		}

		float DrawRow(ui::ImDrawList* a_list, const Style& a_style, float a_x, float a_y, float a_slotsX, float a_countsX, const char* a_name, const Pool::Snapshot& a_pool,
			std::uint64_t a_now)
		{
			const float boxY = a_y + (a_style.size - a_style.box) * 0.5f;
			Text(a_list, a_style, a_x, a_y, kName, a_name);
			const float step = a_style.box + a_style.gap;
			for (std::uint32_t i = 0; i < a_pool.size; ++i) {
				const bool flash = a_pool.cutTick[i] && a_now - a_pool.cutTick[i] < kCutFlashMs;
				Box(a_list, a_style, a_slotsX + (i % kPerLine) * step, boxY + (i / kPerLine) * step, flash ? kRed : a_pool.busy[i] ? kBlue : kEmpty);
			}
			const std::uint32_t lines = (std::max)(1u, (a_pool.size + kPerLine - 1) / kPerLine);
			const bool dropping = a_pool.droppedTick && a_now - a_pool.droppedTick < kDropFlashMs;
			const std::tuple<ui::ImU32, const char*, std::uint64_t, bool> counts[] = { { kBlue, "Got a slot", a_pool.freeSlot, false }, { kRed, "Cut short", a_pool.cut, false },
				{ kAmber, "Didn't play", a_pool.dropped, dropping } };
			const float radius = a_style.box * 0.32f;
			const float countsY = boxY + (lines - 1) * step + a_style.box + (a_style.size - a_style.box) * 0.5f + a_style.size * 0.15f;
			Text(a_list, a_style, a_x, countsY, kLabel, "Last 5 s");
			float       x = a_countsX;
			for (const auto& [colour, label, count, lit] : counts) {
				ui::ImDrawListManager::AddCircleFilled(a_list, { x + radius, countsY + a_style.size * 0.5f }, radius, colour, 12);
				x = Text(a_list, a_style, x + radius * 2.0f + a_style.gap * 1.5f, countsY, lit ? kAmber : kLabel, label);
				const auto number = std::to_string(count);
				Text(a_list, a_style, x + a_style.gap * 1.5f, countsY, lit ? kAmber : kNumber, number.c_str());
				x += a_style.gap * 1.5f + Width(a_style, "000000") + a_style.size * 0.6f;
			}
			return countsY + a_style.size;
		}

		constexpr std::uint64_t kWindowMs = 5000;
		constexpr std::uint64_t kSampleMs = 250;

		class Recent
		{
		public:
			Pool::Snapshot Apply(Pool::Snapshot a_pool, std::uint64_t a_now)
			{
				if (!_samples.empty() && a_now - _samples.back().tick > kWindowMs) {
					_samples.clear();
				}
				if (_samples.empty() || a_now - _samples.back().tick >= kSampleMs) {
					_samples.push_back({ a_now, a_pool.freeSlot, a_pool.cut, a_pool.dropped });
				}
				while (_samples.size() > 1 && _samples[1].tick + kWindowMs <= a_now) {
					_samples.pop_front();
				}
				const auto& base = _samples.front();
				a_pool.freeSlot -= base.freeSlot;
				a_pool.cut -= base.cut;
				a_pool.dropped -= base.dropped;
				return a_pool;
			}

		private:
			struct Sample
			{
				std::uint64_t tick;
				std::uint64_t freeSlot;
				std::uint64_t cut;
				std::uint64_t dropped;
			};

			std::deque<Sample> _samples;
		};

		void __stdcall RenderOverlay()
		{
			if (!Settings::GetSingleton().overlay) {
				return;
			}
			auto* list = ui::GetForegroundDrawList();
			if (!list) {
				return;
			}
			const auto  now = GetTickCount64();
			static Recent recentCollision;
			static Recent recentFootsteps;
			const auto    collision = recentCollision.Apply(Pool::Read(Pool::Kind::kCollision), now);
			const auto    footsteps = recentFootsteps.Apply(Pool::Read(Pool::Kind::kFootstep), now);
			const auto  style = GetStyle();
			const auto* view = ui::GetMainViewport();
			const float left = view->Pos.x + style.size * 0.8f;
			const float top = view->Pos.y + style.size * 0.8f;
			const float slotsX = left + (std::max)({ Width(style, "Collision"), Width(style, "Footsteps"), Width(style, "Last 5 s") }) + style.size * 0.8f;
			const float countsX = slotsX;
			const float next = DrawRow(list, style, left, top, slotsX, countsX, "Collision", collision, now);
			DrawRow(list, style, left, next + style.size * 0.45f, slotsX, countsX, "Footsteps", footsteps, now);
		}

		void __stdcall Render()
		{
			auto& settings = Settings::GetSingleton();
			RenderLive(settings);
			RenderHits(settings);
		}
	}

	void Register()
	{
		if (!SKSEMenuFramework::IsInstalled() || !GetMenuFrameworkModule()) {
			logger::info("SKSE Menu Framework not found or not loaded: no in-game menu, settings come from the INI");
			return;
		}
		SKSEMenuFramework::SetSection("Sound Pool Limit Fix");
		SKSEMenuFramework::AddSectionItem("Settings", Render);
		SKSEMenuFramework::AddHudElement(RenderOverlay);
		logger::info("In-game menu added to SKSE Menu Framework");
	}
}
