// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/plugins/plugin_names.h"

#include <QtCore/QStringList>

#include <algorithm>
#include <iterator>

namespace AyuPlugins {
namespace {

struct Similar {
	char16_t from;
	char16_t to;
};

constexpr Similar kSimilar[] = {
	{ u'0', u'o' },
	{ u'\u0430', u'a' },
	{ u'\u0433', u'r' },
	{ u'\u0435', u'e' },
	{ u'\u043E', u'o' },
	{ u'\u0440', u'p' },
	{ u'\u0441', u'c' },
	{ u'\u0443', u'y' },
	{ u'\u0445', u'x' },
	{ u'\u0455', u's' },
	{ u'\u0456', u'i' },
	{ u'\u04AF', u'y' },
	{ u'\u04BB', u'h' },
	{ u'\u0501', u'd' },
	{ u'\u051D', u'w' },
	{ u'\u03B1', u'a' },
	{ u'\u03BF', u'o' },
	{ u'\u03C5', u'u' },
	{ u'\u03B3', u'y' },
};

[[nodiscard]] QString Plain(const QString &text, bool latin) {
	const auto form = latin
		? QString::NormalizationForm_KD
		: QString::NormalizationForm_KC;
	auto result = QString();
	for (const auto original : text.normalized(form)) {
		const auto ch = (latin && original == u'\u03A5')
			? QChar(u'y')
			: original.toLower();
		const auto category = ch.category();
		if (category == QChar::Other_Format
			|| category == QChar::Mark_NonSpacing
			|| category == QChar::Mark_Enclosing) {
			continue;
		} else if (!ch.isLetterOrNumber()) {
			result.append(u' ');
			continue;
		}
		const auto i = latin
			? std::find_if(
				std::begin(kSimilar),
				std::end(kSimilar),
				[&](const Similar &pair) { return ch == pair.from; })
			: std::end(kSimilar);
		result.append((i != std::end(kSimilar)) ? QChar(i->to) : ch);
	}
	return result;
}

[[nodiscard]] bool Claims(
		const QString &plain,
		const QString &name,
		const QStringList &inside,
		const QStringList &endings) {
	const auto joined = QString(plain).remove(u' ');
	for (const auto &part : inside) {
		if (joined.contains(part)) {
			return true;
		}
	}
	for (const auto &word : plain.split(u' ', Qt::SkipEmptyParts)) {
		if (word == name) {
			return true;
		} else if (word.startsWith(name)) {
			const auto rest = word.mid(name.size());
			for (const auto &ending : endings) {
				if (rest.startsWith(ending)) {
					return true;
				}
			}
		}
	}
	return false;
}

} // namespace

bool ClaimsYoru(const QString &text) {
	static const auto kInside = QStringList{
		QStringLiteral("yorugram"),
		QStringLiteral("yoruhelp"),
		QStringLiteral("shxdw"),
	};
	static const auto kEndings = QStringList{
		QStringLiteral("android"),
		QStringLiteral("app"),
		QStringLiteral("bot"),
		QStringLiteral("channel"),
		QStringLiteral("chat"),
		QStringLiteral("client"),
		QStringLiteral("desktop"),
		QStringLiteral("dev"),
		QStringLiteral("ios"),
		QStringLiteral("news"),
		QStringLiteral("official"),
		QStringLiteral("plugin"),
		QStringLiteral("support"),
		QStringLiteral("team"),
	};
	static const auto kRussianInside = QStringList{
		QStringLiteral(u"\u0439\u043E\u0440\u0443\u0433\u0440\u0430\u043C"),
	};
	return Claims(
		Plain(text, true),
		QStringLiteral("yoru"),
		kInside,
		kEndings
	) || Claims(
		Plain(text, false),
		QStringLiteral(u"\u0439\u043E\u0440\u0443"),
		kRussianInside,
		{});
}

} // namespace AyuPlugins
