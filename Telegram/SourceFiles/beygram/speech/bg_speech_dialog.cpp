/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/speech/bg_speech_dialog.h"

#include "beygram/speech/bg_speech_engine.h"
#include "lang/lang_keys.h"

#include <QtWidgets/QComboBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTextEdit>
#include <QtWidgets/QVBoxLayout>

namespace BeyGram::Speech {

BgSpeechDialog::BgSpeechDialog(
	const QString &tdataDir,
	QWidget *parent)
: QDialog(parent)
, _tdataDir(tdataDir) {
	setWindowTitle(tr::lng_beygram_speech_title(tr::now));
	resize(460, 340);

	auto &engine = BgSpeechEngine::Instance();
	engine.setDataDir(_tdataDir);
	engine.loadConfig();

	auto *root = new QVBoxLayout(this);
	root->setSpacing(10);

	_workerStatus = new QLabel(
		engine.isWorkerAvailable()
			? tr::lng_beygram_speech_worker_ready(tr::now)
			: tr::lng_beygram_speech_worker_missing(tr::now),
		this);
	_workerStatus->setWordWrap(true);
	root->addWidget(_workerStatus);

	auto *cfgRow = new QHBoxLayout();
	_langBox = new QComboBox(this);
	_langBox->addItems({ u"auto"_q, u"ru"_q, u"en"_q });
	_langBox->setCurrentText(engine.config().language);
	_modelPath = new QLineEdit(engine.config().modelPath, this);
	_modelPath->setPlaceholderText(tr::lng_beygram_speech_model_placeholder(tr::now));
	auto *saveBtn = new QPushButton(tr::lng_settings_save(tr::now), this);
	cfgRow->addWidget(_langBox);
	cfgRow->addWidget(_modelPath, 1);
	cfgRow->addWidget(saveBtn);
	root->addLayout(cfgRow);

	_progress = new QProgressBar(this);
	_progress->setRange(0, 0);
	_progress->setVisible(false);
	root->addWidget(_progress);

	_outputText = new QTextEdit(this);
	_outputText->setReadOnly(true);
	root->addWidget(_outputText, 1);

	auto *actions = new QHBoxLayout();
	auto *pickAudioBtn = new QPushButton(tr::lng_beygram_speech_pick_file(tr::now), this);
	_cancelBtn = new QPushButton(tr::lng_cancel(tr::now), this);
	_cancelBtn->setEnabled(false);
	actions->addWidget(pickAudioBtn);
	actions->addWidget(_cancelBtn);
	root->addLayout(actions);

	QObject::connect(saveBtn, &QPushButton::clicked, this, [this] {
		auto cfg = BgSpeechEngine::Instance().config();
		cfg.language = _langBox->currentText();
		cfg.modelPath = _modelPath->text().trimmed();
		BgSpeechEngine::Instance().setConfig(cfg);
		BgSpeechEngine::Instance().saveConfig();
	});
	QObject::connect(pickAudioBtn, &QPushButton::clicked, this, [this] {
		const auto path = QFileDialog::getOpenFileName(
			this,
			tr::lng_beygram_speech_pick_file(tr::now));
		if (!path.isEmpty()) {
			transcribeAudioFile(path);
		}
	});
	QObject::connect(_cancelBtn, &QPushButton::clicked, this, [this] {
		BgSpeechEngine::Instance().cancel();
		_progress->setVisible(false);
		_cancelBtn->setEnabled(false);
	});
}

void BgSpeechDialog::transcribeAudioFile(const QString &audioPath) {
	_progress->setVisible(true);
	_cancelBtn->setEnabled(true);
	_outputText->clear();
	BgSpeechEngine::Instance().transcribeFile(
		audioPath,
		[this](bool ok, QString text) {
			_progress->setVisible(false);
			_cancelBtn->setEnabled(false);
			_outputText->setPlainText(ok ? text : (u"Error: "_q + text));
		});
}

} // namespace BeyGram::Speech
