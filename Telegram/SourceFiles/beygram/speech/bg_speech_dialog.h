/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtWidgets/QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTextEdit;

namespace BeyGram::Speech {

class BgSpeechDialog final : public QDialog {
public:
	explicit BgSpeechDialog(
		const QString &tdataDir,
		QWidget *parent = nullptr);

	void transcribeAudioFile(const QString &audioPath);

private:
	QString _tdataDir;
	QLabel *_workerStatus = nullptr;
	QComboBox *_langBox = nullptr;
	QLineEdit *_modelPath = nullptr;
	QProgressBar *_progress = nullptr;
	QTextEdit *_outputText = nullptr;
	QPushButton *_cancelBtn = nullptr;

};

} // namespace BeyGram::Speech
