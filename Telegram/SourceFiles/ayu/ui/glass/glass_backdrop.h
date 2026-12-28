// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "ui/style/style_core_color.h"

#include <QtCore/QPointer>
#include <QtGui/QPixmap>

class MainWidget;
class QPainter;
class QPainterPath;
class QWidget;

namespace Ui {
class ChatTheme;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace AyuGlass {

[[nodiscard]] bool Enabled();
[[nodiscard]] bool Under(not_null<QWidget*> widget);

class Backdrop final {
public:
	Backdrop(
		not_null<MainWidget*> content,
		not_null<Window::SessionController*> controller);
	~Backdrop();

	[[nodiscard]] not_null<QWidget*> content() const;
	[[nodiscard]] const QPixmap *blurred() const;
	[[nodiscard]] QBrush brush(not_null<QWidget*> widget);
	void invalidate();
	void captureLayer();
	void shadeLayer(not_null<QWidget*> widget, float64 opacity);
	void coverLayer(not_null<QWidget*> widget);
	void paintAround(QPainter &p, not_null<QWidget*> widget);
	void paintAbove(QPainter &p, not_null<QWidget*> widget);

private:
	void track(not_null<QWidget*> widget);
	void watch(not_null<QWidget*> widget);
	void updateAbove();
	bool paintCover(QPainter &p, not_null<QWidget*> widget);
	void prepare();
	void updatePanels();

	const not_null<MainWidget*> _content;
	const not_null<Window::SessionController*> _controller;
	std::vector<QPointer<QWidget>> _panels;
	Ui::ChatTheme *_theme = nullptr;
	QString _backgroundKey;
	QPixmap _pixmap;
	QPixmap _layerPixmap;
	QPointer<QWidget> _above;
	QPointer<QWidget> _layer;
	QPointer<QWidget> _cover;
	float64 _layerShade = 0.;
	QSize _size;
	bool _stale = true;

	rpl::lifetime _themeLifetime;
	rpl::lifetime _lifetime;

};

void Fill(
	QPainter &p,
	not_null<QWidget*> widget,
	QRect rect,
	const QColor &color);
void FillRounded(
	QPainter &p,
	not_null<QWidget*> widget,
	QRect rect,
	float64 radius,
	const QColor &color);
void FillBar(
	QPainter &p,
	not_null<QWidget*> widget,
	QRect rect,
	const QColor &color);
void FillKeyboard(
	QPainter &p,
	not_null<QWidget*> widget,
	QRect rect,
	const QColor &color);
void FillWindow(
	QPainter &p,
	not_null<QWidget*> widget,
	QRect rect,
	float64 radius,
	const QColor &color);
void CoverAbove(not_null<QWidget*> widget);
void FillNotification(QPainter &p, QRect rect, float64 radius);
bool FillBubble(QPainter &p, const QPainterPath &path);
void Underlay(
	not_null<QWidget*> widget,
	const style::color &color,
	int skip = 0);
bool FillPanel(
	QPainter &p,
	not_null<QWidget*> widget,
	QRect rect,
	float64 radius,
	const QColor &color);
[[nodiscard]] bool Active(not_null<QWidget*> widget);
[[nodiscard]] bool ActiveOver(
	not_null<QWidget*> widget,
	const style::color &panelBg);
void FillBase(
	QPainter &p,
	not_null<QWidget*> widget,
	QRect rect,
	const QColor &color);
void FillAround(QPainter &p, not_null<QWidget*> widget);
[[nodiscard]] QColor OuterColor();
void ReplaceBackground(not_null<QWidget*> widget);
[[nodiscard]] QRect TitleGeometry(not_null<QWidget*> owner);
void CoverTitle(not_null<QWidget*> owner, QPixmap image);
void UncoverTitle(not_null<QWidget*> owner);

} // namespace AyuGlass
