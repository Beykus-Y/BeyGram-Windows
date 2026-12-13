/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QCheckBox>

namespace MTP {
struct ProxyData;
} // namespace MTP

class PreLaunchWindow : public QWidget {
public:
	PreLaunchWindow(QString title = QString());
	void activate();
	int basicSize() const {
		return _size;
	}
	~PreLaunchWindow();

	static PreLaunchWindow *instance();

protected:

	int _size = 0;

};

class PreLaunchLabel : public QLabel {
public:
	PreLaunchLabel(QWidget *parent);
	void setText(const QString &text);

protected:
	void contextMenuEvent(QContextMenuEvent *e) override;

};

class PreLaunchInput : public QLineEdit {
public:
	PreLaunchInput(QWidget *parent, bool password = false);

};

class PreLaunchLog : public QTextEdit {
public:
	PreLaunchLog(QWidget *parent);

};

class PreLaunchButton : public QPushButton {
public:
	PreLaunchButton(QWidget *parent, bool confirm = true);
	void setText(const QString &text);

};

class PreLaunchCheckbox : public QCheckBox {
public:
	PreLaunchCheckbox(QWidget *parent);
	void setText(const QString &text);

};

class NotStartedWindow : public PreLaunchWindow {
public:
	NotStartedWindow();

protected:
	void closeEvent(QCloseEvent *e) override;
	void resizeEvent(QResizeEvent *e) override;

private:
	void updateControls();

	PreLaunchLabel _label;
	PreLaunchLog _log;
	PreLaunchButton _close;

};

class LastCrashedWindow final : public PreLaunchWindow {
public:
	LastCrashedWindow(const QByteArray &crashdump, Fn<void()> launch);

protected:
	void closeEvent(QCloseEvent *e) override;

private:
	void refreshReport();

	QLabel _status;
	PreLaunchLog _report;
	PreLaunchCheckbox _includeUsername;
	PreLaunchButton _saveReport, _continue;
	QString _reportWithUsername;
	QString _usernameLine;
	Fn<void()> _launch;
};

class NetworkSettingsWindow : public PreLaunchWindow {

public:
	NetworkSettingsWindow(QWidget *parent, QString host, quint32 port, QString username, QString password);

	[[nodiscard]] rpl::producer<MTP::ProxyData> saveRequests() const;
	void save();

protected:
	void closeEvent(QCloseEvent *e);
	void resizeEvent(QResizeEvent *e);

private:
	void updateControls();

	PreLaunchLabel _hostLabel, _portLabel, _usernameLabel, _passwordLabel;
	PreLaunchInput _hostInput, _portInput, _usernameInput, _passwordInput;
	PreLaunchButton _save, _cancel;

	QWidget *_parent;

	rpl::event_stream<MTP::ProxyData> _saveRequests;

};
