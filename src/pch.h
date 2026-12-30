#pragma once

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <array>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The Windows headers define ERROR as a macro, which breaks REX::ERROR.
#ifdef ERROR
#	undef ERROR
#endif

// Same for PlaySound and RE::PlaySound.
#ifdef PlaySound
#	undef PlaySound
#endif

using namespace std::literals;
