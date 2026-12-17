/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QAbstractNativeEventFilter>
#include <QtCore/QObject>
#include <QtCore/QString>

#include <functional>

namespace BeyGram::Music {

struct SmtcMetadata {
	QString title;
	QString artist;
	QString album;
	bool playing = false;
	qint64 durationMs = 0;
	qint64 positionMs = 0;
};

class SmtcBridge final
	: public QObject
	, public QAbstractNativeEventFilter {
public:
	explicit SmtcBridge(QObject *parent = nullptr);
	~SmtcBridge() override;

	void installGlobalMediaKeys();
	void uninstallGlobalMediaKeys();

	void updateMetadata(const SmtcMetadata &meta);
	void clearMetadata();

	void setCallbacks(
		std::function<void()> onPlayPause,
		std::function<void()> onNext,
		std::function<void()> onPrevious,
		std::function<void()> onStop);

	bool nativeEventFilter(
		const QByteArray &eventType,
		void *message,
		qintptr *result) override;

private:
	bool _installed = false;
	SmtcMetadata _lastMeta;
	std::function<void()> _onPlayPause;
	std::function<void()> _onNext;
	std::function<void()> _onPrevious;
	std::function<void()> _onStop;

};

} // namespace BeyGram::Music
