#include "PCH.h"

#include <spdlog/sinks/basic_file_sink.h>

namespace
{
	using Entry = RE::BGSImpactManager::SoundHandlePool::HandleEntry;

	constexpr const char* kPath = "Data/SKSE/Plugins/SoundPoolLimitFixLite.ini";

	std::uint32_t g_slots = 24;
	std::uint32_t g_footstepSlots = 24;

	std::string Trim(const std::string& a_text)
	{
		const auto first = a_text.find_first_not_of(" \t\r");
		if (first == std::string::npos) {
			return {};
		}
		const auto last = a_text.find_last_not_of(" \t\r");
		return a_text.substr(first, last - first + 1);
	}

	void LoadSettings()
	{
		std::ifstream file(kPath);
		std::string   line;
		while (std::getline(file, line)) {
			const auto equals = line.find('=');
			if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[' || equals == std::string::npos) {
				continue;
			}
			const auto key = Trim(line.substr(0, equals));
			const auto value = std::atoi(Trim(line.substr(equals + 1)).c_str());
			if (key == "iSlots") {
				g_slots = static_cast<std::uint32_t>(std::clamp(value, 6, 64));
			} else if (key == "iFootstepSlots") {
				g_footstepSlots = static_cast<std::uint32_t>(std::clamp(value, 8, 64));
			}
		}
		logger::info("Settings: {} collision sound slots, {} footstep sound slots", g_slots, g_footstepSlots);
	}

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

	void Grow(RE::BSTArray<Entry>& a_entries, std::uint32_t a_target)
	{
		while (a_entries.size() < a_target) {
			Entry entry{};
			entry.timestamp = 0;
			entry.squaredAudibleFactor = (std::numeric_limits<float>::max)();
			a_entries.push_back(entry);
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
		const auto collision = found[0] + 7 + rel;

		auto& entries = *reinterpret_cast<RE::BSTArray<Entry>*>(collision);
		auto& footsteps = *reinterpret_cast<RE::BSTArray<Entry>*>(collision - sizeof(RE::BSTArray<Entry>));
		if (entries.size() != 6 || entries.data() == nullptr) {
			logger::error("Collision sound pool not as expected (size {}, another mod may have changed it); slots not changed", entries.size());
			return;
		}
		if (footsteps.size() != 8 || footsteps.capacity() < 8 || footsteps.data() == nullptr) {
			logger::error("Footstep sound pool not as expected (size {}, another mod may have changed it); slots not changed", footsteps.size());
			return;
		}

		Grow(entries, g_slots);
		logger::info("Collision sound slots: 6 -> {}", entries.size());
		Grow(footsteps, g_footstepSlots);
		logger::info("Footstep sound slots: 8 -> {}", footsteps.size());
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	if (auto path = logger::log_directory()) {
		*path /= "SoundPoolLimitFixLite.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("global log", std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
	}

	SKSE::Init(a_skse);
	logger::info("Loaded Lite | {} {}", REL::Module::IsVR() ? "VR" : REL::Module::IsAE() ? "AE" : "SE", REL::Module::get().version().string("."));

	LoadSettings();
	Install();
	return true;
}
