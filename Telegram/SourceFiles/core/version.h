/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "base/const_string.h"

#include "core/beygram.h"

#define TDESKTOP_REQUESTED_ALPHA_VERSION (0ULL)

#ifdef TDESKTOP_ALLOW_CLOSED_ALPHA
#define TDESKTOP_ALPHA_VERSION TDESKTOP_REQUESTED_ALPHA_VERSION
#else // TDESKTOP_ALLOW_CLOSED_ALPHA
#define TDESKTOP_ALPHA_VERSION (0ULL)
#endif // TDESKTOP_ALLOW_CLOSED_ALPHA

// used in Updater.cpp and Setup.iss for Windows
constexpr auto AppId = "{D8BC1A0E-3993-456E-8DC0-F5D891C562E6}"_cs;
constexpr auto AppNameOld = "BeyGram Desktop (Legacy)"_cs;
constexpr auto AppName = "BeyGram Desktop"_cs;
constexpr auto AppFile = "BeyGram"_cs;

// Technical version of the Telegram Desktop base. It is what the app reports
// to the server and what local settings compatibility checks use, so it stays
// the upstream value even though BeyGram has its own display version.
constexpr auto AppVersion = 7005001;
constexpr auto AppVersionStr = "7.5.1";
constexpr auto AppBetaVersion = false;
constexpr auto AppAlphaVersion = TDESKTOP_ALPHA_VERSION;
