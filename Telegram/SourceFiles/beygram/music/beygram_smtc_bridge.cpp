/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/music/beygram_smtc_bridge.h"

#include <QtCore/QCoreApplication>

#ifdef Q_OS_WIN
#include <windows.h>
#endif // Q_OS_WIN

namespace BeyGram::Music {

SmtcBridge::SmtcBridge(QObject *parent)
: QObject(parent) {
}

SmtcBridge::~SmtcBridge() {
	uninstallGlobalMediaKeys();
}

void SmtcBridge::installGlobalMediaKeys() {
	if (_installed || !QCoreApplication::instance()) {
		return;
	}
	QCoreApplication::instance()->installNativeEventFilter(this);
	_installed = true;
}

void SmtcBridge::uninstallGlobalMediaKeys() {
	if (!_installed || !QCoreApplication::instance()) {
		return;
	}
	QCoreApplication::instance()->removeNativeEventFilter(this);
	_installed = false;
}

void SmtcBridge::updateMetadata(const SmtcMetadata &meta) {
	_lastMeta = meta;
}

void SmtcBridge::clearMetadata() {
	_lastMeta = {};
}

void SmtcBridge::setCallbacks(
		std::function<void()> onPlayPause,
		std::function<void()> onNext,
		std::function<void()> onPrevious,
		std::function<void()> onStop) {
	_onPlayPause = std::move(onPlayPause);
	_onNext = std::move(onNext);
	_onPrevious = std::move(onPrevious);
	_onStop = std::move(onStop);
}

bool SmtcBridge::nativeEventFilter(
		const QByteArray &eventType,
		void *message,
		qintptr *result) {
	Q_UNUSED(eventType);
	Q_UNUSED(result);
#ifdef Q_OS_WIN
	const auto *msg = static_cast<const MSG*>(message);
	if (!msg || msg->message != WM_APPCOMMAND) {
		return false;
	}
	const auto cmd = GET_APPCOMMAND_LPARAM(msg->lParam);
	switch (cmd) {
	case APPCOMMAND_MEDIA_PLAY_PAUSE:
	case APPCOMMAND_MEDIA_PLAY:
	case APPCOMMAND_MEDIA_PAUSE:
		if (_onPlayPause) {
			_onPlayPause();
		}
		return true;
	case APPCOMMAND_MEDIA_NEXTTRACK:
		if (_onNext) {
			_onNext();
		}
		return true;
	case APPCOMMAND_MEDIA_PREVIOUSTRACK:
		if (_onPrevious) {
			_onPrevious();
		}
		return true;
	case APPCOMMAND_MEDIA_STOP:
		if (_onStop) {
			_onStop();
		}
		return true;
	default:
		break;
	}
#else
	Q_UNUSED(message);
#endif // Q_OS_WIN
	return false;
}

} // namespace BeyGram::Music
