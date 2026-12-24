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

		constexpr std::uint32_t kReserved = 64;

		RE::BSTArray<Entry>* g_collision{ nullptr };
		RE::BSTArray<Entry>* g_footsteps{ nullptr };
		std::mutex           g_resize;

		struct Stats
		{
			std::atomic<std::uint64_t>                freeSlot{ 0 };
			std::atomic<std::uint64_t>                cut{ 0 };
			std::atomic<std::uint64_t>                dropped{ 0 };
			std::atomic<std::uint64_t>                droppedTick{ 0 };
			std::array<std::atomic<std::uint64_t>, 64> cutTick{};
		};

		Stats g_stats[2];

		thread_local bool g_started{ false };
		thread_local bool g_cut{ false };

		RE::BSTArray<Entry>* PoolOf(Kind a_kind)
		{
			return a_kind == Kind::kCollision ? g_collision : g_footsteps;
		}

		bool InPool(const RE::BSTArray<Entry>* a_pool, const RE::BSSoundHandle* a_handle)
		{
			if (!a_pool || a_pool->empty()) {
				return false;
			}
			const auto* at = reinterpret_cast<const Entry*>(a_handle);
			return at >= a_pool->data() && at < a_pool->data() + a_pool->size();
		}

		bool Removed(const RE::BSTArray<Entry>* a_pool, const RE::BSSoundHandle* a_handle)
		{
			if (!a_pool || !a_pool->data()) {
				return false;
			}
			const auto* at = reinterpret_cast<const Entry*>(a_handle);
			return at >= a_pool->data() + a_pool->size() && at < a_pool->data() + kReserved;
		}

		std::uint32_t& SizeOf(RE::BSTArray<Entry>& a_pool)
		{
			return *reinterpret_cast<std::uint32_t*>(reinterpret_cast<std::byte*>(&a_pool) + 0x10);
		}

		struct Replace
		{
			static bool thunk(RE::BSSoundHandle* a_handle)
			{
				for (const auto kind : { Kind::kCollision, Kind::kFootstep }) {
					const auto* pool = PoolOf(kind);
					if (InPool(pool, a_handle) && a_handle->IsValid()) {
						const auto slot = static_cast<std::size_t>(reinterpret_cast<const Entry*>(a_handle) - pool->data());
						auto&      stats = g_stats[static_cast<int>(kind)];
						stats.cut.fetch_add(1, std::memory_order_relaxed);
						g_cut = true;
						if (slot < stats.cutTick.size()) {
							stats.cutTick[slot].store(GetTickCount64(), std::memory_order_relaxed);
						}
					}
				}
				if (!Settings::GetSingleton().fade) {
					return func(a_handle);
				}
				return a_handle->FadeOutAndRelease(100);
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		void Release(RE::BSSoundHandle* a_handle)
		{
			if (Replace::func.address()) {
				Replace::func(a_handle);
			} else {
				a_handle->Stop();
			}
		}

		void Balance(RE::BSTArray<Entry>& a_pool, RE::BSSoundHandle* a_self, std::uint32_t a_game)
		{
			std::uint32_t busy = 1;
			for (auto& entry : a_pool) {
				if (&entry.sound != a_self && entry.sound.IsValid()) {
					++busy;
				}
			}
			const float volume = busy > a_game ? std::sqrt(static_cast<float>(a_game) / static_cast<float>(busy)) : 1.0f;
			for (auto& entry : a_pool) {
				if (&entry.sound != a_self && entry.sound.IsValid()) {
					entry.sound.SetVolume(volume);
				}
			}
			a_self->SetVolume(volume);
		}

		struct Start
		{
			static bool thunk(RE::BSSoundHandle* a_handle)
			{
				g_started = true;
				if (Removed(g_collision, a_handle) || Removed(g_footsteps, a_handle)) {
					Release(a_handle);
					return false;
				}
				if (Settings::GetSingleton().compensate) {
					if (InPool(g_collision, a_handle)) {
						Balance(*g_collision, a_handle, 6);
					} else if (InPool(g_footsteps, a_handle)) {
						Balance(*g_footsteps, a_handle, 8);
					}
				}
				const bool result = func(a_handle);
				for (const auto kind : { Kind::kCollision, Kind::kFootstep }) {
					if (InPool(PoolOf(kind), a_handle)) {
						if (result && !g_cut) {
							g_stats[static_cast<int>(kind)].freeSlot.fetch_add(1, std::memory_order_relaxed);
						}
					}
				}
				return result;
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		bool AllBusy(const RE::BSTArray<Entry>* a_pool)
		{
			for (auto& entry : *a_pool) {
				if (!entry.sound.IsValid()) {
					return false;
				}
			}
			return true;
		}

		struct Pick
		{
			static bool thunk(void* a_pool, void* a_sound, void* a_position, void* a_follow)
			{
				int  kind = -1;
				bool full = false;
				if (g_collision && a_pool == g_collision) {
					kind = 0;
				} else if (g_footsteps && a_pool == g_footsteps) {
					kind = 1;
				}
				if (kind >= 0) {
					const auto* pool = PoolOf(static_cast<Kind>(kind));
					full = !pool->empty() && AllBusy(pool);
				}
				g_started = false;
				g_cut = false;
				const bool result = func(a_pool, a_sound, a_position, a_follow);
				if (kind >= 0 && !g_started && full) {
					auto& stats = g_stats[kind];
					stats.dropped.fetch_add(1, std::memory_order_relaxed);
					stats.droppedTick.store(GetTickCount64(), std::memory_order_relaxed);
				}
				return result;
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		std::uintptr_t FunctionStart(std::uintptr_t a_address)
		{
			DWORD64 imageBase = 0;
			auto*   entry = RtlLookupFunctionEntry(a_address, &imageBase, nullptr);
			while (entry) {
				const auto* info = reinterpret_cast<const std::uint8_t*>(imageBase + entry->UnwindData);
				if (!((info[0] >> 3) & UNW_FLAG_CHAININFO)) {
					return static_cast<std::uintptr_t>(imageBase + entry->BeginAddress);
				}
				const auto codes = static_cast<std::size_t>(info[2]);
				entry = reinterpret_cast<PRUNTIME_FUNCTION>(const_cast<std::uint8_t*>(info + 4 + 2 * ((codes + 1) & ~std::size_t{ 1 })));
			}
			return 0;
		}

		void InstallPick(std::uintptr_t a_inside)
		{
			constexpr std::array<std::uint8_t, 8> kStart{ 0x48, 0x89, 0x6C, 0x24, 0x20, 0x41, 0x54, 0x41 };
			const auto start = FunctionStart(a_inside);
			if (!start || std::memcmp(reinterpret_cast<const void*>(start), kStart.data(), kStart.size()) != 0) {
				logger::error("Pool slot picker not found; no \"didn't play\" count");
				return;
			}
			const auto  text = REL::Module::get().segment(REL::Segment::textx);
			const auto* begin = reinterpret_cast<const std::uint8_t*>(text.address());
			std::vector<std::uintptr_t> calls;
			for (std::size_t i = 0; i + 5 <= text.size(); ++i) {
				if (begin[i] != 0xE8) {
					continue;
				}
				std::int32_t rel;
				std::memcpy(&rel, begin + i + 1, 4);
				if (reinterpret_cast<std::uintptr_t>(begin + i) + 5 + rel == start) {
					calls.push_back(reinterpret_cast<std::uintptr_t>(begin + i));
				}
			}
			if (calls.size() != 2) {
				logger::error("Pool slot picker called {} times (2 expected); no \"didn't play\" count", calls.size());
				return;
			}
			Pick::func = SKSE::GetTrampoline().write_call<5>(calls[0], Pick::thunk);
			SKSE::GetTrampoline().write_call<5>(calls[1], Pick::thunk);
			logger::info("Pool slot picker hooked (\"didn't play\" count)");
		}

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
			InstallPick(found[0] + 18);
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
			logger::info("Replaced sounds fade out: {}", Settings::GetSingleton().fade ? "on" : "off");
		}
	}

	void Install()
	{
		SKSE::AllocTrampoline(56);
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
		grow(entries, kReserved);
		g_collision = &entries;
		SetSlots(Kind::kCollision, Settings::GetSingleton().slots);
		logger::info("Collision sound slots: {} -> {} ({} reserved)", before, entries.size(), kReserved);

		auto& footsteps = *reinterpret_cast<RE::BSTArray<Entry>*>(collision - sizeof(RE::BSTArray<Entry>));
		if (footsteps.size() != 8 || footsteps.capacity() < 8 || footsteps.data() == nullptr) {
			logger::error("Footstep sound pool not as expected (size {}); slots not changed", footsteps.size());
			return;
		}
		const auto footBefore = footsteps.size();
		grow(footsteps, kReserved);
		g_footsteps = &footsteps;
		SetSlots(Kind::kFootstep, Settings::GetSingleton().footstepSlots);
		logger::info("Footstep sound slots: {} -> {} ({} reserved)", footBefore, footsteps.size(), kReserved);
	}

	void SetSlots(Kind a_kind, std::uint32_t a_slots)
	{
		auto* pool = PoolOf(a_kind);
		if (!pool || pool->capacity() < kReserved) {
			return;
		}
		std::scoped_lock lock(g_resize);
		const auto       target = std::clamp(a_slots, a_kind == Kind::kCollision ? 6u : 8u, kReserved);
		auto&            size = SizeOf(*pool);
		const auto       before = std::atomic_ref(size).load();
		if (target == before) {
			return;
		}
		std::atomic_ref(size).store(target);
		const bool fade = Settings::GetSingleton().fade;
		for (auto i = target; i < before; ++i) {
			auto& sound = pool->data()[i].sound;
			if (sound.IsValid()) {
				if (!fade) {
					Release(&sound);
				} else {
					sound.FadeOutAndRelease(100);
				}
			}
		}
	}

	Snapshot Read(Kind a_kind)
	{
		Snapshot    snapshot;
		const auto* pool = PoolOf(a_kind);
		const auto& stats = g_stats[static_cast<int>(a_kind)];
		if (pool) {
			snapshot.size = (std::min)(pool->size(), static_cast<std::uint32_t>(snapshot.busy.size()));
			for (std::uint32_t i = 0; i < snapshot.size; ++i) {
				snapshot.busy[i] = (*pool)[i].sound.IsValid();
				snapshot.cutTick[i] = stats.cutTick[i].load(std::memory_order_relaxed);
			}
		}
		snapshot.freeSlot = stats.freeSlot.load(std::memory_order_relaxed);
		snapshot.cut = stats.cut.load(std::memory_order_relaxed);
		snapshot.dropped = stats.dropped.load(std::memory_order_relaxed);
		snapshot.droppedTick = stats.droppedTick.load(std::memory_order_relaxed);
		return snapshot;
	}
}
