/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/features/beygram_triggers.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>

namespace BeyGram::Features {

TriggerWordsEngine &TriggerWordsEngine::Instance() {
	static TriggerWordsEngine instance;
	return instance;
}

void TriggerWordsEngine::load(const QString &tdataDir) {
	if (tdataDir.isEmpty()) {
		return;
	}
	QFile file(QDir(tdataDir).filePath(u"beygram-features.json"_q));
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto root = QJsonDocument::fromJson(file.readAll()).object();
	const auto arr = root.value(u"trigger_words"_q).toArray();
	_rules.clear();
	for (const auto &v : arr) {
		const auto o = v.toObject();
		TriggerRule r;
		r.pattern = o.value(u"pattern"_q).toString();
		r.isRegex = o.value(u"regex"_q).toBool(false);
		r.caseSensitive = o.value(u"case_sensitive"_q).toBool(false);
		r.enabled = o.value(u"enabled"_q).toBool(true);
		if (!r.pattern.isEmpty()) {
			_rules.push_back(std::move(r));
		}
	}
}

void TriggerWordsEngine::save(const QString &tdataDir) const {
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

	QJsonArray arr;
	for (const auto &r : _rules) {
		QJsonObject o;
		o.insert(u"pattern"_q, r.pattern);
		o.insert(u"regex"_q, r.isRegex);
		o.insert(u"case_sensitive"_q, r.caseSensitive);
		o.insert(u"enabled"_q, r.enabled);
		arr.append(o);
	}
	root.insert(u"trigger_words"_q, arr);

	QFile file(path);
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	}
}

void TriggerWordsEngine::setRules(std::vector<TriggerRule> rules) {
	_rules = std::move(rules);
}

void TriggerWordsEngine::addRule(TriggerRule rule) {
	if (!rule.pattern.isEmpty()) {
		_rules.push_back(std::move(rule));
	}
}

void TriggerWordsEngine::clearRules() {
	_rules.clear();
}

bool TriggerWordsEngine::matchesMessage(const QString &text) const {
	if (text.isEmpty()) {
		return false;
	}
	for (const auto &r : _rules) {
		if (!r.enabled || r.pattern.isEmpty()) {
			continue;
		}
		if (r.isRegex) {
			const auto opts = r.caseSensitive
				? QRegularExpression::NoPatternOption
				: QRegularExpression::CaseInsensitiveOption;
			const QRegularExpression re(r.pattern, opts);
			if (re.isValid() && re.match(text).hasMatch()) {
				return true;
			}
		} else {
			const auto cs = r.caseSensitive
				? Qt::CaseSensitive
				: Qt::CaseInsensitive;
			if (text.contains(r.pattern, cs)) {
				return true;
			}
		}
	}
	return false;
}

} // namespace BeyGram::Features
