// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/utils/yoru_people.h"

#include "logs.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace YoruPeople {
namespace {

constexpr auto kAddress = "https://raw.githubusercontent.com/KHXRVA/Yoru-iOS/yoru/Yoru/people.json";
constexpr auto kPeriod = 60 * 60 * 1000;
constexpr auto kTimeout = 20 * 1000;
constexpr auto kMaxSize = 1024 * 1024;

base::flat_set<ID> Developers;
base::flat_set<ID> Supporters;

[[nodiscard]] base::flat_set<ID> Parse(const QJsonValue &value) {
	auto result = base::flat_set<ID>();
	for (const auto &item : value.toArray()) {
		if (const auto id = item.toVariant().toLongLong(); id > 0) {
			result.emplace(id);
		}
	}
	return result;
}

class Loader final : public QObject {
public:
	Loader() {
		connect(&_timer, &QTimer::timeout, this, [=] { load(); });
		_timer.start(kPeriod);
		load();
	}

private:
	void load() {
		auto request = QNetworkRequest(QUrl(QString::fromLatin1(kAddress)));
		request.setTransferTimeout(kTimeout);
		request.setAttribute(
			QNetworkRequest::CacheLoadControlAttribute,
			QNetworkRequest::AlwaysNetwork);
		const auto reply = _manager.get(request);
		connect(reply, &QNetworkReply::finished, this, [=] {
			reply->deleteLater();
			if (reply->error() != QNetworkReply::NoError) {
				LOG(("Yoru People: could not load the list, %1."
					).arg(int(reply->error())));
				return;
			}
			const auto document = QJsonDocument::fromJson(
				reply->read(kMaxSize));
			if (!document.isObject()) {
				return;
			}
			const auto object = document.object();
			Developers = Parse(object.value(u"developers"_q));
			Supporters = Parse(object.value(u"supporters"_q));
		});
	}

	QNetworkAccessManager _manager;
	QTimer _timer;

};

std::unique_ptr<Loader> Global;

} // namespace

void Start() {
	Global = std::make_unique<Loader>();
}

void Finish() {
	Global = nullptr;
}

bool IsDeveloper(ID id) {
	return Developers.contains(id);
}

bool IsSupporter(ID id) {
	return Supporters.contains(id);
}

} // namespace YoruPeople
