// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>

#include <map>
#include <optional>
#include <set>
#include <unordered_map>
#include <vector>

namespace YoruRemote {

struct Answer {
	QByteArray body;
	qint64 certificate = 0;
};

struct Text {
	QString ru;
	QString en;
};

struct Badge {
	QString id;
	QString icon;
	quint32 color = 0;
	Text text;
};

struct Audience {
	bool limited = false;
	std::vector<qint64> ids;
};

struct News {
	QString id;
	std::vector<QString> systems;
	qint64 from = 0;
	qint64 until = 0;
	QString url;
	Audience audience;
	Text title;
	Text text;
};

struct Switch {
	QString feature;
	std::vector<QString> systems;
	qint64 min = 0;
	qint64 max = 0;
	qint64 until = 0;
	Audience audience;
	Text text;
};

struct Settings {
	qint64 time = 0;
	std::vector<QString> bots;
	QString support;
	std::vector<Badge> badges;
	std::unordered_map<qint64, int> people;
	std::vector<News> news;
	std::vector<Switch> switches;
	std::set<QString> verifiedPlugins;
	std::map<QString, Text> blockedPlugins;
};

struct Place {
	QString system;
	qint64 build = 0;
	qint64 now = 0;
	std::vector<qint64> accounts;
};

[[nodiscard]] QByteArray ReleaseKey();
[[nodiscard]] std::optional<Answer> Open(
	const std::vector<QString> &texts,
	const QByteArray &root,
	qint64 now,
	qint64 minCertificate);
[[nodiscard]] std::optional<Settings> Parse(const QByteArray &body);

[[nodiscard]] const News *FindNews(
	const Settings &settings,
	const Place &place,
	const std::vector<QString> &hidden);
[[nodiscard]] QString NewsKey(const News &news);
[[nodiscard]] const Switch *FindSwitch(
	const Settings &settings,
	const Place &place,
	const QString &feature);

} // namespace YoruRemote
