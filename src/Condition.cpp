#include "PCH.h"
#include "Condition.h"
#include "Settings.h"
#include "Pool.h"

#include <thread>

namespace Condition
{
	namespace
	{
		constexpr auto kInterval = std::chrono::milliseconds(250);

		std::atomic<bool> g_queued{ false };

		std::uint32_t Current()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return Settings::kExterior;
			}
			if (player->IsInCombat()) {
				return Settings::kCombat;
			}
			if (player->IsOnMount()) {
				return Settings::kMount;
			}
			const auto* cell = player->GetParentCell();
			return cell && cell->IsInteriorCell() ? Settings::kInterior : Settings::kExterior;
		}

		void Update()
		{
			auto&      settings = Settings::GetSingleton();
			const auto now = Current();
			const auto before = settings.condition.exchange(now);
			if (before != now && settings.perCondition) {
				logger::info("Condition: {} -> {} ({} collision sound slots, {} footstep sound slots)", Settings::kConditionNames[before], Settings::kConditionNames[now],
					settings.CollisionTarget(), settings.FootstepTarget());
			}
			Apply();
		}
	}

	void Apply()
	{
		auto& settings = Settings::GetSingleton();
		Pool::SetSlots(Pool::Kind::kCollision, settings.CollisionTarget());
		Pool::SetSlots(Pool::Kind::kFootstep, settings.FootstepTarget());
	}

	void Start()
	{
		auto* tasks = SKSE::GetTaskInterface();
		if (!tasks) {
			logger::error("Condition: no SKSE task interface; exterior slot counts used everywhere in per condition mode");
			return;
		}
		std::thread([tasks] {
			for (;;) {
				std::this_thread::sleep_for(kInterval);
				if (!g_queued.exchange(true)) {
					tasks->AddTask([] {
						Update();
						g_queued = false;
					});
				}
			}
		}).detach();
		logger::info("Condition: checking combat / mount / interior / exterior every {} ms", kInterval.count());
	}
}
