#include "PCH.h"
#include "Menu.h"
#include "Settings.h"
#include "Pool.h"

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

		void RenderLive(Settings& a_settings)
		{
			ui::SeparatorText("Live settings");

			int fade = static_cast<int>(a_settings.fadeMs.load());
			if (ui::SliderInt("Fade out (ms)", &fade, 0, 200, "%d", ui::ImGuiSliderFlags_AlwaysClamp)) {
				a_settings.fadeMs = static_cast<std::uint32_t>(fade);
			}
			if (Edited()) {
				a_settings.Save();
			}
			Tooltip("A sound cut short to make room fades out over this many ms instead of stopping at once. Vanilla: 0.");

			bool compensate = a_settings.compensate;
			if (ui::Checkbox("Volume compensation", &compensate)) {
				a_settings.compensate = compensate;
				a_settings.Save();
			}
			Tooltip("When more sounds play at once than vanilla allows (6 / 8), all of them are turned down so their combined loudness stays about as loud as vanilla.");

			bool overlay = a_settings.overlay;
			if (ui::Checkbox("Slot overlay", &overlay)) {
				a_settings.overlay = overlay;
				a_settings.Save();
			}
			Tooltip("Shows the collision and footstep slots on screen, read live from the game: blue = playing, grey = free, red = cut short by a new sound. Counts over the last 5 seconds: free slot, cut short, didn't play.");
		}

		void RenderHits(Settings& a_settings)
		{
			ui::SeparatorText("Hit sounds");
			ui::TextDisabled("Vanilla settings for collision sounds, not footsteps. They act before the sound slots: a hit they silence never takes a slot.");

			if (ui::SliderFloat("Softest hit", &a_settings.minSoundVel, 0.0f, 1000.0f, "%.0f", ui::ImGuiSliderFlags_AlwaysClamp)) {
				a_settings.ApplyMinSoundVel();
			}
			if (Edited()) {
				a_settings.Save();
			}
			Tooltip("fMinSoundVel. How fast an object must hit something to make any sound. Slower hits are silent. 60 is about 0.86 m/s, like dropping something from 4 cm. Lower = softer touches make sound too. A soft hit plays just as loud as a hard one, so very low values fill busy scenes with full-volume taps. Vanilla: 60.");

			if (ui::SliderInt("Repeat gap (ms)", &a_settings.timeDelta, 0, 1000, "%d", ui::ImGuiSliderFlags_AlwaysClamp)) {
				a_settings.ApplyTimeDelta();
			}
			if (Edited()) {
				a_settings.Save();
			}
			Tooltip("iCollisionSoundTimeDelta. After two materials hit each other (for example wood on stone), that same pair stays silent for this long. This stops a rattling or rolling object from repeating its sound every frame. Lower = more hits heard. 0 = no gap, so a rattling or bouncing object repeats its sound many times in quick succession. Vanilla: 150.");

			if (ui::SliderFloat("Heavy hit from", &a_settings.heavyThreshold, 0.0f, 1000.0f, "%.0f", ui::ImGuiSliderFlags_AlwaysClamp)) {
				a_settings.ApplyHeavyThreshold();
			}
			if (Edited()) {
				a_settings.Save();
			}
			Tooltip("fCollisionSoundHeavyThreshold. Hits faster than this play the heavy hit sound; slower hits play the normal hit sound. 160 is about 2.3 m/s, like dropping something from 27 cm. It only picks which sound plays, not how loud it is. Vanilla: 160.");
		}

		void RenderRestart(Settings& a_settings)
		{
			ui::SeparatorText("Applies after restart");

			int slots = static_cast<int>(a_settings.slots);
			if (ui::SliderInt("Collision sound slots", &slots, 6, 64, "%d", ui::ImGuiSliderFlags_AlwaysClamp)) {
				a_settings.slots = static_cast<std::uint32_t>(slots);
			}
			if (Edited()) {
				a_settings.Save();
			}
			Tooltip("Collision sounds (objects hitting things) that can play at once. Vanilla: 6. Takes effect the next time you start the game.");

			int footsteps = static_cast<int>(a_settings.footstepSlots);
			if (ui::SliderInt("Footstep sound slots", &footsteps, 8, 64, "%d", ui::ImGuiSliderFlags_AlwaysClamp)) {
				a_settings.footstepSlots = static_cast<std::uint32_t>(footsteps);
			}
			if (Edited()) {
				a_settings.Save();
			}
			Tooltip("Footsteps of NPCs, creatures and your mount that can play at once. Vanilla: 8. Takes effect the next time you start the game.");

			ui::TextDisabled("In use now: %u collision, %u footstep.", Pool::Read(Pool::Kind::kCollision).size, Pool::Read(Pool::Kind::kFootstep).size);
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
			const std::tuple<ui::ImU32, const char*, std::uint64_t, bool> counts[] = { { kBlue, "Free slot", a_pool.freeSlot, false }, { kRed, "Cut short", a_pool.cut, false },
				{ kAmber, "Didn't play", a_pool.dropped, dropping } };
			const float radius = a_style.box * 0.32f;
			const float countsY = boxY + (lines - 1) * step + a_style.box + (a_style.size - a_style.box) * 0.5f + a_style.size * 0.15f;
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
			const float slotsX = left + (std::max)(Width(style, "Collision"), Width(style, "Footsteps")) + style.size * 0.8f;
			const float countsX = slotsX;
			const float next = DrawRow(list, style, left, top, slotsX, countsX, "Collision", collision, now);
			DrawRow(list, style, left, next + style.size * 0.45f, slotsX, countsX, "Footsteps", footsteps, now);
		}

		void __stdcall Render()
		{
			auto& settings = Settings::GetSingleton();
			RenderLive(settings);
			RenderHits(settings);
			RenderRestart(settings);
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
