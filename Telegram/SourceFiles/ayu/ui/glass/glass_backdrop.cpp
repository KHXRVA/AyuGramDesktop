// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/glass/glass_backdrop.h"

#include "ayu/ayu_ui_settings.h"
#include "ayu/ayu_settings.h"
#include "base/event_filter.h"
#include "mainwidget.h"
#include "ui/chat/chat_theme.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"
#include "ui/style/style_core_palette.h"
#include "window/section_widget.h"
#include "window/themes/window_theme.h"
#include "window/window_session_controller.h"
#include "styles/style_ayu_styles.h"

namespace AyuGlass {
namespace {

constexpr auto kDownscale = 8;
constexpr auto kBlurPasses = 2;
constexpr auto kEdgeOpacity = 0.14;

std::vector<Backdrop*> Backdrops;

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

[[nodiscard]] Backdrop *FindInWindow(not_null<QWidget*> widget) {
	if (!Enabled()) {
		return nullptr;
	}
	const auto window = widget->window();
	const auto i = ranges::find_if(Backdrops, [&](Backdrop *backdrop) {
		return (backdrop->content()->window() == window);
	});
	return (i != end(Backdrops)) ? *i : nullptr;
}

[[nodiscard]] QColor Tint(QColor color) {
	const auto opacity = AyuSettings::getInstance().glassOpacity();
	color.setAlphaF(color.alphaF() * opacity / 100.);
	return color;
}

void Paint(
		QPainter &p,
		Backdrop *backdrop,
		not_null<QWidget*> widget,
		QRect rect,
		float64 radius,
		const QColor &color) {
	const auto brush = backdrop ? backdrop->brush(widget) : QBrush();
	const auto glass = (brush.style() != Qt::NoBrush);
	const auto tint = glass ? Tint(color) : color;
	if (radius <= 0.) {
		if (glass) {
			p.fillRect(rect, brush);
		}
		p.fillRect(rect, tint);
		return;
	}
	auto hq = PainterHighQualityEnabler(p);
	p.setPen(Qt::NoPen);
	if (glass) {
		p.setBrush(brush);
		p.drawRoundedRect(rect, radius, radius);
	}
	p.setBrush(tint);
	p.drawRoundedRect(rect, radius, radius);
	if (!glass) {
		return;
	}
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

} // namespace

bool Enabled() {
	return !AyuUiSettings::isClassicDesign()
		&& AyuSettings::getInstance().glassPanels();
}

bool Under(not_null<QWidget*> widget) {
	return (Find(widget) != nullptr);
}

Backdrop::Backdrop(
	not_null<MainWidget*> content,
	not_null<Window::SessionController*> controller)
: _content(content)
, _controller(controller) {
	Backdrops.push_back(this);

	_content->sizeValue() | rpl::skip(1) | rpl::on_next([=] {
		invalidate();
	}, _lifetime);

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

Backdrop::~Backdrop() {
	Backdrops.erase(ranges::remove(Backdrops, this), end(Backdrops));
}

not_null<QWidget*> Backdrop::content() const {
	return _content;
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
	auto result = QBrush(_pixmap);
	if (_content->isAncestorOf(widget)) {
		const auto offset = widget->mapTo(_content.get(), QPoint());
		result.setTransform(
			QTransform::fromTranslate(-offset.x(), -offset.y()));
		return result;
	}
	const auto window = widget->window();
	const auto position = widget->mapTo(window, QPoint());
	const auto origin = _content->mapTo(window, QPoint());
	const auto top = origin.y() - position.y();
	const auto stretch = window->width() / float64(_size.width());
	if (position.y() + widget->height() <= origin.y()) {
		auto mirrored = QTransform::fromTranslate(-position.x(), top);
		mirrored.scale(stretch, -1.);
		result.setTransform(mirrored);
	} else if (position.x() + widget->width() <= origin.x()) {
		auto mirrored = QTransform::fromTranslate(
			origin.x() - position.x(),
			top);
		mirrored.scale(-1., 1.);
		result.setTransform(mirrored);
	} else {
		auto stretched = QTransform::fromTranslate(-position.x(), top);
		stretched.scale(stretch, 1.);
		result.setTransform(stretched);
	}
	return result;
}

void Fill(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		const QColor &color) {
	Paint(p, Find(widget), widget, rect, 0., color);
}

void FillRounded(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		float64 radius,
		const QColor &color) {
	Paint(p, Find(widget), widget, rect, radius, color);
}

void FillBar(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		const QColor &color) {
	if (AyuUiSettings::isClassicDesign()) {
		Fill(p, widget, rect, color);
		return;
	}
	const auto pill = st::webLookPill;
	const auto gap = 2 * st::lineWidth;
	const auto inner = rect.marginsRemoved({ pill, gap, pill, gap });
	if (inner.isEmpty()) {
		return;
	}
	const auto radius = std::min(
		inner.height() / 2,
		st::webLookComposeRadius);
	FillRounded(p, widget, inner, radius, color);
}

void FillWindow(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		float64 radius,
		const QColor &color) {
	Paint(p, FindInWindow(widget), widget, rect, radius, color);
}

void Underlay(
		not_null<QWidget*> widget,
		const style::color &color,
		int skip) {
	base::install_event_filter(widget, [=](not_null<QEvent*> e) {
		if (e->type() == QEvent::Paint) {
			auto p = QPainter(widget.get());
			const auto inner = widget->rect().marginsRemoved(
				{ skip, 0, skip, 0 });
			const auto radius = std::min(
				inner.height() / 2,
				st::webLookComposeRadius);
			FillRounded(p, widget, inner, radius, color->c);
		}
		return base::EventFilterResult::Continue;
	});
}

void ReplaceBackground(
		not_null<QWidget*> widget,
		const style::color &color) {
	base::install_event_filter(widget, [=](not_null<QEvent*> e) {
		if (e->type() != QEvent::Paint || !FindInWindow(widget)) {
			return base::EventFilterResult::Continue;
		}
		auto p = QPainter(widget.get());
		FillWindow(p, widget, widget->rect(), 0., color->c);
		return base::EventFilterResult::Cancel;
	});
}

} // namespace AyuGlass
