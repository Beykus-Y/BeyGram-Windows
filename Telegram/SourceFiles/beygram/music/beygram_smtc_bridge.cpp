/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/music/beygram_smtc_bridge.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QMetaObject>
#include <QtWidgets/QWidget>

#ifdef Q_OS_WIN
#include "base/platform/win/base_windows_winrt.h"
#include <windows.h>
#include <systemmediatransportcontrolsinterop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.Streams.h>
#endif // Q_OS_WIN

namespace BeyGram::Music {

struct SmtcBridge::Impl {
#ifdef Q_OS_WIN
	winrt::Windows::Media::SystemMediaTransportControls smtc{ nullptr };
	winrt::event_token buttonToken{};
#endif // Q_OS_WIN
};

SmtcBridge::SmtcBridge(QObject *parent)
: QObject(parent)
, _impl(std::make_unique<Impl>()) {
}

SmtcBridge::~SmtcBridge() {
#ifdef Q_OS_WIN
	base::WinRT::Try([&] {
		if (_impl->smtc) {
			_impl->smtc.ButtonPressed(_impl->buttonToken);
			_impl->smtc.IsEnabled(false);
			_impl->smtc = nullptr;
		}
	});
#endif // Q_OS_WIN
	uninstallGlobalMediaKeys();
}

void SmtcBridge::attachWindow(QWidget *window) {
	if (!window) {
		return;
	}
#ifdef Q_OS_WIN
	const auto hwnd = reinterpret_cast<HWND>(window->winId());
	if (!hwnd) {
		return;
	}
	base::WinRT::Try([&] {
		using namespace winrt::Windows::Media;
		const auto interop = winrt::get_activation_factory<
			SystemMediaTransportControls,
			ISystemMediaTransportControlsInterop>();
		SystemMediaTransportControls controls{ nullptr };
		if (SUCCEEDED(interop->GetForWindow(
				hwnd,
				winrt::guid_of<SystemMediaTransportControls>(),
				winrt::put_abi(controls))) && controls) {
			controls.IsEnabled(true);
			controls.IsPlayEnabled(true);
			controls.IsPauseEnabled(true);
			controls.IsNextEnabled(true);
			controls.IsPreviousEnabled(true);
			controls.IsStopEnabled(true);
			_impl->buttonToken = controls.ButtonPressed([this](
					const SystemMediaTransportControls &,
					const SystemMediaTransportControlsButtonPressedEventArgs &args) {
				const auto btn = args.Button();
				QMetaObject::invokeMethod(this, [this, btn] {
					using B = SystemMediaTransportControlsButton;
					if ((btn == B::Play || btn == B::Pause) && _onPlayPause) {
						_onPlayPause();
					} else if (btn == B::Next && _onNext) {
						_onNext();
					} else if (btn == B::Previous && _onPrevious) {
						_onPrevious();
					} else if (btn == B::Stop && _onStop) {
						_onStop();
					}
				}, Qt::QueuedConnection);
			});
			_impl->smtc = controls;
		}
	});
#endif // Q_OS_WIN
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
#ifdef Q_OS_WIN
	base::WinRT::Try([&] {
		if (!_impl->smtc) {
			return;
		}
		using namespace winrt::Windows::Media;
		using namespace winrt::Windows::Foundation;
		using namespace winrt::Windows::Storage::Streams;

		_impl->smtc.PlaybackStatus(meta.playing
			? MediaPlaybackStatus::Playing
			: MediaPlaybackStatus::Paused);

		auto updater = _impl->smtc.DisplayUpdater();
		updater.Type(MediaPlaybackType::Music);
		auto props = updater.MusicProperties();
		props.Title(meta.title.toStdWString());
		props.Artist(meta.artist.toStdWString());
		props.AlbumTitle(meta.album.toStdWString());
		if (!meta.artworkUrl.isEmpty() && meta.artworkUrl.startsWith(u"http"_q)) {
			updater.Thumbnail(RandomAccessStreamReference::CreateFromUri(
				Uri(meta.artworkUrl.toStdWString())));
		}
		updater.Update();
	});
#endif // Q_OS_WIN
}

void SmtcBridge::clearMetadata() {
	_lastMeta = {};
#ifdef Q_OS_WIN
	base::WinRT::Try([&] {
		if (!_impl->smtc) {
			return;
		}
		_impl->smtc.PlaybackStatus(
			winrt::Windows::Media::MediaPlaybackStatus::Stopped);
		_impl->smtc.DisplayUpdater().ClearAll();
		_impl->smtc.DisplayUpdater().Update();
	});
#endif // Q_OS_WIN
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
