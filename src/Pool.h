#pragma once

namespace Pool
{
	enum class Kind
	{
		kCollision,
		kFootstep
	};

	struct Snapshot
	{
		std::uint32_t                size{ 0 };
		std::array<bool, 64>         busy{};
		std::array<std::uint64_t, 64> cutTick{};
		std::uint64_t                freeSlot{ 0 };
		std::uint64_t                cut{ 0 };
		std::uint64_t                dropped{ 0 };
		std::uint64_t                droppedTick{ 0 };
	};

	void     Install();
	void     SetSlots(Kind a_kind, std::uint32_t a_slots);
	Snapshot Read(Kind a_kind);
}
