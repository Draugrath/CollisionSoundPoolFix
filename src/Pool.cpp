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
	}

	void Install()
	{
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
		auto& entries = *reinterpret_cast<RE::BSTArray<Entry>*>(found[0] + 7 + rel);

		const auto before = entries.size();
		const auto target = Settings::GetSingleton().slots;
		while (entries.size() < target) {
			Entry entry{};
			entry.timestamp = 0;
			entry.squaredAudibleFactor = (std::numeric_limits<float>::max)();
			entries.push_back(entry);
		}
		logger::info("Collision sound slots: {} -> {}", before, entries.size());
	}
}
