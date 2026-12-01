/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include "base/const_string.h"

namespace BeyGram {

// BeyGram Desktop product version. Independent from the Telegram Desktop
// base version in core/version.h, which stays technical and protocol-bound.
inline constexpr auto kVersion = "0.0.1.0"_cs;
inline constexpr auto kBaseName = "Telegram Desktop"_cs;
inline constexpr auto kBaseVersion = "7.4.7"_cs;

// Windows identity, kept apart from the official Telegram Desktop app.
inline constexpr auto kAppUserModelId = "BeyGram.BeyGramDesktop"_cs;
inline constexpr auto kAppUserModelIdStore = "BeyGram.BeyGramDesktop.Store"_cs;
inline constexpr auto kUrlSchemeShortName = "beygram"_cs;

// The toast activation CLSID lives in
// platform/win/windows_toast_activator.h, where DECLSPEC_UUID needs a literal.

inline constexpr auto kProjectUrl =
	"https://github.com/Beykus-Y/BeyGram-Windows"_cs;
inline constexpr auto kAboutNoteUrl =
	"https://github.com/Beykus-Y/BeyGram-Windows#readme"_cs;

} // namespace BeyGram