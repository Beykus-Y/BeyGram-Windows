/*
This file is part of BeyGram Desktop, a fork of Telegram Desktop.
See LICENSE and LEGAL for licensing information.
*/
#pragma once

class QObject;

namespace Core::BeyGramOta {

// Called only for the primary normal desktop instance.
void StartBackgroundCheck(QObject *owner);
enum class Startup { None, Relaunch, RepairRequired };
[[nodiscard]] Startup PrepareStagedLaunch();
void LaunchPreparedAfterShutdown();

} // namespace Core::BeyGramOta
