// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/glass/glass_backdrop.h"

#include "core/application.h"
#include "styles/style_layers.h"
#include "ui/effects/animations.h"
#include "ayu/ui/glass/glass_lock.h"

#include "ui/power_saving.h"
#include "ui/ui_utility.h"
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
constexpr auto kPanelMinOpacity = 80;
constexpr auto kNotificationOpacity = 0.82;
constexpr auto kCoverShadeNight = 128;
constexpr auto kCoverShadeDay = 192;
constexpr auto kReadableContrast = 3.;
constexpr auto kReadableThemePart = 0.75;
constexpr auto kReadableKnee = 0.6;
constexpr auto kLiveMargin = 8 * kDownscale;
constexpr auto kLiveMinInterval = crl::time(80);
constexpr auto kLiveIdleInterval = crl::time(240);
constexpr auto kLiveSlowInterval = crl::time(1000);
constexpr auto kLiveLoadFactor = 12;
constexpr auto kToneTolerance = 3;

std::vector<Backdrop*> Backdrops;
std::vector<QPointer<QWidget>> Titles;
int CapturingDepth = 0;
rpl::event_stream<> ToneUpdates;

[[nodiscard]] QWidget *FindTitle(not_null<QWidget*> owner) {
	const auto window = owner->window();
	for (const auto &title : Titles) {
		if (title && title->window() == window && !title->isHidden()) {
			return title.data();
		}
	}
	return nullptr;
}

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

[[nodiscard]] Backdrop *FindAnyInWindow(not_null<QWidget*> widget) {
	const auto window = widget->window();
	const auto i = ranges::find_if(Backdrops, [&](Backdrop *backdrop) {
		return (backdrop->content()->window() == window);
	});
	return (i != end(Backdrops)) ? *i : nullptr;
}

[[nodiscard]] Backdrop *FindInWindow(not_null<QWidget*> widget) {
	return Enabled() ? FindAnyInWindow(widget) : nullptr;
}

[[nodiscard]] QImage Blurred(QImage image) {
	const auto size = image.size();
	image = image.scaled(
		std::max(size.width() / kDownscale, 1),
		std::max(size.height() / kDownscale, 1),
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation);
	for (auto i = 0; i != kBlurPasses; ++i) {
		image = Images::Blur(std::move(image), true);
	}
	return image;
}

[[nodiscard]] QColor Average(const QImage &image) {
	auto red = int64(0);
	auto green = int64(0);
	auto blue = int64(0);
	const auto width = image.width();
	const auto height = image.height();
	const auto count = int64(width) * height;
	if (!count) {
		return QColor();
	}
	for (auto y = 0; y != height; ++y) {
		const auto line = reinterpret_cast<const QRgb*>(
			image.constScanLine(y));
		for (auto x = 0; x != width; ++x) {
			red += qRed(line[x]);
			green += qGreen(line[x]);
			blue += qBlue(line[x]);
		}
	}
	return QColor(
		int(red / count),
		int(green / count),
		int(blue / count));
}

[[nodiscard]] bool Near(const QColor &a, const QColor &b, int tolerance) {
	return a.isValid()
		&& b.isValid()
		&& (std::abs(a.red() - b.red()) <= tolerance)
		&& (std::abs(a.green() - b.green()) <= tolerance)
		&& (std::abs(a.blue() - b.blue()) <= tolerance);
}

[[nodiscard]] QColor Tint(QColor color, int minimum) {
	const auto opacity = std::max(
		AyuSettings::getInstance().glassOpacity(),
		minimum);
	color.setAlphaF(color.alphaF() * opacity / 100.);
	return color;
}

[[nodiscard]] float64 Linear(float64 value) {
	return (value <= 0.04045)
		? (value / 12.92)
		: std::pow((value + 0.055) / 1.055, 2.4);
}

[[nodiscard]] float64 FromLinear(float64 value) {
	return (value <= 0.0031308)
		? (value * 12.92)
		: (1.055 * std::pow(value, 1. / 2.4) - 0.055);
}

[[nodiscard]] float64 Luminance(const QColor &color) {
	return 0.2126 * Linear(color.redF())
		+ 0.7152 * Linear(color.greenF())
		+ 0.0722 * Linear(color.blueF());
}

[[nodiscard]] float64 Luma(int red, int green, int blue) {
	return (0.299 * red + 0.587 * green + 0.114 * blue) / 255.;
}

[[nodiscard]] QImage Readable(QImage image, int minimum) {
	const auto bg = st::windowBg->c;
	const auto text = Luminance(st::windowSubTextFg->c);
	const auto back = Luminance(bg);
	const auto night = (text > back);
	const auto own = night
		? ((text + 0.05) / (back + 0.05))
		: ((back + 0.05) / (text + 0.05));
	const auto contrast = std::min(
		kReadableContrast,
		own * kReadableThemePart);
	const auto alpha = Tint(QColor(0, 0, 0), minimum).alphaF();
	if (contrast <= 1. || alpha >= 0.99) {
		return image;
	}
	const auto target = night
		? ((text + 0.05) / contrast - 0.05)
		: ((text + 0.05) * contrast - 0.05);
	const auto tone = FromLinear(std::clamp(target, 0., 1.));
	const auto tint = Luma(bg.red(), bg.green(), bg.blue());
	const auto edge = (tone - tint * alpha) / (1. - alpha);
	const auto from = night ? tint : (1. - tint);
	const auto limit = std::clamp(night ? edge : (1. - edge), from, 1.);

	image = std::move(image).convertToFormat(
		QImage::Format_ARGB32_Premultiplied);
	const auto width = image.width();
	const auto height = image.height();
	const auto level = [&](QRgb pixel) {
		const auto luma = Luma(qRed(pixel), qGreen(pixel), qBlue(pixel));
		return night ? luma : (1. - luma);
	};
	auto top = 0.;
	for (auto y = 0; y != height; ++y) {
		const auto line = reinterpret_cast<const QRgb*>(
			image.constScanLine(y));
		for (auto x = 0; x != width; ++x) {
			top = std::max(top, level(line[x]));
		}
	}
	const auto knee = limit * kReadableKnee;
	if (top <= limit || limit - knee < 0.001) {
		return image;
	}
	const auto power = std::min((top - knee) / (limit - knee), 2.);
	for (auto y = 0; y != height; ++y) {
		const auto line = reinterpret_cast<QRgb*>(image.scanLine(y));
		for (auto x = 0; x != width; ++x) {
			const auto was = level(line[x]);
			if (was <= knee) {
				continue;
			}
			const auto part = std::min((was - knee) / (top - knee), 1.);
			const auto now = knee
				+ (limit - knee) * (1. - std::pow(1. - part, power));
			const auto ratio = now / was;
			const auto apply = [&](int value) {
				return night
					? int(base::SafeRound(value * ratio))
					: (255 - int(base::SafeRound((255 - value) * ratio)));
			};
			line[x] = qRgba(
				apply(qRed(line[x])),
				apply(qGreen(line[x])),
				apply(qBlue(line[x])),
				255);
		}
	}
	return image;
}

void Paint(
		QPainter &p,
		Backdrop *backdrop,
		not_null<QWidget*> widget,
		QRect rect,
		float64 radius,
		const QColor &color,
		bool panel = false,
		bool floating = false) {
	const auto brush = backdrop
		? backdrop->brush(widget, floating)
		: QBrush();
	const auto glass = (brush.style() != Qt::NoBrush);
	const auto tint = glass
		? Tint(color, panel ? kPanelMinOpacity : 0)
		: color;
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
}

} // namespace

bool Enabled() {
	return !AyuUiSettings::isClassicDesign()
		&& AyuSettings::getInstance().glassPanels();
}

bool Under(not_null<QWidget*> widget) {
	return (Find(widget) != nullptr);
}

bool Capturing() {
	return (CapturingDepth > 0);
}

QRect Canvas(not_null<QWidget*> content) {
	const auto window = content->window();
	const auto origin = content->mapTo(window, QPoint());
	const auto title = FindTitle(content);
	if (!title) {
		return content->rect().marginsAdded({ origin.x(), 0, 0, 0 });
	}
	return content->rect().united(QRect(
		title->mapTo(window, QPoint()) - origin,
		title->size()));
}

Backdrop::Backdrop(
	not_null<MainWidget*> content,
	not_null<Window::SessionController*> controller)
: _content(content)
, _controller(controller) {
	Backdrops.push_back(this);
	AyuUiSettings::setPanelPainter([](
			QPainter &p,
			QWidget *widget,
			QRect rect,
			int radius,
			QColor color) {
		return FillPanel(p, widget, rect, radius, color);
	});
	AyuUiSettings::setLayerCapture([](QWidget *widget) {
		if (const auto backdrop = FindInWindow(widget)) {
			backdrop->captureLayer(widget);
		}
	});
	AyuUiSettings::setLayerShade([](QWidget *widget, double opacity) {
		if (const auto backdrop = FindInWindow(widget)) {
			backdrop->shadeLayer(widget, opacity);
		}
	});

	_content->sizeValue() | rpl::skip(1) | rpl::on_next([=] {
		_stale = true;
		updatePanels();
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
		ToneUpdates.fire({});
	}, _lifetime);
}

Backdrop::~Backdrop() {
	Backdrops.erase(ranges::remove(Backdrops, this), end(Backdrops));
}

not_null<QWidget*> Backdrop::content() const {
	return _content;
}

void Backdrop::captureLayer(not_null<QWidget*> layer) {
	if (!_content->isVisible() || _content->size().isEmpty()) {
		return;
	}
	const auto root = layerRoot(layer);
	if (!root) {
		return;
	}
	const auto i = ranges::find_if(_live, [&](const auto &entry) {
		return (entry->root == root);
	});
	const auto entry = (i != end(_live))
		? not_null(i->get())
		: createLive(root, true);
	refreshLive(entry, root->rect());
}

QWidget *Backdrop::layerRoot(not_null<QWidget*> widget) const {
	const auto window = _content->window();
	if (widget->window() != window || _content->isAncestorOf(widget)) {
		return nullptr;
	}
	auto root = widget.get();
	while (root != window
		&& root->parentWidget()
		&& !root->parentWidget()->isAncestorOf(_content)) {
		root = root->parentWidget();
	}
	if (root == window
		|| !root->parentWidget()
		|| root->isAncestorOf(_content)) {
		return nullptr;
	}
	const auto content = QRect(
		_content->mapTo(window, QPoint()),
		_content->size());
	const auto geometry = QRect(root->mapTo(window, QPoint()), root->size());
	return geometry.intersects(content) ? root : nullptr;
}

bool Backdrop::overlapsLower(not_null<QWidget*> widget) const {
	const auto geometry = QRect(
		widget->mapTo(_content.get(), QPoint()),
		widget->size());
	auto child = widget.get();
	while (child != _content.get()) {
		const auto parent = child->parentWidget();
		for (const auto object : parent->children()) {
			if (object == child) {
				break;
			}
			const auto lower = qobject_cast<QWidget*>(object);
			if (!lower || lower->isHidden() || lower->isWindow()) {
				continue;
			}
			const auto position = lower->mapTo(_content.get(), QPoint());
			if (geometry.intersects(QRect(position, lower->size()))) {
				return true;
			}
		}
		child = parent;
	}
	return false;
}

auto Backdrop::createLive(not_null<QWidget*> root, bool layer)
-> not_null<Live*> {
	_live.push_back(std::make_unique<Live>());
	const auto result = not_null(_live.back().get());
	result->root = root.get();
	result->layer = layer;
	result->interval = kLiveIdleInterval;
	result->timer.setCallback([=] { checkLive(result); });
	result->timer.callOnce(result->interval);
	return result;
}

auto Backdrop::live(not_null<QWidget*> widget, bool floating) -> Live* {
	const auto i = ranges::find_if(_live, [&](const auto &entry) {
		const auto root = entry->root.data();
		return root
			&& (root == widget.get() || root->isAncestorOf(widget));
	});
	const auto known = (i != end(_live)) ? i->get() : nullptr;
	if (Capturing()) {
		return (known && !known->pixmap.isNull()) ? known : nullptr;
	} else if (known) {
		if (known->pixmap.size() != known->root->size()) {
			refreshLive(known, known->root->rect());
		}
		return known->pixmap.isNull() ? nullptr : known;
	}
	const auto inside = _content->isAncestorOf(widget);
	const auto root = !inside
		? layerRoot(widget)
		: (floating && overlapsLower(widget))
		? widget.get()
		: nullptr;
	if (!root || root->size().isEmpty()) {
		return nullptr;
	}
	const auto result = createLive(root, !inside);
	refreshLive(result, root->rect());
	return result->pixmap.isNull() ? nullptr : result.get();
}

QImage Backdrop::renderBelow(not_null<Live*> live, QRect outer) {
	const auto root = not_null(live->root.data());
	const auto ratio = style::DevicePixelRatio();
	auto result = QImage(
		outer.size() * ratio,
		QImage::Format_ARGB32_Premultiplied);
	result.setDevicePixelRatio(ratio);
	result.fill(OuterColor());

	++CapturingDepth;
	const auto guard = gsl::finally([] { --CapturingDepth; });

	const auto window = _content->window();
	const auto start = root->mapTo(window, QPoint()) + outer.topLeft();
	auto p = QPainter(&result);
	paintCanvas(
		p,
		_content->mapTo(window, QPoint()) - start,
		QRect(QPoint(), outer.size()));

	const auto top = live->layer
		? root->parentWidget()
		: static_cast<QWidget*>(_content.get());
	auto chain = std::vector<QPointer<QWidget>>();
	for (auto i = root.get(); i && i != top; i = i->parentWidget()) {
		chain.push_back(i);
	}
	for (const auto &child : ranges::views::reverse(chain)) {
		if (!child || !child->parentWidget()) {
			break;
		}
		auto lower = std::vector<QPointer<QWidget>>();
		for (const auto object : child->parentWidget()->children()) {
			if (object == child.data()) {
				if (live->layer) {
					continue;
				}
				break;
			}
			if (const auto widget = qobject_cast<QWidget*>(object)) {
				lower.push_back(widget);
			}
		}
		for (const auto &widget : lower) {
			if (!widget || widget->isHidden() || widget->isWindow()) {
				continue;
			}
			const auto position = widget->mapTo(window, QPoint()) - start;
			const auto visible = QRect(position, widget->size()).intersected(
				QRect(QPoint(), outer.size()));
			if (!visible.isEmpty()) {
				Ui::RenderWidget(
					p,
					widget.data(),
					visible.topLeft(),
					visible.translated(-position));
			}
		}
	}
	p.end();
	return result;
}

bool Backdrop::refreshLive(not_null<Live*> live, QRect area) {
	const auto root = live->root.data();
	if (!root || area.isEmpty() || !_content->isVisible()) {
		return false;
	}
	const auto resized = (live->pixmap.size() != root->size());
	if (resized) {
		area = root->rect();
	}
	const auto align = [](int value) {
		return int(std::floor(value / float64(kDownscale))) * kDownscale;
	};
	const auto left = align(area.x() - kLiveMargin);
	const auto top = align(area.y() - kLiveMargin);
	const auto right = align(
		area.x() + area.width() + kLiveMargin + kDownscale - 1);
	const auto bottom = align(
		area.y() + area.height() + kLiveMargin + kDownscale - 1);
	const auto outer = QRect(left, top, right - left, bottom - top);

	auto image = renderBelow(live, outer);
	if (!live->root) {
		return false;
	}
	image.setDevicePixelRatio(1.);
	auto small = Readable(
		Blurred(std::move(image)),
		live->layer ? 0 : kPanelMinOpacity);
	if (!resized && live->outer == outer && live->small == small) {
		return false;
	}
	live->outer = outer;
	live->small = small;
	const auto full = small.scaled(
		outer.size(),
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation);
	if (resized) {
		live->pixmap = QPixmap(root->size());
		live->pixmap.fill(OuterColor());
	}
	auto p = QPainter(&live->pixmap);
	p.setCompositionMode(QPainter::CompositionMode_Source);
	p.drawImage(area.topLeft(), full, area.translated(-outer.topLeft()));
	return true;
}

QRect Backdrop::liveArea(not_null<Live*> live) const {
	const auto root = live->root.data();
	auto result = QRect();
	for (const auto &panel : _panels) {
		if (panel
			&& panel->isVisible()
			&& (panel == root || root->isAncestorOf(panel))) {
			result = result.united(QRect(
				panel->mapTo(root, QPoint()),
				panel->size()));
		}
	}
	return result.intersected(root->rect());
}

void Backdrop::checkLive(not_null<Live*> live) {
	const auto root = live->root.data();
	if (!root || !root->isVisible()) {
		crl::on_main(_content.get(), [=] {
			dropHiddenLive();
		});
		return;
	}
	const auto window = root->window();
	const auto paused = window->isMinimized()
		|| !Enabled()
		|| PowerSaving::On(PowerSaving::kChatBackground);
	const auto area = paused ? QRect() : liveArea(live);
	if (area.isEmpty()) {
		live->timer.callOnce(kLiveSlowInterval);
		return;
	}
	const auto started = crl::profile();
	const auto changed = refreshLive(live, area);
	const auto spent = crl::time((crl::profile() - started) / 1000);
	const auto idle = window->isActiveWindow()
		? kLiveIdleInterval
		: kLiveSlowInterval;
	const auto fast = std::clamp(
		spent * kLiveLoadFactor,
		kLiveMinInterval,
		kLiveSlowInterval);
	live->interval = changed
		? fast
		: std::max(std::min(live->interval * 2, idle), fast);
	live->timer.callOnce(live->interval);
	if (!changed) {
		return;
	}
	for (const auto &panel : _panels) {
		if (panel && (panel == root || root->isAncestorOf(panel))) {
			panel->update();
		}
	}
}

void Backdrop::dropHiddenLive() {
	_live.erase(
		ranges::remove_if(_live, [](const std::unique_ptr<Live> &entry) {
			return !entry->root || !entry->root->isVisible();
		}),
		end(_live));
	for (const auto &entry : _live) {
		if (!entry->timer.isActive()) {
			entry->timer.callOnce(kLiveMinInterval);
		}
	}
}

void Backdrop::paintCanvas(QPainter &p, QPoint shift, QRect clip) {
	const auto canvas = Canvas(_content.get());
	const auto offset = shift + canvas.topLeft();
	p.save();
	p.translate(offset);
	Window::SectionWidget::PaintBackground(
		p,
		_controller->currentChatTheme(),
		canvas.size(),
		clip.translated(-offset));
	p.restore();
}

void Backdrop::watch(not_null<QWidget*> widget) {
	const auto refresh = crl::guard(_content.get(), [=] {
		updateAbove();
	});
	QObject::connect(
		widget.get(),
		&QObject::destroyed,
		_content.get(),
		refresh);
	base::install_event_filter(widget, [=](not_null<QEvent*> e) {
		if (e->type() == QEvent::Hide || e->type() == QEvent::Show) {
			refresh();
		}
		return base::EventFilterResult::Continue;
	});
}

const QPixmap *Backdrop::blurred() const {
	return _pixmap.isNull() ? nullptr : &_pixmap;
}

QColor Backdrop::tone() {
	prepare();
	return _tone;
}

void Backdrop::updateAbove() {
	if (_above) {
		_above->update();
	}
}

void Backdrop::shadeLayer(not_null<QWidget*> widget, float64 opacity) {
	if (_layer != widget.get()) {
		_layer = widget.get();
		watch(widget);
	} else if (_layerShade == opacity) {
		return;
	}
	_layerShade = opacity;
	updateAbove();
}

void Backdrop::coverLayer(not_null<QWidget*> widget) {
	_cover = widget.get();
	watch(widget);
	updateAbove();
}

bool Backdrop::paintCover(QPainter &p, not_null<QWidget*> widget) {
	if (!_cover || !_cover->isVisible()) {
		return false;
	}
	const auto i = ranges::find_if(_live, [&](const auto &entry) {
		return entry->root && entry->root->isAncestorOf(_cover);
	});
	if (i == end(_live) || (*i)->pixmap.isNull()) {
		return false;
	}
	const auto &pixmap = (*i)->pixmap;
	const auto scale = widget->width() / float64(pixmap.width());
	const auto part = std::min(
		int(std::ceil(widget->height() / scale)),
		pixmap.height());
	p.save();
	p.translate(0, widget->height());
	p.scale(1., -1.);
	p.drawPixmap(
		widget->rect(),
		pixmap,
		QRect(0, 0, pixmap.width(), part));
	p.restore();
	p.fillRect(widget->rect(), QColor(0, 0, 0, Window::Theme::IsNightMode()
		? kCoverShadeNight
		: kCoverShadeDay));
	return true;
}

void Backdrop::paintAround(QPainter &p, not_null<QWidget*> widget) {
	const auto window = widget->window();
	paintCanvas(
		p,
		_content->mapTo(window, QPoint()) - widget->mapTo(window, QPoint()),
		widget->rect());
}

void Backdrop::paintAbove(QPainter &p, not_null<QWidget*> widget) {
	track(widget);
	_above = widget.get();
	if (paintCover(p, widget)) {
		return;
	}
	paintAround(p, widget);
	if (_layerShade > 0. && _layer && _layer->isVisible()) {
		const auto opacity = p.opacity();
		p.setOpacity(opacity * _layerShade);
		p.fillRect(widget->rect(), st::layerBg);
		p.setOpacity(opacity);
	}
}

void Backdrop::track(not_null<QWidget*> widget) {
	const auto known = [&](const QPointer<QWidget> &panel) {
		return (panel.data() == widget.get());
	};
	if (!ranges::any_of(_panels, known)) {
		_panels.push_back(QPointer<QWidget>(widget.get()));
	}
}

void Backdrop::invalidate() {
	_stale = true;
	for (const auto &entry : _live) {
		entry->interval = kLiveMinInterval;
		if (!entry->timer.isActive()
			|| entry->timer.remainingTime() > kLiveMinInterval) {
			entry->timer.callOnce(kLiveMinInterval);
		}
	}
	if (const auto title = FindTitle(_content)) {
		title->update();
	}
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
	const auto canvas = Canvas(_content.get());
	const auto size = canvas.size();
	const auto changed = (_theme != theme) || (_backgroundKey != key);
	if (!_stale && !changed && _canvas == canvas && !_pixmap.isNull()) {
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
	_canvas = canvas;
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
	image = Readable(std::move(image), 0);
	if (const auto tone = Average(image); !Near(tone, _tone, kToneTolerance)) {
		_tone = tone;
		crl::on_main(_content.get(), [] {
			ToneUpdates.fire({});
		});
	}
	_pixmap = QPixmap::fromImage(image.scaled(
		size,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation));
}

QBrush Backdrop::brush(not_null<QWidget*> widget, bool floating) {
	track(widget);
	if (const auto entry = live(widget, floating)) {
		auto result = QBrush(entry->pixmap);
		const auto offset = widget->mapTo(entry->root.data(), QPoint());
		result.setTransform(
			QTransform::fromTranslate(-offset.x(), -offset.y()));
		return result;
	}
	prepare();
	if (_pixmap.isNull()) {
		return QBrush();
	}
	auto result = QBrush(_pixmap);
	const auto window = widget->window();
	const auto offset = widget->mapTo(window, QPoint())
		- _content->mapTo(window, QPoint())
		- _canvas.topLeft();
	result.setTransform(QTransform::fromTranslate(-offset.x(), -offset.y()));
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

void FillKeyboard(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		const QColor &color) {
	const auto pill = st::webLookPill;
	const auto gap = 2 * st::lineWidth;
	FillRounded(
		p,
		widget,
		rect.marginsRemoved({ pill, gap, pill, gap }),
		st::webLookKeyboardRadius,
		color);
}

void FillWindow(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		float64 radius,
		const QColor &color) {
	Paint(p, FindInWindow(widget), widget, rect, radius, color);
}

void CoverAbove(not_null<QWidget*> widget) {
	if (const auto backdrop = FindInWindow(widget)) {
		backdrop->coverLayer(widget);
	}
}

void FillNotification(QPainter &p, QRect rect, float64 radius) {
	auto hq = PainterHighQualityEnabler(p);
	auto tint = st::notificationBg->c;
	p.setPen(Qt::NoPen);
	if (Enabled() && !Backdrops.empty()) {
		if (const auto pixmap = Backdrops.front()->blurred()) {
			auto brush = QBrush(*pixmap);
			auto transform = QTransform();
			const auto scale = std::max(
				rect.width() / float64(pixmap->width()),
				rect.height() / float64(pixmap->height()));
			transform.translate(rect.x(), rect.y());
			transform.scale(scale, scale);
			brush.setTransform(transform);
			p.setBrush(brush);
			p.drawRoundedRect(rect, radius, radius);
			tint.setAlphaF(kNotificationOpacity);
		}
	}
	p.setBrush(tint);
	p.drawRoundedRect(rect, radius, radius);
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

bool FillPanel(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		float64 radius,
		const QColor &color,
		bool floating) {
	const auto inside = Find(widget);
	const auto backdrop = inside ? inside : FindInWindow(widget);
	if (!backdrop) {
		return false;
	}
	Paint(p, backdrop, widget, rect, radius, color, true, floating);
	return true;
}

bool Active(not_null<QWidget*> widget) {
	return Find(widget) || FindInWindow(widget);
}

bool ActiveOver(not_null<QWidget*> widget, const style::color &panelBg) {
	return (panelBg.get() == st::emojiPanBg.get()) && Active(widget);
}

void FillBase(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		const QColor &color) {
	if (!FillPanel(p, widget, rect, 0., color, false)) {
		p.fillRect(rect, color);
	}
}

void FillAround(QPainter &p, not_null<QWidget*> widget) {
	if (const auto backdrop = FindInWindow(widget)) {
		backdrop->paintAround(p, widget);
	} else {
		p.fillRect(widget->rect(), OuterColor());
	}
}

QColor OuterColor() {
	const auto bg = st::windowBg->c;
	auto h = 0.f;
	auto s = 0.f;
	auto l = 0.f;
	bg.getHslF(&h, &s, &l);
	l = (l < 0.5f) ? (l * 0.5f) : std::max(l - 0.1f, 0.f);
	return QColor::fromHslF(std::max(h, 0.f), s, l);
}

QColor Toned(QColor color) {
	if (!Enabled() || Backdrops.empty()) {
		return color;
	}
	const auto tone = Backdrops.front()->tone();
	if (!tone.isValid()) {
		return color;
	}
	const auto bg = st::windowBg->c;
	const auto part = 1. - Tint(bg, 0).alphaF();
	const auto shift = [&](int value, int from, int to) {
		const auto delta = int(base::SafeRound((to - from) * part));
		return std::clamp(value + delta, 0, 255);
	};
	return QColor(
		shift(color.red(), bg.red(), tone.red()),
		shift(color.green(), bg.green(), tone.green()),
		shift(color.blue(), bg.blue(), tone.blue()),
		color.alpha());
}

bool TonedBackground(const QColor &color) {
	return Near(color, Toned(st::windowBg->c), 1)
		|| Near(color, Toned(st::boxDividerBg->c), 1)
		|| Near(color, Toned(st::lightButtonBg->c), 1);
}

QPixmap ToneImage() {
	if (!Enabled() || Backdrops.empty()) {
		return QPixmap();
	}
	const auto backdrop = Backdrops.front();
	if (!backdrop->tone().isValid()) {
		return QPixmap();
	}
	const auto image = backdrop->blurred();
	return image ? *image : QPixmap();
}

rpl::producer<> ToneChanges() {
	return ToneUpdates.events();
}

namespace {

struct TitleCover {
	QPointer<QWidget> title;
	QWidget *owner = nullptr;
	QPixmap image;
	Ui::Animations::Simple shown;
};

std::vector<std::unique_ptr<TitleCover>> TitleCovers;

void PaintTitleCovers(QPainter &p, not_null<QWidget*> title) {
	for (const auto &cover : TitleCovers) {
		if (cover->title == title.get()) {
			p.setOpacity(cover->shown.value(cover->owner ? 1. : 0.));
			p.drawPixmap(title->rect(), cover->image);
		}
	}
	p.setOpacity(1.);
}

void AnimateTitleCover(not_null<TitleCover*> cover) {
	const auto raw = cover.get();
	const auto to = raw->owner ? 1. : 0.;
	raw->shown.start([=](float64 value) {
		if (raw->title) {
			raw->title->update();
		}
		if (!raw->owner && value == 0.) {
			crl::on_main([=] {
				TitleCovers.erase(
					ranges::remove_if(TitleCovers, [&](const auto &entry) {
						return (entry.get() == raw);
					}),
					end(TitleCovers));
			});
		}
	}, 1. - to, to, st::boxDuration);
}

} // namespace

QRect TitleGeometry(not_null<QWidget*> owner) {
	const auto title = FindTitle(owner);
	if (!title) {
		return QRect();
	}
	const auto window = owner->window();
	return QRect(
		title->mapTo(window, QPoint()) - owner->mapTo(window, QPoint()),
		title->size());
}

void CoverTitle(not_null<QWidget*> owner, QPixmap image) {
	const auto title = FindTitle(owner);
	if (!title) {
		return;
	}
	const auto i = ranges::find_if(TitleCovers, [&](const auto &entry) {
		return (entry->owner == owner.get());
	});
	if (i != end(TitleCovers)) {
		(*i)->title = title;
		(*i)->image = std::move(image);
		title->update();
		return;
	}
	TitleCovers.push_back(std::make_unique<TitleCover>());
	const auto cover = TitleCovers.back().get();
	cover->title = title;
	cover->owner = owner.get();
	cover->image = std::move(image);
	AnimateTitleCover(cover);
}

void UncoverTitle(not_null<QWidget*> owner) {
	const auto i = ranges::find_if(TitleCovers, [&](const auto &entry) {
		return (entry->owner == owner.get());
	});
	if (i == end(TitleCovers)) {
		return;
	} else if (Core::Quitting() || !(*i)->title) {
		TitleCovers.erase(i);
		return;
	}
	(*i)->owner = nullptr;
	AnimateTitleCover(i->get());
}

void ReplaceBackground(not_null<QWidget*> widget) {
	WatchLocks(widget);
	Titles.push_back(QPointer<QWidget>(widget.get()));
	base::install_event_filter(widget, [=](not_null<QEvent*> e) {
		const auto lock = (e->type() == QEvent::Paint)
			? FindLock(widget)
			: nullptr;
		if (lock) {
			auto p = QPainter(widget.get());
			lock->paintAbove(p, widget);
			return base::EventFilterResult::Cancel;
		}
		const auto backdrop = (e->type() == QEvent::Paint)
			? FindInWindow(widget)
			: nullptr;
		if (!backdrop) {
			const auto plain = (e->type() == QEvent::Paint)
				&& !AyuUiSettings::isClassicDesign()
				&& FindAnyInWindow(widget);
			if (!plain) {
				return base::EventFilterResult::Continue;
			}
			auto p = QPainter(widget.get());
			p.fillRect(widget->rect(), OuterColor());
			PaintTitleCovers(p, widget);
			return base::EventFilterResult::Cancel;
		}
		auto p = QPainter(widget.get());
		backdrop->paintAbove(p, widget);
		PaintTitleCovers(p, widget);
		return base::EventFilterResult::Cancel;
	});
}

} // namespace AyuGlass
