// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include <QtCore/QPointer>
#include <QtGui/QPixmap>

class QPainter;
class QWidget;

namespace Ui {
class ChatTheme;
} // namespace Ui

namespace AyuGlass {

class LockBackdrop final {
public:
	explicit LockBackdrop(not_null<QWidget*> owner);
	~LockBackdrop();

	[[nodiscard]] not_null<QWidget*> owner() const;

	void paint(QPainter &p, QRect clip);
	void paintAbove(QPainter &p, not_null<QWidget*> widget);
	void paintCard(QPainter &p, QRect rect, float64 radius);

private:
	void refresh();
	void invalidate();
	void prepare();
	void paintWallpaper(QPainter &p, QSize size, QRect clip);

	const not_null<QWidget*> _owner;
	const std::unique_ptr<Ui::ChatTheme> _theme;
	QPixmap _blurred;

	rpl::lifetime _lifetime;

};

[[nodiscard]] LockBackdrop *FindLock(not_null<QWidget*> widget);
void WatchLocks(not_null<QWidget*> widget);

} // namespace AyuGlass
