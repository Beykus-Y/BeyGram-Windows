/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/features/beygram_stealth.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTime>

namespace BeyGram::Features {

bool StealthSchedule::isActiveAtMinute(int minuteOfDay) const {
	if (!enabled) {
		return true;
	}
	if (startMinute == endMinute) {
		return true;
	}
	if (startMinute < endMinute) {
		return minuteOfDay >= startMinute && minuteOfDay < endMinute;
	}
	return minuteOfDay >= startMinute || minuteOfDay < endMinute;
}

StealthManager &StealthManager::Instance() {
	static StealthManager instance;
	return instance;
}

void StealthManager::load(const QString &tdataDir) {
	if (tdataDir.isEmpty()) {
		return;
	}
	QFile file(QDir(tdataDir).filePath(u"beygram-features.json"_q));
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto root = QJsonDocument::fromJson(file.readAll()).object();
	const auto s = root.value(u"stealth"_q).toObject();
	if (!s.isEmpty()) {
		_policy.enabled = s.value(u"enabled"_q).toBool(false);
		_policy.hideReadReceipts = s.value(u"hide_read"_q).toBool(true);
		_policy.hideTypingAndUpload = s.value(u"hide_typing"_q).toBool(true);
		_policy.ghostOnlineMode = s.value(u"ghost_online"_q).toBool(false);

		const auto sched = s.value(u"schedule"_q).toObject();
		_policy.schedule.enabled = sched.value(u"enabled"_q).toBool(false);
		_policy.schedule.startMinute = sched.value(u"start_min"_q).toInt(23 * 60);
		_policy.schedule.endMinute = sched.value(u"end_min"_q).toInt(7 * 60);

		_policy.alwaysStealthPeers.clear();
		for (const auto &v : s.value(u"always_peers"_q).toArray()) {
			_policy.alwaysStealthPeers.insert(
				static_cast<uint64_t>(v.toInteger()));
		}
		_policy.neverStealthPeers.clear();
		for (const auto &v : s.value(u"never_peers"_q).toArray()) {
			_policy.neverStealthPeers.insert(
				static_cast<uint64_t>(v.toInteger()));
		}
	}
	const auto exp = root.value(u"experimental"_q).toObject();
	if (!exp.isEmpty()) {
		_policy.experimentalBgSpeech = exp.value(u"bg_speech"_q).toBool(false);
		_policy.experimentalBgCamera2 = exp.value(u"bg_camera2"_q).toBool(false);
	}
}

void StealthManager::save(const QString &tdataDir) const {
	if (tdataDir.isEmpty()) {
		return;
	}
	QDir().mkpath(tdataDir);
	const auto path = QDir(tdataDir).filePath(u"beygram-features.json"_q);
	QJsonObject root;
	{
		QFile existing(path);
		if (existing.open(QIODevice::ReadOnly)) {
			const auto doc = QJsonDocument::fromJson(existing.readAll());
			if (doc.isObject()) {
				root = doc.object();
			}
		}
	}

	QJsonObject s;
	s.insert(u"enabled"_q, _policy.enabled);
	s.insert(u"hide_read"_q, _policy.hideReadReceipts);
	s.insert(u"hide_typing"_q, _policy.hideTypingAndUpload);
	s.insert(u"ghost_online"_q, _policy.ghostOnlineMode);

	QJsonObject sched;
	sched.insert(u"enabled"_q, _policy.schedule.enabled);
	sched.insert(u"start_min"_q, _policy.schedule.startMinute);
	sched.insert(u"end_min"_q, _policy.schedule.endMinute);
	s.insert(u"schedule"_q, sched);

	QJsonArray alwaysArr;
	for (const auto id : _policy.alwaysStealthPeers) {
		alwaysArr.append(static_cast<qint64>(id));
	}
	s.insert(u"always_peers"_q, alwaysArr);

	QJsonArray neverArr;
	for (const auto id : _policy.neverStealthPeers) {
		neverArr.append(static_cast<qint64>(id));
	}
	s.insert(u"never_peers"_q, neverArr);
	root.insert(u"stealth"_q, s);

	QJsonObject exp;
	exp.insert(u"bg_speech"_q, _policy.experimentalBgSpeech);
	exp.insert(u"bg_camera2"_q, _policy.experimentalBgCamera2);
	root.insert(u"experimental"_q, exp);

	QFile file(path);
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	}
}

void StealthManager::setPolicy(const StealthPolicy &policy) {
	_policy = policy;
}

bool StealthManager::isStealthActiveNow() const {
	if (!_policy.enabled) {
		return false;
	}
	const auto now = QTime::currentTime();
	const auto minuteOfDay = now.hour() * 60 + now.minute();
	return _policy.schedule.isActiveAtMinute(minuteOfDay);
}

bool StealthManager::isEffectiveForPeer(uint64_t peerId) const {
	if (_policy.neverStealthPeers.contains(peerId)) {
		return false;
	}
	if (_policy.alwaysStealthPeers.contains(peerId)) {
		return true;
	}
	return isStealthActiveNow();
}

bool StealthManager::shouldSuppressReadReceipt(uint64_t peerId) const {
	return _policy.hideReadReceipts && isEffectiveForPeer(peerId);
}

bool StealthManager::shouldSuppressAction(uint64_t peerId) const {
	return _policy.hideTypingAndUpload && isEffectiveForPeer(peerId);
}

} // namespace BeyGram::Features
