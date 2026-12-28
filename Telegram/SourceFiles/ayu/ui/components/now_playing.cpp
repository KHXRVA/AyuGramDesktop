// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/components/now_playing.h"

#include "ayu/ui/glass/glass_backdrop.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_origin.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "mainwindow.h"
#include "media/audio/media_audio.h"
#include "media/media_common.h"
#include "media/player/media_player_instance.h"
#include "ui/abstract_button.h"
#include "ui/chat/attach/attach_prepare.h"
#include "ui/image/image.h"
#include "ui/image/image_prepare.h"
#include "ui/layers/layer_widget.h"
#include "ui/painter.h"
#include "ui/text/format_values.h"
#include "ui/widgets/continuous_sliders.h"
#include "window/window_controller.h"
#include "styles/style_info.h"
#include "styles/style_media_player.h"
#include "styles/style_media_view.h"
#include "styles/style_widgets.h"

#include <QtGui/QKeyEvent>
#include <QtGui/QPainterPath>
#include <QtGui/QScreen>

namespace {

using namespace Media;
using namespace Media::Player;

constexpr auto kType = AudioMsgId::Type::Song;
constexpr auto kBlurSide = 48;
constexpr auto kShade = 0.5;
constexpr auto kSecondaryOpacity = 0.65;
constexpr auto kInactiveOpacity = 0.4;
constexpr auto kButtonOpacity = 0.85;
constexpr auto kButtonOverOpacity = 0.12;
constexpr auto kLargeBlurSide = 240;
constexpr auto kMaxCoverSide = 1400;
constexpr auto kFrameDuration = crl::time(320);
constexpr auto kSeekStep = crl::time(5000);
constexpr auto kVolumeStep = 0.05;
constexpr auto kShadowSteps = 28;

enum class Glyph {
	Play,
	Pause,
	Previous,
	Next,
};

[[nodiscard]] QColor White(float64 opacity = 1.) {
	auto result = QColor(255, 255, 255);
	result.setAlphaF(opacity);
	return result;
}

[[nodiscard]] QImage Square(const QImage &image) {
	const auto side = std::min(image.width(), image.height());
	return image.copy(
		(image.width() - side) / 2,
		(image.height() - side) / 2,
		side,
		side);
}

[[nodiscard]] int Px(int value) {
	return style::ConvertScale(value);
}

[[nodiscard]] style::font ScaledFont(const style::font &like, int size) {
	return style::font(size, like->flags(), like->family());
}

void PaintGlyph(QPainter &p, QRectF rect, Glyph glyph, const QColor &color) {
	const auto w = rect.width();
	const auto h = rect.height();
	p.save();
	p.translate(rect.topLeft());
	if (glyph == Glyph::Previous) {
		p.translate(w, 0);
		p.scale(-1., 1.);
	}
	auto pen = QPen(color, w * 0.1);
	pen.setJoinStyle(Qt::RoundJoin);
	p.setPen(pen);
	p.setBrush(color);
	if (glyph == Glyph::Pause) {
		p.setPen(Qt::NoPen);
		const auto bar = w * 0.28;
		const auto radius = w * 0.07;
		p.drawRoundedRect(
			QRectF(w * 0.14, h * 0.06, bar, h * 0.88),
			radius,
			radius);
		p.drawRoundedRect(
			QRectF(w * 0.58, h * 0.06, bar, h * 0.88),
			radius,
			radius);
	} else {
		const auto left = (glyph == Glyph::Play) ? 0.2 : 0.1;
		const auto right = (glyph == Glyph::Play) ? 0.92 : 0.7;
		const auto top = (glyph == Glyph::Play) ? 0.12 : 0.16;
		auto path = QPainterPath();
		path.moveTo(w * left, h * top);
		path.lineTo(w * right, h * 0.5);
		path.lineTo(w * left, h * (1. - top));
		path.closeSubpath();
		p.drawPath(path);
		if (glyph != Glyph::Play) {
			p.setPen(Qt::NoPen);
			p.drawRoundedRect(
				QRectF(w * 0.8, h * 0.1, w * 0.13, h * 0.8),
				w * 0.05,
				w * 0.05);
		}
	}
	p.restore();
}

class FullPlayerWindow final : public Ui::RpWidget {
public:
	FullPlayerWindow(QWidget *parent, Fn<void()> back, Fn<void()> close);

	void showOnScreen();

protected:
	void keyPressEvent(QKeyEvent *e) override;
	void closeEvent(QCloseEvent *e) override;
	void resizeEvent(QResizeEvent *e) override;

private:
	const Fn<void()> _back;
	const not_null<NowPlaying*> _content;

};

FullPlayerWindow::FullPlayerWindow(
	QWidget *parent,
	Fn<void()> back,
	Fn<void()> close)
: RpWidget(parent)
, _back(std::move(back))
, _content(Ui::CreateChild<NowPlaying>(this, NowPlaying::Mode::Full)) {
	setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setFocusPolicy(Qt::StrongFocus);
	_content->setOnScreen(true);
	_content->show();
	_content->screenRequests() | rpl::on_next(_back, lifetime());
	_content->closeRequests() | rpl::on_next(std::move(close), lifetime());
}

void FullPlayerWindow::showOnScreen() {
	if (const auto screen = parentWidget()->screen()) {
		setGeometry(screen->geometry());
	}
	showFullScreen();
	raise();
	activateWindow();
	setFocus();
}

void FullPlayerWindow::keyPressEvent(QKeyEvent *e) {
	if (e->key() == Qt::Key_Escape) {
		_back();
	} else if (!_content->handleKey(e)) {
		RpWidget::keyPressEvent(e);
	}
}

void FullPlayerWindow::closeEvent(QCloseEvent *e) {
	e->ignore();
	_back();
}

void FullPlayerWindow::resizeEvent(QResizeEvent *e) {
	_content->setGeometry(rect());
}

class FullPlayerLayer final : public Ui::LayerWidget {
public:
	explicit FullPlayerLayer(QWidget *parent);

	void parentResized() override;
	bool closeByOutsideClick() const override;

protected:
	void keyPressEvent(QKeyEvent *e) override;
	void resizeEvent(QResizeEvent *e) override;

private:
	void showOnScreen();
	void hideFromScreen();

	const not_null<NowPlaying*> _content;
	base::unique_qptr<FullPlayerWindow> _screen;

};

FullPlayerLayer::FullPlayerLayer(QWidget *parent)
: LayerWidget(parent)
, _content(Ui::CreateChild<NowPlaying>(this, NowPlaying::Mode::Full)) {
	setFocusPolicy(Qt::StrongFocus);
	_content->show();
	_content->screenRequests() | rpl::on_next([=] {
		showOnScreen();
	}, lifetime());
	_content->closeRequests() | rpl::on_next([=] {
		crl::on_main(this, [=] {
			closeLayer();
		});
	}, lifetime());
}

void FullPlayerLayer::showOnScreen() {
	if (_screen) {
		return;
	}
	_screen = base::make_unique_q<FullPlayerWindow>(window(), [=] {
		crl::on_main(this, [=] {
			hideFromScreen();
		});
	}, [=] {
		crl::on_main(this, [=] {
			hideFromScreen();
			closeLayer();
		});
	});
	_screen->showOnScreen();
}

void FullPlayerLayer::hideFromScreen() {
	if (!base::take(_screen)) {
		return;
	}
	window()->activateWindow();
	setInnerFocus();
}

void FullPlayerLayer::parentResized() {
	setGeometry(parentWidget()->rect());
}

bool FullPlayerLayer::closeByOutsideClick() const {
	return false;
}

void FullPlayerLayer::keyPressEvent(QKeyEvent *e) {
	if (!_content->handleKey(e)) {
		LayerWidget::keyPressEvent(e);
	}
}

void FullPlayerLayer::resizeEvent(QResizeEvent *e) {
	_content->setGeometry(rect());
	LayerWidget::resizeEvent(e);
}

} // namespace

NowPlaying::NowPlaying(QWidget *parent, Mode mode)
: RpWidget(parent)
, _mode(mode)
, _sliderSt(st::webLookNowPlayingSlider)
, _slider(Ui::CreateChild<Ui::FilledSlider>(this, _sliderSt)) {
	applyScale(1.);
	setupButtons();
	if (_mode == Mode::Full) {
		setAttribute(Qt::WA_OpaquePaintEvent);
		setupFullButtons();
		setupVolume();
	} else {
		setupCardButtons();
	}

	_slider->setChangeProgressCallback([=](float64 value) {
		if (!_seek) {
			instance()->startSeeking(kType);
		}
		_seek = value;
		updateProgress();
	});
	_slider->setChangeFinishedCallback([=](float64 value) {
		_seek = std::nullopt;
		if (_length > 0) {
			_position = crl::time(base::SafeRound(value * _length));
		}
		instance()->finishSeeking(kType, value);
		updateProgress();
	});

	instance()->trackChanged(
	) | rpl::filter([](AudioMsgId::Type type) {
		return (type == kType);
	}) | rpl::on_next([=] {
		refreshTrack();
	}, lifetime());

	instance()->playlistChanges(kType) | rpl::on_next([=] {
		update();
		_previous->update();
		_next->update();
	}, lifetime());

	instance()->updatedNotifier(
	) | rpl::on_next([=](const TrackState &state) {
		if (state.id.type() == kType) {
			refreshState(state);
		}
	}, lifetime());

	rpl::merge(
		Core::App().settings().playerRepeatModeValue() | rpl::to_empty,
		Core::App().settings().playerOrderModeValue() | rpl::to_empty
	) | rpl::on_next([=] {
		_repeat->update();
		_order->update();
	}, lifetime());

	instance()->closePlayerRequests(
	) | rpl::start_to_stream(
		_closeRequests,
		lifetime());

	refreshTrack();
}

NowPlaying::~NowPlaying() {
	if (_mode == Mode::Full) {
		AyuGlass::UncoverTitle(this);
	}
}

void NowPlaying::applyScale(float64 scale) {
	_scale = scale;
	_titleFont = ScaledFont(st::semiboldFont, scaled(28));
	_nameFont = ScaledFont(st::normalFont, scaled(17));
	_timeFont = ScaledFont(st::normalFont, scaled(13));
	if (_mode == Mode::Full) {
		_sliderSt.fullWidth = scaled(12);
		_sliderSt.lineWidth = scaled(6);
	}
}

int NowPlaying::scaled(int value) const {
	return int(base::SafeRound(Px(value) * _scale));
}

void NowPlaying::paintScaledIcon(
		QPainter &p,
		QRect rect,
		const style::icon &icon,
		float64 opacity) const {
	if (_mode != Mode::Full) {
		icon.paintInCenter(p, rect, White(opacity));
		return;
	}
	const auto limit = 300 / style::DevicePixelRatio();
	const auto image = icon.instance(
		White(),
		std::min(int(base::SafeRound(style::Scale() * _scale * 1.15)), limit));
	const auto size = image.size() / image.devicePixelRatio();
	const auto was = p.opacity();
	p.setOpacity(was * opacity);
	p.drawImage(
		rect.x() + (rect.width() - size.width()) / 2,
		rect.y() + (rect.height() - size.height()) / 2,
		image);
	p.setOpacity(was);
}

bool NowPlaying::available() const {
	return _track.audio() != nullptr;
}

bool NowPlaying::seeking() const {
	return _seek.has_value();
}

void NowPlaying::setRoundedBottom(bool rounded) {
	if (_roundedBottom != rounded) {
		_roundedBottom = rounded;
		update();
	}
}

void NowPlaying::setOnScreen(bool onScreen) {
	_onScreen = onScreen;
	if (_screen) {
		_screen->update();
	}
}

rpl::producer<> NowPlaying::expandRequests() const {
	return _expandRequests.events();
}

rpl::producer<> NowPlaying::screenRequests() const {
	return _screenRequests.events();
}

rpl::producer<> NowPlaying::closeRequests() const {
	return _closeRequests.events();
}

bool NowPlaying::handleKey(not_null<QKeyEvent*> e) {
	const auto volume = Core::App().settings().songVolume();
	switch (e->key()) {
	case Qt::Key_Space: instance()->playPause(kType); return true;
	case Qt::Key_Left: seekBy(-kSeekStep); return true;
	case Qt::Key_Right: seekBy(kSeekStep); return true;
	case Qt::Key_Up: changeVolume(volume + kVolumeStep); return true;
	case Qt::Key_Down: changeVolume(volume - kVolumeStep); return true;
	case Qt::Key_F:
	case Qt::Key_F11: _screenRequests.fire({}); return true;
	}
	return false;
}

void NowPlaying::seekBy(crl::time delta) {
	if (_length <= 0 || _seek) {
		return;
	}
	_position = std::clamp(_position + delta, crl::time(0), _length);
	const auto progress = _position / float64(_length);
	_slider->setValue(progress);
	instance()->startSeeking(kType);
	instance()->finishSeeking(kType, progress);
	update();
}

void NowPlaying::changeVolume(float64 volume) {
	const auto value = std::clamp(volume, 0., 1.);
	auto &settings = Core::App().settings();
	if (value > 0.) {
		settings.setRememberedSongVolume(value);
	}
	if (value != settings.songVolume()) {
		mixer()->setSongVolume(value);
		settings.setSongVolume(value);
		Core::App().saveSettingsDelayed();
	}
}

not_null<Ui::AbstractButton*> NowPlaying::addButton(
		int size,
		IconPaint paint,
		Fn<void()> callback) {
	const auto result = Ui::CreateChild<Ui::AbstractButton>(this);
	result->resize(size, size);
	result->setClickedCallback(std::move(callback));
	result->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(result);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		paint(p, result->rect(), result->isOver() ? 1. : 0.);
	}, result->lifetime());
	result->show();
	return result;
}

void NowPlaying::setupButtons() {
	const auto full = (_mode == Mode::Full);
	const auto small = full ? Px(48) : st::webLookNowPlayingButton;
	const auto glyph = [](QPainter &p, QRect rect, Glyph type, QColor color) {
		const auto side = rect.width() * 0.46;
		PaintGlyph(p, QRectF(
			rect.x() + (rect.width() - side) / 2.,
			rect.y() + (rect.height() - side) / 2.,
			side,
			side), type, color);
	};
	const auto plain = [=](
			QPainter &p,
			QRect rect,
			float64 over,
			const style::icon &icon,
			float64 opacity) {
		if (over > 0.) {
			p.setBrush(White(kButtonOverOpacity * over));
			p.drawEllipse(rect);
		}
		paintScaledIcon(p, rect, icon, opacity);
	};
	_order = addButton(small, [=](QPainter &p, QRect rect, float64 over) {
		const auto mode = Core::App().settings().playerOrderMode();
		plain(
			p,
			rect,
			over,
			((mode == OrderMode::Reverse)
				? st::mediaPlayerReverseIcon
				: st::mediaPlayerShuffleIcon),
			(mode == OrderMode::Default) ? kInactiveOpacity : 1.);
	}, [] {
		auto &settings = Core::App().settings();
		settings.setPlayerOrderMode([&] {
			switch (settings.playerOrderMode()) {
			case OrderMode::Default: return OrderMode::Shuffle;
			case OrderMode::Shuffle: return OrderMode::Reverse;
			case OrderMode::Reverse: return OrderMode::Default;
			}
			Unexpected("Order mode in NowPlaying.");
		}());
		Core::App().saveSettingsDelayed();
	});
	_previous = addButton(small, [=](QPainter &p, QRect rect, float64 over) {
		const auto enabled = instance()->previousAvailable(kType);
		if (full) {
			const auto shown = over > 0. ? 1. : kButtonOpacity;
			glyph(
				p,
				rect,
				Glyph::Previous,
				White(enabled ? shown : kInactiveOpacity));
			return;
		}
		plain(
			p,
			rect,
			enabled ? over : 0.,
			st::touchBarIconPlayerPrevious,
			enabled ? kButtonOpacity : kInactiveOpacity);
	}, [] {
		instance()->previous(kType);
	});
	_play = addButton(full ? Px(72) : st::webLookNowPlayingPlay, [=](
			QPainter &p,
			QRect rect,
			float64 over) {
		p.setBrush(White(over > 0. ? 1. : kButtonOpacity));
		p.drawEllipse(rect);
		if (full) {
			const auto side = rect.width() * 0.36;
			PaintGlyph(p, QRectF(
				rect.x() + (rect.width() - side) / 2.,
				rect.y() + (rect.height() - side) / 2.,
				side,
				side), _paused ? Glyph::Play : Glyph::Pause, QColor(0, 0, 0));
			return;
		}
		(_paused
			? st::touchBarIconPlayerPlay
			: st::touchBarIconPlayerPause
		).paintInCenter(p, rect, QColor(0, 0, 0));
	}, [] {
		instance()->playPause(kType);
	});
	_next = addButton(small, [=](QPainter &p, QRect rect, float64 over) {
		const auto enabled = instance()->nextAvailable(kType);
		if (full) {
			const auto shown = over > 0. ? 1. : kButtonOpacity;
			glyph(
				p,
				rect,
				Glyph::Next,
				White(enabled ? shown : kInactiveOpacity));
			return;
		}
		plain(
			p,
			rect,
			enabled ? over : 0.,
			st::touchBarIconPlayerNext,
			enabled ? kButtonOpacity : kInactiveOpacity);
	}, [] {
		instance()->next(kType);
	});
	_repeat = addButton(small, [=](QPainter &p, QRect rect, float64 over) {
		const auto mode = Core::App().settings().playerRepeatMode();
		plain(
			p,
			rect,
			over,
			((mode == RepeatMode::One)
				? st::mediaPlayerRepeatOneIcon
				: st::mediaPlayerRepeatButton.icon),
			(mode == RepeatMode::None) ? kInactiveOpacity : 1.);
	}, [] {
		auto &settings = Core::App().settings();
		settings.setPlayerRepeatMode([&] {
			switch (settings.playerRepeatMode()) {
			case RepeatMode::None: return RepeatMode::One;
			case RepeatMode::One: return RepeatMode::All;
			case RepeatMode::All: return RepeatMode::None;
			}
			Unexpected("Repeat mode in NowPlaying.");
		}());
		Core::App().saveSettingsDelayed();
	});

	_previous->setAccessibleName(tr::lng_shortcuts_media_previous(tr::now));
	_next->setAccessibleName(tr::lng_shortcuts_media_next(tr::now));
	_play->setAccessibleName(tr::lng_shortcuts_media_play(tr::now));
	_repeat->setAccessibleName(tr::lng_schedule_repeat_label(tr::now));
	_order->setAccessibleName(tr::lng_sr_playback_order(tr::now));
}

void NowPlaying::setupCardButtons() {
	_coverButton = Ui::CreateChild<Ui::AbstractButton>(this);
	_coverButton->setClickedCallback([=] {
		_expandRequests.fire({});
	});
	_coverButton->show();
	_expand = addButton(Px(32), [](QPainter &p, QRect rect, float64 over) {
		if (over > 0.) {
			p.setBrush(White(kButtonOverOpacity));
			p.drawEllipse(rect);
		}
		st::mediaviewFullScreenButton.icon.paintInCenter(
			p,
			rect,
			White(over > 0. ? 1. : kSecondaryOpacity));
	}, [=] {
		_expandRequests.fire({});
	});
}

void NowPlaying::setupFullButtons() {
	const auto size = Px(40);
	const auto background = [](QPainter &p, QRect rect, float64 over) {
		p.setBrush(White(kButtonOverOpacity * (1. + over)));
		p.drawEllipse(rect);
	};
	_close = addButton(size, [=](QPainter &p, QRect rect, float64 over) {
		background(p, rect, over);
		auto pen = QPen(White(), rect.width() * 0.05);
		pen.setCapStyle(Qt::RoundCap);
		pen.setJoinStyle(Qt::RoundJoin);
		p.setPen(pen);
		p.setBrush(Qt::NoBrush);
		const auto center = QRectF(rect).center();
		const auto wide = rect.width() * 0.17;
		const auto tall = rect.width() * 0.08;
		p.drawPolyline(QPolygonF({
			QPointF(center.x() - wide, center.y() - tall),
			QPointF(center.x(), center.y() + wide - tall),
			QPointF(center.x() + wide, center.y() - tall),
		}));
	}, [=] {
		_closeRequests.fire({});
	});
	_screen = addButton(size, [=](QPainter &p, QRect rect, float64 over) {
		background(p, rect, over);
		paintScaledIcon(
			p,
			rect,
			(_onScreen
				? st::mediaviewFullScreenOutIcon
				: st::mediaviewFullScreenButton.icon),
			1.);
	}, [=] {
		_screenRequests.fire({});
	});
	_close->setAccessibleName(tr::lng_close(tr::now));
}

void NowPlaying::setupVolume() {
	_volume = Ui::CreateChild<Ui::FilledSlider>(this, _sliderSt);
	_volume->setMoveByWheel(true);
	_volume->setChangeProgressCallback([=](float64 value) {
		changeVolume(value);
	});
	_volume->setChangeFinishedCallback([=](float64 value) {
		changeVolume(value);
	});
	_mute = addButton(Px(36), [=](QPainter &p, QRect rect, float64 over) {
		const auto volume = Core::App().settings().songVolume();
		paintScaledIcon(
			p,
			rect,
			((volume <= 0.)
				? st::mediaPlayerVolumeIcon0
				: (volume < 0.66)
				? st::mediaPlayerVolumeIcon1
				: st::mediaPlayerVolumeToggle.icon),
			(over > 0.) ? 1. : kButtonOpacity);
	}, [=] {
		const auto &settings = Core::App().settings();
		changeVolume((settings.songVolume() > 0.)
			? 0.
			: settings.rememberedSongVolume());
	});
	rpl::single(
		Core::App().settings().songVolume()
	) | rpl::then(
		Core::App().settings().songVolumeChanges()
	) | rpl::on_next([=](float64 volume) {
		if (!_volume->isChanging()) {
			_volume->setValue(volume);
		}
		_mute->update();
	}, lifetime());
}

void NowPlaying::refreshTrack() {
	const auto now = instance()->current(kType);
	const auto document = now.audio();
	if (_track == now && _view) {
		return;
	}
	_track = now;
	_view = nullptr;
	_cover = _blurred = QImage();
	_title = _performer = QString();
	if (!document) {
		changeFrame();
		update();
		_closeRequests.fire({});
		return;
	}
	const auto song = document->song();
	_title = (song && !song->title.isEmpty())
		? song->title
		: document->filename();
	_performer = song ? song->performer : QString();

	_view = document->createMediaView();
	_view->thumbnailWanted(now.contextId());
	changeFrame();
	refreshCover();
	if (_mode == Mode::Full) {
		loadEmbeddedCover();
	}
	if (_cover.isNull() && document->hasThumbnail()) {
		const auto view = _view;
		document->session().downloaderTaskFinished(
		) | rpl::filter([=] {
			return (_view != view) || (view->thumbnail() != nullptr);
		}) | rpl::take(1) | rpl::on_next([=] {
			if (_view == view) {
				refreshCover();
			}
		}, lifetime());
	}
	refreshState(instance()->getState(kType));
	update();
}

void NowPlaying::refreshCover() {
	const auto image = _view ? _view->thumbnail() : nullptr;
	if (image && image->width() > _cover.width()) {
		applyCover(image->original());
	}
}

void NowPlaying::applyCover(QImage image) {
	_cover = Square(image);
	_blurred = Images::Blur(Images::Blur(_cover.scaled(
		kBlurSide,
		kBlurSide,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation), true), true);
	if (_mode == Mode::Full) {
		_blurred = Images::Blur(Images::Blur(_blurred.scaled(
			kLargeBlurSide,
			kLargeBlurSide,
			Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation), true), true);
	}
	_frame = QPixmap();
	update();
}

void NowPlaying::loadEmbeddedCover() {
	const auto document = _track.audio();
	const auto path = document->filepath(true);
	const auto bytes = _view->bytes();
	if (path.isEmpty() && bytes.isEmpty()) {
		return;
	}
	const auto track = _track;
	const auto weak = base::make_weak(this);
	crl::async([=] {
		auto info = PrepareForSending(path, bytes);
		const auto song = std::get_if<Ui::PreparedFileInformation::Song>(
			&info.media);
		if (!song || song->cover.isNull()) {
			return;
		}
		auto cover = std::move(song->cover);
		if (std::min(cover.width(), cover.height()) > kMaxCoverSide) {
			cover = cover.scaled(
				kMaxCoverSide,
				kMaxCoverSide,
				Qt::KeepAspectRatioByExpanding,
				Qt::SmoothTransformation);
		}
		crl::on_main([=, cover = std::move(cover)] {
			const auto strong = weak.get();
			if (strong
				&& strong->_track == track
				&& cover.width() > strong->_cover.width()) {
				strong->applyCover(cover);
			}
		});
	});
}

void NowPlaying::refreshState(const TrackState &state) {
	const auto paused = !ShowPauseIcon(state.state) && !_seek;
	if (_paused != paused) {
		_paused = paused;
		_play->update();
	}
	const auto frequency = std::max(int(state.frequency), 1);
	const auto stopped = IsStoppedOrStopping(state.state);
	_position = stopped ? 0 : ((state.position * 1000) / frequency);
	_length = (state.length > 0)
		? ((state.length * 1000) / frequency)
		: (_track.audio() ? _track.audio()->duration() : 0);
	if (!_seek) {
		_slider->setValue((_length > 0)
			? std::clamp(_position / float64(_length), 0., 1.)
			: 0.);
	}
	updateProgress();
}

void NowPlaying::paintBackground(QPainter &p) {
	const auto radius = float64(st::innerDropdownRadius);
	auto path = QPainterPath();
	path.setFillRule(Qt::WindingFill);
	path.addRoundedRect(QRectF(rect()), radius, radius);
	if (!_roundedBottom) {
		path.addRect(QRectF(0, height() - radius, width(), radius));
	}
	if (_blurred.isNull()) {
		auto gradient = QLinearGradient(0, 0, width(), height());
		const auto accent = st::windowBgActive->c;
		gradient.setColorAt(0., accent.darker(170));
		gradient.setColorAt(1., accent.darker(320));
		p.fillPath(path.simplified(), gradient);
		return;
	}
	auto brush = QBrush(_blurred);
	const auto scale = std::max(
		width() / float64(_blurred.width()),
		height() / float64(_blurred.height()));
	auto transform = QTransform();
	transform.translate(
		(width() - _blurred.width() * scale) / 2.,
		(height() - _blurred.height() * scale) / 2.);
	transform.scale(scale, scale);
	brush.setTransform(transform);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	p.fillPath(path.simplified(), brush);
	auto shade = QColor(0, 0, 0);
	shade.setAlphaF(kShade);
	p.fillPath(path.simplified(), shade);
}

void NowPlaying::paintCover(QPainter &p, QRect rect) {
	const auto radius = st::webLookNowPlayingCoverRadius;
	if (_cover.isNull()) {
		p.setBrush(White(kButtonOverOpacity));
		p.drawRoundedRect(rect, radius, radius);
		st::infoIconMediaAudio.paintInCenter(p, rect, White(kButtonOpacity));
		return;
	}
	auto brush = QBrush(_cover);
	auto transform = QTransform::fromTranslate(rect.x(), rect.y());
	transform.scale(
		rect.width() / float64(_cover.width()),
		rect.height() / float64(_cover.height()));
	brush.setTransform(transform);
	p.setBrush(brush);
	p.drawRoundedRect(rect, radius, radius);
}

void NowPlaying::changeFrame() {
	if (_mode != Mode::Full || _frame.isNull()) {
		return;
	}
	_previousFrame = base::take(_frame);
	_previousStrip = base::take(_strip);
	_frameShown.stop();
	_frameShown.start([=] {
		updateTitle();
		update();
	}, 0., 1., kFrameDuration, anim::easeOutCubic);
}

void NowPlaying::validateFrame() {
	const auto ratio = style::DevicePixelRatio();
	if (!_frame.isNull() && _frame.size() == size() * ratio) {
		return;
	}
	_frame = QPixmap(size() * ratio);
	_frame.setDevicePixelRatio(ratio);
	_frame.fill(Qt::black);

	auto p = QPainter(&_frame);
	auto hq = PainterHighQualityEnabler(p);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	const auto title = AyuGlass::TitleGeometry(this);
	const auto above = (title.isEmpty() || title.y() >= 0) ? 0 : -title.y();
	const auto full = rect().marginsAdded({ 0, above, 0, 0 });
	paintFullBackground(p, full);
	if (above > 0) {
		_strip = QPixmap(title.size() * ratio);
		_strip.setDevicePixelRatio(ratio);
		_strip.fill(Qt::black);
		auto q = QPainter(&_strip);
		q.setRenderHint(QPainter::SmoothPixmapTransform);
		q.translate(-title.topLeft());
		paintFullBackground(q, full);
	}
	updateTitle();

	if (!_coverRect.isEmpty()) {
		const auto radius = float64(scaled(18));
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0, 0, 0, 5));
		const auto step = 2. * _scale;
		for (auto i = 1; i <= kShadowSteps; ++i) {
			const auto add = i * step * 0.8;
			p.drawRoundedRect(
				QRectF(_coverRect).translated(0, scaled(10)).marginsAdded(
					{ add, add, add, add }),
				radius + add,
				radius + add);
		}
		if (_cover.isNull()) {
			p.setBrush(White(kButtonOverOpacity));
			p.drawRoundedRect(_coverRect, radius, radius);
			st::infoIconMediaAudio.paintInCenter(
				p,
				_coverRect,
				White(kButtonOpacity));
		} else {
			const auto side = _coverRect.width() * ratio;
			auto cover = _cover.scaled(
				side,
				side,
				Qt::IgnoreAspectRatio,
				Qt::SmoothTransformation);
			auto brush = QBrush(cover);
			auto transform = QTransform::fromTranslate(
				_coverRect.x(),
				_coverRect.y());
			transform.scale(1. / ratio, 1. / ratio);
			brush.setTransform(transform);
			p.setBrush(brush);
			p.drawRoundedRect(_coverRect, radius, radius);
		}
	}

	const auto &titleFont = _titleFont;
	const auto &nameFont = _nameFont;
	const auto songTitle = titleFont->elided(_title, _column.width());
	const auto name = nameFont->elided(_performer, _column.width());
	p.setFont(titleFont);
	p.setPen(White());
	p.drawText(
		_column.x() + (_column.width() - titleFont->width(songTitle)) / 2,
		_textTop + titleFont->ascent,
		songTitle);
	p.setFont(nameFont);
	p.setPen(White(kSecondaryOpacity));
	p.drawText(
		_column.x() + (_column.width() - nameFont->width(name)) / 2,
		_textTop + titleFont->height + scaled(6) + nameFont->ascent,
		name);
}

void NowPlaying::paintFullBackground(QPainter &p, QRect rect) const {
	if (_blurred.isNull()) {
		auto gradient = QLinearGradient(rect.topLeft(), rect.bottomRight());
		const auto accent = st::windowBgActive->c;
		gradient.setColorAt(0., accent.darker(170));
		gradient.setColorAt(1., accent.darker(320));
		p.fillRect(rect, gradient);
	} else {
		const auto side = std::max(rect.width(), rect.height());
		p.drawImage(QRect(
			rect.x() + (rect.width() - side) / 2,
			rect.y() + (rect.height() - side) / 2,
			side,
			side), _blurred);
	}
	auto shade = QLinearGradient(rect.topLeft(), rect.bottomLeft());
	shade.setColorAt(0., QColor(0, 0, 0, 90));
	shade.setColorAt(1., QColor(0, 0, 0, 175));
	p.fillRect(rect, shade);
}

void NowPlaying::updateTitle() {
	if (_strip.isNull()) {
		return;
	}
	const auto shown = _frameShown.value(1.);
	if (shown >= 1. || _previousStrip.isNull()) {
		AyuGlass::CoverTitle(this, _strip);
		return;
	}
	auto mixed = _previousStrip;
	{
		auto p = QPainter(&mixed);
		p.setOpacity(shown);
		p.drawPixmap(0, 0, _strip);
	}
	AyuGlass::CoverTitle(this, std::move(mixed));
}

void NowPlaying::updateProgress() {
	if (_mode == Mode::Full) {
		update(
			_column.x(),
			_slider->y(),
			_column.width(),
			_slider->height() + _timeFont->height + Px(2));
	} else {
		update();
	}
}

void NowPlaying::layoutFull() {
	applyScale(std::clamp(
		std::min(height() / float64(Px(1000)), width() / float64(Px(1500))),
		1.,
		1.8));

	const auto small = scaled(48);
	const auto play = scaled(72);
	const auto corner = scaled(40);
	for (const auto button : { _order, _previous, _next, _repeat }) {
		button->resize(small, small);
	}
	_play->resize(play, play);
	_mute->resize(small, small);
	_close->resize(corner, corner);
	_screen->resize(corner, corner);

	const auto padding = scaled(28);
	const auto slider = _sliderSt.fullWidth;
	const auto text = _titleFont->height + scaled(6) + _nameFont->height;
	const auto rowSkip = scaled(14);
	const auto controls = slider + _timeFont->height + rowSkip + play;
	const auto coverSkip = scaled(32);
	const auto sliderSkip = scaled(22);
	const auto rest = text + sliderSkip + controls;
	const auto room = std::min(
		height() - rest - coverSkip - 2 * (padding + corner),
		width() - 2 * padding);
	const auto side = (room >= Px(96)) ? std::min(room, scaled(640)) : 0;
	const auto column = std::min(
		std::max(side, scaled(520)),
		width() - 2 * padding);
	const auto total = (side ? (side + coverSkip) : 0) + rest;
	const auto left = (width() - column) / 2;
	const auto right = left + column;
	auto top = std::max((height() - total) / 2, padding);
	_column = QRect(left, top, column, total);
	_coverRect = side
		? QRect((width() - side) / 2, top, side, side)
		: QRect();
	top += side ? (side + coverSkip) : 0;
	_textTop = top;
	top += text + sliderSkip;
	_slider->setGeometry(left, top, column, slider);
	top += slider + _timeFont->height + rowSkip;

	const auto middle = top + play / 2;
	const auto smallTop = middle - small / 2;
	const auto skip = scaled(14);
	const auto playLeft = (width() - play) / 2;
	_play->move(playLeft, top);
	_previous->move(playLeft - skip - small, smallTop);
	_next->move(playLeft + play + skip, smallTop);

	const auto inset = scaled(12);
	const auto volume = scaled(96);
	const auto muteLeft = right - volume - small + inset / 2;
	const auto volumeShown = (muteLeft >= _next->x() + small);
	_volume->setVisible(volumeShown);
	_mute->setVisible(volumeShown);
	_volume->setGeometry(right - volume, middle - slider / 2, volume, slider);
	_mute->move(muteLeft, smallTop);
	_order->move(left - inset, smallTop);
	_repeat->move(
		volumeShown ? (_order->x() + small) : (right + inset - small),
		smallTop);

	_close->move(padding, padding);
	_screen->move(width() - padding - corner, padding);

	_frame = _previousFrame = QPixmap();
	_strip = _previousStrip = QPixmap();
	_frameShown.stop();
}

void NowPlaying::resizeEvent(QResizeEvent *e) {
	if (_mode == Mode::Full && !size().isEmpty()) {
		layoutFull();
	}
}

void NowPlaying::mouseDoubleClickEvent(QMouseEvent *e) {
	if (_mode == Mode::Full) {
		_screenRequests.fire({});
	}
}

void NowPlaying::paintFull(QPainter &p, QRect clip) {
	validateFrame();
	const auto shown = _frameShown.value(1.);
	const auto ratio = style::DevicePixelRatio();
	const auto source = QRect(clip.topLeft() * ratio, clip.size() * ratio);
	if (shown < 1. && !_previousFrame.isNull()) {
		p.drawPixmap(clip, _previousFrame, source);
		p.setOpacity(shown);
	} else if (!_frameShown.animating()) {
		_previousFrame = _previousStrip = QPixmap();
	}
	p.drawPixmap(clip, _frame, source);
	p.setOpacity(1.);
	p.setFont(_timeFont);
	p.setPen(White(kSecondaryOpacity));
	paintTime(p, _column.x(), _column.x() + _column.width());
}

void NowPlaying::paintTime(QPainter &p, int left, int right) {
	const auto &font = (_mode == Mode::Full)
		? _timeFont
		: st::webLookNowPlayingTimeFont;
	const auto position = _seek
		? crl::time(base::SafeRound(*_seek * _length))
		: _position;
	const auto baseline = _slider->y() + _slider->height() + font->ascent;
	const auto till = Ui::FormatDurationText(_length / 1000);
	p.setFont(font);
	p.drawText(left, baseline, Ui::FormatDurationText(position / 1000));
	p.drawText(right - font->width(till), baseline, till);
}

void NowPlaying::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	if (_mode == Mode::Full) {
		paintFull(p, e->rect());
	} else {
		paintCard(p);
	}
}

void NowPlaying::paintCard(QPainter &p) {
	auto hq = PainterHighQualityEnabler(p);
	p.setPen(Qt::NoPen);
	paintBackground(p);

	const auto padding = st::webLookNowPlayingPadding;
	const auto cover = QRect(
		padding,
		padding,
		st::webLookNowPlayingCover,
		st::webLookNowPlayingCover);
	paintCover(p, cover);

	const auto left = cover.x() + cover.width() + padding;
	const auto available = _expand->x() - left;
	const auto &titleFont = st::webLookNowPlayingTitleFont;
	const auto &nameFont = st::normalFont;
	const auto skip = st::webLookNowPlayingTextSkip;
	const auto textHeight = titleFont->height + skip + nameFont->height;
	const auto top = cover.y() + (cover.height() - textHeight) / 2;
	p.setFont(titleFont);
	p.setPen(White());
	p.drawText(left, top + titleFont->ascent, titleFont->elided(
		_title,
		available));
	p.setFont(nameFont);
	p.setPen(White(kSecondaryOpacity));
	p.drawText(
		left,
		top + titleFont->height + skip + nameFont->ascent,
		nameFont->elided(_performer, available));

	paintTime(p, padding, width() - padding);
}

int NowPlaying::resizeGetHeight(int newWidth) {
	if (_mode == Mode::Full) {
		return height();
	}
	const auto padding = st::webLookNowPlayingPadding;
	const auto sliderTop = padding
		+ st::webLookNowPlayingCover
		+ st::webLookNowPlayingSliderSkip;
	_slider->setGeometry(
		padding,
		sliderTop,
		newWidth - 2 * padding,
		st::webLookNowPlayingSlider.fullWidth);

	const auto play = st::webLookNowPlayingPlay;
	const auto small = st::webLookNowPlayingButton;
	const auto rowTop = sliderTop
		+ st::webLookNowPlayingSlider.fullWidth
		+ st::webLookNowPlayingTimeFont->height;
	const auto smallTop = rowTop + (play - small) / 2;
	const auto skip = st::webLookNowPlayingButtonSkip;
	const auto playLeft = (newWidth - play) / 2;
	_play->move(playLeft, rowTop);
	_previous->move(playLeft - skip - small, smallTop);
	_next->move(playLeft + play + skip, smallTop);
	_order->move(padding, smallTop);
	_coverButton->setGeometry(
		padding,
		padding,
		st::webLookNowPlayingCover,
		st::webLookNowPlayingCover);
	_expand->move(newWidth - Px(10) - _expand->width(), Px(10));
	_repeat->move(newWidth - padding - small, smallTop);
	return rowTop + play + padding;
}

void ShowFullPlayer(not_null<QWidget*> from) {
	if (const auto window = Core::App().findWindow(from)) {
		const auto widget = window->widget();
		widget->showSpecialLayer(
			object_ptr<FullPlayerLayer>(widget->bodyWidget()),
			anim::type::normal);
	}
}
