#include "PCH.h"
#include "Pool.h"
#include "Settings.h"

namespace Pool
{
	namespace
	{
		using Entry = RE::BGSImpactManager::SoundHandlePool::HandleEntry;

		template <std::size_t N>
		std::vector<std::uintptr_t> Find(const std::array<int, N>& a_pattern)
		{
			const auto  text = REL::Module::get().segment(REL::Segment::textx);
			const auto* begin = reinterpret_cast<const std::uint8_t*>(text.address());
			const auto  size = text.size();
			std::vector<std::uintptr_t> found;
			for (std::size_t i = 0; i + N <= size; ++i) {
				bool match = true;
				for (std::size_t j = 0; j < N; ++j) {
					if (a_pattern[j] >= 0 && begin[i + j] != a_pattern[j]) {
						match = false;
						break;
					}
				}
				if (match) {
					found.push_back(reinterpret_cast<std::uintptr_t>(begin + i));
				}
			}
			return found;
		}

		struct Replace
		{
			static bool thunk(RE::BSSoundHandle* a_handle)
			{
				const auto ms = Settings::GetSingleton().fadeMs;
				if (ms == 0) {
					return func(a_handle);
				}
				return a_handle->FadeOutAndRelease(static_cast<std::uint16_t>(ms));
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		RE::BSTArray<Entry>* g_collision{ nullptr };
		RE::BSTArray<Entry>* g_footsteps{ nullptr };

		void Balance(RE::BSTArray<Entry>& a_pool, RE::BSSoundHandle* a_self, std::uint32_t a_game)
		{
			std::uint32_t busy = 1;
			for (auto& entry : a_pool) {
				if (&entry.sound != a_self && entry.sound.IsPlaying()) {
					++busy;
				}
			}
			const float volume = busy > a_game ? std::sqrt(static_cast<float>(a_game) / static_cast<float>(busy)) : 1.0f;
			for (auto& entry : a_pool) {
				if (&entry.sound != a_self && entry.sound.IsPlaying()) {
					entry.sound.SetVolume(volume);
				}
			}
			a_self->SetVolume(volume);
		}

		bool InPool(const RE::BSTArray<Entry>* a_pool, const RE::BSSoundHandle* a_handle)
		{
			if (!a_pool || a_pool->empty()) {
				return false;
			}
			const auto* at = reinterpret_cast<const Entry*>(a_handle);
			return at >= a_pool->data() && at < a_pool->data() + a_pool->size();
		}

		struct Start
		{
			static bool thunk(RE::BSSoundHandle* a_handle)
			{
				if (Settings::GetSingleton().compensate) {
					if (InPool(g_collision, a_handle)) {
						Balance(*g_collision, a_handle, 6);
					} else if (InPool(g_footsteps, a_handle)) {
						Balance(*g_footsteps, a_handle, 8);
					}
				}
				return func(a_handle);
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		void InstallVolume()
		{
			constexpr std::array<int, 20> kPattern{ 0xF3, 0x0F, 0x10, 0x55, 0x04, 0xF3, 0x0F, 0x10, 0x4D, 0x00, 0xE8, -1, -1, -1, -1, 0x48, 0x8B, 0xCF, 0xE8, -1 };
			const auto found = Find(kPattern);
			if (found.size() != 1) {
				logger::error("Pool sound start found {} times (1 expected); no volume compensation", found.size());
				return;
			}
			Start::func = SKSE::GetTrampoline().write_call<5>(found[0] + 18, Start::thunk);
			logger::info("Volume compensation {}", Settings::GetSingleton().compensate ? "on" : "off");
		}

		void InstallFade()
		{
			constexpr std::array<int, 17> kAE{ 0x48, 0x8B, 0xCF, 0xF3, 0x44, 0x0F, 0x11, 0x47, 0x18, 0x8B, 0xC0, 0x48, 0x89, 0x47, 0x10, 0xE8, -1 };
			constexpr std::array<int, 16> kSE{ 0x48, 0x8B, 0xCF, 0xF3, 0x0F, 0x11, 0x77, 0x18, 0x8B, 0xC0, 0x48, 0x89, 0x47, 0x10, 0xE8, -1 };

			std::vector<std::uintptr_t> sites;
			for (const auto at : Find(kAE)) {
				sites.push_back(at + kAE.size() - 2);
			}
			for (const auto at : Find(kSE)) {
				sites.push_back(at + kSE.size() - 2);
			}
			if (sites.size() != 1) {
				logger::error("Replaced sound stop found {} times (1 expected); no fade", sites.size());
				return;
			}
			Replace::func = SKSE::GetTrampoline().write_call<5>(sites[0], Replace::thunk);
			logger::info("Replaced sounds fade out over {} ms", Settings::GetSingleton().fadeMs);
		}
	}

	void Install()
	{
		SKSE::AllocTrampoline(28);
		InstallFade();
		InstallVolume();

		constexpr std::array<int, 24> kAE{ 0x48, 0x8D, 0x05, -1, -1, -1, -1, 0xC6, 0x44, 0x24, 0x4A, 0x01, 0x48, 0x89, 0x44, 0x24, 0x50, 0xF3, 0x0F, 0x7F, 0x44, 0x24, 0x30, 0xE8 };
		constexpr std::array<int, 30> kSE{ 0x48, 0x8D, 0x05, -1, -1, -1, -1, 0x48, 0xC7, 0x44, 0x24, 0x40, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x57, 0xC0, 0x48, 0x89, 0x44, 0x24, 0x50, 0xF3, 0x0F, 0x7F, 0x44, 0x24, 0x30 };

		auto found = Find(kAE);
		const auto se = Find(kSE);
		found.insert(found.end(), se.begin(), se.end());
		if (found.size() != 1) {
			logger::error("Collision sound pool found {} times (1 expected); slots not changed", found.size());
			return;
		}

		std::int32_t rel;
		std::memcpy(&rel, reinterpret_cast<const void*>(found[0] + 3), 4);
		const auto collision = found[0] + 7 + rel;

		auto grow = [](RE::BSTArray<Entry>& a_entries, std::uint32_t a_target) {
			while (a_entries.size() < a_target) {
				Entry entry{};
				entry.timestamp = 0;
				entry.squaredAudibleFactor = (std::numeric_limits<float>::max)();
				a_entries.push_back(entry);
			}
		};

		auto& entries = *reinterpret_cast<RE::BSTArray<Entry>*>(collision);
		const auto before = entries.size();
		grow(entries, Settings::GetSingleton().slots);
		logger::info("Collision sound slots: {} -> {}", before, entries.size());
		g_collision = &entries;

		auto& footsteps = *reinterpret_cast<RE::BSTArray<Entry>*>(collision - sizeof(RE::BSTArray<Entry>));
		if (footsteps.size() != 8 || footsteps.capacity() < 8 || footsteps.data() == nullptr) {
			logger::error("Footstep sound pool not as expected (size {}); slots not changed", footsteps.size());
			return;
		}
		const auto footBefore = footsteps.size();
		grow(footsteps, Settings::GetSingleton().footstepSlots);
		logger::info("Footstep sound slots: {} -> {}", footBefore, footsteps.size());
		g_footsteps = &footsteps;
	}
}
