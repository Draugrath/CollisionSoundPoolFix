#pragma once

#include "PCH.h"

class Settings
{
public:
	static Settings& GetSingleton()
	{
		static Settings instance;
		return instance;
	}

	static constexpr const char* kPath = "Data/SKSE/Plugins/SoundPoolLimitFix.ini";

	void Load()
	{
		std::ifstream file(kPath);
		std::string   line;
		while (std::getline(file, line)) {
			const auto equals = line.find('=');
			if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[' || equals == std::string::npos) {
				continue;
			}
			const auto key = Trim(line.substr(0, equals));
			const auto value = Trim(line.substr(equals + 1));
			if (key == "iSlots") {
				slots = static_cast<std::uint32_t>(std::clamp(std::atoi(value.c_str()), 6, 64));
			} else if (key == "iFootstepSlots") {
				footstepSlots = static_cast<std::uint32_t>(std::clamp(std::atoi(value.c_str()), 8, 64));
			} else if (key == "iFadeOutMs") {
				fadeMs = static_cast<std::uint32_t>(std::clamp(std::atoi(value.c_str()), 0, 200));
			} else if (key == "bVolumeCompensation") {
				compensate = std::atoi(value.c_str()) != 0;
			}
		}
		logger::info("Settings: {} collision sound slots, {} footstep sound slots, {} ms fade out, volume compensation {}", slots, footstepSlots, fadeMs, compensate ? "on" : "off");
	}

	std::uint32_t slots{ 24 };
	std::uint32_t footstepSlots{ 24 };
	std::uint32_t fadeMs{ 30 };
	bool          compensate{ true };

private:
	static std::string Trim(const std::string& a_text)
	{
		const auto first = a_text.find_first_not_of(" \t\r");
		if (first == std::string::npos) {
			return {};
		}
		const auto last = a_text.find_last_not_of(" \t\r");
		return a_text.substr(first, last - first + 1);
	}
};
