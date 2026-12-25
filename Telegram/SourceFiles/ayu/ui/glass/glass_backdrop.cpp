// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/glass/glass_backdrop.h"

#include "ayu/ayu_settings.h"
#include "mainwidget.h"
#include "ui/chat/chat_theme.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"
#include "ui/style/style_core_palette.h"
#include "window/section_widget.h"
#include "window/themes/window_theme.h"
#include "window/window_session_controller.h"

namespace AyuGlass {
namespace {

constexpr auto kDownscale = 8;
constexpr auto kBlurPasses = 2;
constexpr auto kEdgeOpacity = 0.14;

[[nodiscard]] Backdrop *Find(not_null<QWidget*> widget) {
	if (!Enabled()) {
		return nullptr;
	}
	for (auto i = widget.get(); i; i = i->parentWidget()) {
		if (const auto content = dynamic_cast<MainWidget*>(i)) {
			return content->glass();
		}
	}
	return nullptr;
}

[[nodiscard]] QColor Tint(QColor color) {
	const auto opacity = AyuSettings::getInstance().glassOpacity();
	color.setAlphaF(color.alphaF() * opacity / 100.);
	return color;
}

} // namespace

bool Enabled() {
	return AyuSettings::getInstance().glassPanels();
}

Backdrop::Backdrop(
	not_null<MainWidget*> content,
	not_null<Window::SessionController*> controller)
: _content(content)
, _controller(controller) {
	Window::Theme::Background()->updates(
	) | rpl::on_next([=](const Window::Theme::BackgroundUpdate &) {
		invalidate();
	}, _lifetime);

	style::PaletteChanged(
	) | rpl::on_next([=] {
		invalidate();
	}, _lifetime);

	rpl::merge(
		AyuSettings::getInstance().glassPanelsChanges() | rpl::to_empty,
		AyuSettings::getInstance().glassOpacityChanges() | rpl::to_empty
	) | rpl::on_next([=] {
		invalidate();
	}, _lifetime);
}

void Backdrop::invalidate() {
	_stale = true;
	updatePanels();
}

void Backdrop::updatePanels() {
	_panels.erase(
		ranges::remove_if(_panels, [](const QPointer<QWidget> &panel) {
			return panel.isNull();
		}),
		end(_panels));
	for (const auto &panel : _panels) {
		panel->update();
	}
	_content->update();
}

void Backdrop::prepare() {
	const auto theme = _controller->currentChatTheme();
	const auto &key = theme->background().key;
	const auto size = _content->size();
	const auto changed = (_theme != theme) || (_backgroundKey != key);
	if (!_stale && !changed && _size == size && !_pixmap.isNull()) {
		return;
	}
	if (changed) {
		const auto first = (_theme == nullptr);
		_theme = theme;
		_backgroundKey = key;
		_themeLifetime.destroy();
		theme->repaintBackgroundRequests(
		) | rpl::on_next([=] {
			invalidate();
		}, _themeLifetime);
		if (!first) {
			crl::on_main(_content.get(), [=] {
				updatePanels();
			});
		}
	}
	_stale = false;
	_size = size;
	if (size.isEmpty()) {
		_pixmap = QPixmap();
		return;
	}

	auto image = QImage(
		std::max(size.width() / kDownscale, 1),
		std::max(size.height() / kDownscale, 1),
		QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::black);
	{
		auto p = QPainter(&image);
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		p.scale(
			image.width() / float64(size.width()),
			image.height() / float64(size.height()));
		Window::SectionWidget::PaintBackground(
			p,
			theme,
			size,
			QRect(QPoint(), size));
	}
	for (auto i = 0; i != kBlurPasses; ++i) {
		image = Images::Blur(std::move(image), true);
	}
	_pixmap = QPixmap::fromImage(image.scaled(
		size,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation));
}

QBrush Backdrop::brush(not_null<QWidget*> widget) {
	const auto known = [&](const QPointer<QWidget> &panel) {
		return (panel.data() == widget.get());
	};
	if (!ranges::any_of(_panels, known)) {
		_panels.push_back(QPointer<QWidget>(widget.get()));
	}
	prepare();
	if (_pixmap.isNull()) {
		return QBrush();
	}
	const auto offset = widget->mapTo(_content.get(), QPoint());
	auto result = QBrush(_pixmap);
	result.setTransform(QTransform::fromTranslate(-offset.x(), -offset.y()));
	return result;
}

void Fill(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		const QColor &color) {
	const auto backdrop = Find(widget);
	if (!backdrop) {
		p.fillRect(rect, color);
		return;
	}
	p.fillRect(rect, backdrop->brush(widget));
	p.fillRect(rect, Tint(color));
}

void FillRounded(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		float64 radius,
		const QColor &color) {
	auto hq = PainterHighQualityEnabler(p);
	p.setPen(Qt::NoPen);
	const auto backdrop = Find(widget);
	if (!backdrop) {
		p.setBrush(color);
		p.drawRoundedRect(rect, radius, radius);
		return;
	}
	p.setBrush(backdrop->brush(widget));
	p.drawRoundedRect(rect, radius, radius);
	p.setBrush(Tint(color));
	p.drawRoundedRect(rect, radius, radius);

	auto edge = QLinearGradient(rect.topLeft(), rect.bottomLeft());
	auto light = QColor(255, 255, 255);
	light.setAlphaF(kEdgeOpacity);
	edge.setColorAt(0., light);
	light.setAlphaF(kEdgeOpacity / 4.);
	edge.setColorAt(1., light);
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(QBrush(edge), 1.));
	p.drawRoundedRect(
		QRectF(rect).marginsRemoved({ 0.5, 0.5, 0.5, 0.5 }),
		radius - 0.5,
		radius - 0.5);
	p.setPen(Qt::NoPen);
}

} // namespace AyuGlass
