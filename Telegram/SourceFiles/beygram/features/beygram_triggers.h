/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QString>

#include <vector>

namespace BeyGram::Features {

struct TriggerRule {
	QString pattern;
	bool isRegex = false;
	bool caseSensitive = false;
	bool enabled = true;
};

class TriggerWordsEngine final {
public:
	static TriggerWordsEngine &Instance();

	void load(const QString &tdataDir);
	void save(const QString &tdataDir) const;

	[[nodiscard]] const std::vector<TriggerRule> &rules() const { return _rules; }
	void setRules(std::vector<TriggerRule> rules);
	void addRule(TriggerRule rule);
	void clearRules();

	[[nodiscard]] bool matchesMessage(const QString &text) const;

private:
	TriggerWordsEngine() = default;

	std::vector<TriggerRule> _rules;

};

} // namespace BeyGram::Features
