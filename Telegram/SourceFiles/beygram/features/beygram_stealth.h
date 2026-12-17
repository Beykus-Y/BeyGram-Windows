/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QSet>
#include <QtCore/QString>

#include <cstdint>

namespace BeyGram::Features {

struct StealthSchedule {
	bool enabled = false;
	int startMinute = 23 * 60; // 23:00
	int endMinute = 7 * 60;    // 07:00

	[[nodiscard]] bool isActiveAtMinute(int minuteOfDay) const;
};

struct StealthPolicy {
	bool enabled = false;
	bool hideReadReceipts = true;
	bool hideTypingAndUpload = true;
	bool ghostOnlineMode = false;
	StealthSchedule schedule;
	QSet<uint64_t> alwaysStealthPeers;
	QSet<uint64_t> neverStealthPeers;

	// Experimental platform-adapted desktop flags stored alongside features.
	bool experimentalBgSpeech = false;
	bool experimentalBgCamera2 = false;
};

class StealthManager final {
public:
	static StealthManager &Instance();

	void load(const QString &tdataDir);
	void save(const QString &tdataDir) const;

	[[nodiscard]] const StealthPolicy &policy() const { return _policy; }
	void setPolicy(const StealthPolicy &policy);

	[[nodiscard]] bool isStealthActiveNow() const;
	[[nodiscard]] bool shouldSuppressReadReceipt(uint64_t peerId) const;
	[[nodiscard]] bool shouldSuppressAction(uint64_t peerId) const;

private:
	StealthManager() = default;
	[[nodiscard]] bool isEffectiveForPeer(uint64_t peerId) const;

	StealthPolicy _policy;

};

} // namespace BeyGram::Features
