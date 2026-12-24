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
			} else if (key == "bFadeOut") {
				fade = std::atoi(value.c_str()) != 0;
			} else if (key == "bVolumeCompensation") {
				compensate = std::atoi(value.c_str()) != 0;
			} else if (key == "bOverlay") {
				overlay = std::atoi(value.c_str()) != 0;
			} else if (key == "iCollisionSoundTimeDelta") {
				timeDelta = std::clamp(std::atoi(value.c_str()), 0, 1000);
			} else if (key == "fMinSoundVel") {
				minSoundVel = std::clamp(static_cast<float>(std::atof(value.c_str())), 0.0f, 1000.0f);
			} else if (key == "fCollisionSoundHeavyThreshold") {
				heavyThreshold = std::clamp(static_cast<float>(std::atof(value.c_str())), 0.0f, 1000.0f);
			}
		}
		logger::info("Settings: {} collision sound slots, {} footstep sound slots, fade out {}, volume compensation {}", slots.load(), footstepSlots.load(), fade ? "on" : "off", compensate ? "on" : "off");
		logger::info("Settings: slot overlay {}", overlay ? "on" : "off");
		logger::info("Settings: iCollisionSoundTimeDelta {} ms, fMinSoundVel {}, fCollisionSoundHeavyThreshold {}", timeDelta, minSoundVel, heavyThreshold);
	}

	static RE::Setting* GameSetting(const char* a_name, bool a_log)
	{
		auto* collection = RE::INISettingCollection::GetSingleton();
		auto* setting = collection ? collection->GetSetting(a_name) : nullptr;
		if (!setting && a_log) {
			logger::error("Game settings: {} not found", a_name);
		}
		return setting;
	}

	void ApplyTimeDelta(bool a_log = false) const
	{
		if (auto* setting = GameSetting("iCollisionSoundTimeDelta:Audio", a_log)) {
			if (a_log) {
				logger::info("Game settings: iCollisionSoundTimeDelta {} -> {}", setting->data.i, timeDelta);
			}
			setting->data.i = timeDelta;
		}
	}

	void ApplyMinSoundVel(bool a_log = false) const
	{
		if (auto* setting = GameSetting("fMinSoundVel:Audio", a_log)) {
			if (a_log) {
				logger::info("Game settings: fMinSoundVel {} -> {}", setting->data.f, minSoundVel);
			}
			setting->data.f = minSoundVel;
		}
	}

	void ApplyHeavyThreshold(bool a_log = false) const
	{
		if (auto* setting = GameSetting("fCollisionSoundHeavyThreshold:Audio", a_log)) {
			if (a_log) {
				logger::info("Game settings: fCollisionSoundHeavyThreshold {} -> {}", setting->data.f, heavyThreshold);
			}
			setting->data.f = heavyThreshold;
		}
	}

	void ApplyGameSettings() const
	{
		ApplyTimeDelta(true);
		ApplyMinSoundVel(true);
		ApplyHeavyThreshold(true);
	}

	void Save() const
	{
		std::string text;
		{
			std::ifstream file(kPath, std::ios::binary);
			text.assign(std::istreambuf_iterator<char>(file), {});
		}
		Set(text, "iSlots", std::format("{}", slots.load()));
		Set(text, "iFootstepSlots", std::format("{}", footstepSlots.load()));
		Set(text, "bFadeOut", fade ? "1" : "0");
		Set(text, "bVolumeCompensation", compensate ? "1" : "0");
		Set(text, "bOverlay", overlay ? "1" : "0");
		Set(text, "iCollisionSoundTimeDelta", std::format("{}", timeDelta));
		Set(text, "fMinSoundVel", std::format("{:g}", minSoundVel));
		Set(text, "fCollisionSoundHeavyThreshold", std::format("{:g}", heavyThreshold));
		std::ofstream file(kPath, std::ios::binary | std::ios::trunc);
		file.write(text.data(), static_cast<std::streamsize>(text.size()));
		file.close();
		if (file) {
			logger::info("Settings saved: {} collision slots, {} footstep slots, fade out {}, compensation {}, iCollisionSoundTimeDelta {}, fMinSoundVel {}, fCollisionSoundHeavyThreshold {}", slots.load(), footstepSlots.load(),
				fade ? "on" : "off", compensate ? "on" : "off", timeDelta, minSoundVel, heavyThreshold);
		} else {
			logger::error("Settings not saved: {} could not be written", kPath);
		}
	}

	std::atomic<std::uint32_t> slots{ 24 };
	std::atomic<std::uint32_t> footstepSlots{ 24 };
	std::atomic<bool>          fade{ false };
	std::atomic<bool>          compensate{ true };
	std::atomic<bool>          overlay{ false };
	std::int32_t  timeDelta{ 150 };
	float         minSoundVel{ 60.0f };
	float         heavyThreshold{ 160.0f };

private:
	static void Set(std::string& a_text, std::string_view a_key, std::string_view a_value)
	{
		std::size_t at = 0;
		while (at < a_text.size()) {
			const auto end = a_text.find('\n', at);
			const auto lineEnd = end == std::string::npos ? a_text.size() : end;
			const auto line = std::string_view(a_text).substr(at, lineEnd - at);
			const auto equals = line.find('=');
			if (equals != std::string_view::npos && Trim(std::string(line.substr(0, equals))) == a_key) {
				auto valueEnd = lineEnd;
				if (valueEnd > at && a_text[valueEnd - 1] == '\r') {
					--valueEnd;
				}
				a_text.replace(at + equals + 1, valueEnd - (at + equals + 1), a_value);
				return;
			}
			at = lineEnd + 1;
		}
		if (!a_text.empty() && a_text.back() != '\n') {
			a_text += '\n';
		}
		a_text += std::format("{}={}\n", a_key, a_value);
	}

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
