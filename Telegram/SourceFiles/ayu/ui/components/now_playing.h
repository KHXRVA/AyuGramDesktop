// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "data/data_audio_msg_id.h"
#include "ui/effects/animations.h"
#include "ui/rp_widget.h"
#include "styles/style_widgets.h"

namespace Data {
class DocumentMedia;
} // namespace Data

namespace Media::Player {
struct TrackState;
} // namespace Media::Player

namespace Ui {
class AbstractButton;
class FilledSlider;
} // namespace Ui

class NowPlaying final : public Ui::RpWidget {
public:
	enum class Mode {
		Card,
		Full,
	};

	explicit NowPlaying(QWidget *parent, Mode mode = Mode::Card);
	~NowPlaying();

	[[nodiscard]] bool available() const;
	[[nodiscard]] bool seeking() const;
	void setRoundedBottom(bool rounded);
	void setOnScreen(bool onScreen);
	bool handleKey(not_null<QKeyEvent*> e);

	[[nodiscard]] rpl::producer<> expandRequests() const;
	[[nodiscard]] rpl::producer<> screenRequests() const;
	[[nodiscard]] rpl::producer<> closeRequests() const;

protected:
	void paintEvent(QPaintEvent *e) override;
	void resizeEvent(QResizeEvent *e) override;
	void mouseDoubleClickEvent(QMouseEvent *e) override;
	int resizeGetHeight(int newWidth) override;

private:
	using IconPaint = Fn<void(QPainter &p, QRect rect, float64 over)>;

	[[nodiscard]] not_null<Ui::AbstractButton*> addButton(
		int size,
		IconPaint paint,
		Fn<void()> callback);
	void setupButtons();
	void setupCardButtons();
	void setupFullButtons();
	void setupVolume();
	void layoutFull();
	void applyScale(float64 scale);
	[[nodiscard]] int scaled(int value) const;
	void paintFullBackground(QPainter &p, QRect rect) const;
	void paintScaledIcon(
		QPainter &p,
		QRect rect,
		const style::icon &icon,
		float64 opacity) const;
	void updateTitle();
	void updateProgress();
	void paintCard(QPainter &p);
	void paintFull(QPainter &p, QRect clip);
	void paintTime(QPainter &p, int left, int right);
	void validateFrame();
	void changeFrame();
	void loadEmbeddedCover();
	void applyCover(QImage image);
	void seekBy(crl::time delta);
	void changeVolume(float64 volume);
	void refreshTrack();
	void refreshCover();
	void refreshState(const Media::Player::TrackState &state);
	void paintCover(QPainter &p, QRect rect);
	void paintBackground(QPainter &p);

	const Mode _mode = Mode::Card;
	AudioMsgId _track;
	std::shared_ptr<Data::DocumentMedia> _view;
	QImage _cover;
	QImage _blurred;
	QString _title;
	QString _performer;

	style::FilledSlider _sliderSt;
	style::font _titleFont;
	style::font _nameFont;
	style::font _timeFont;
	float64 _scale = 1.;

	Ui::FilledSlider *_slider = nullptr;
	Ui::AbstractButton *_order = nullptr;
	Ui::AbstractButton *_previous = nullptr;
	Ui::AbstractButton *_play = nullptr;
	Ui::AbstractButton *_next = nullptr;
	Ui::AbstractButton *_repeat = nullptr;
	Ui::AbstractButton *_expand = nullptr;
	Ui::AbstractButton *_coverButton = nullptr;
	Ui::AbstractButton *_screen = nullptr;
	Ui::AbstractButton *_close = nullptr;
	Ui::AbstractButton *_mute = nullptr;
	Ui::FilledSlider *_volume = nullptr;

	bool _paused = true;
	crl::time _position = 0;
	crl::time _length = 0;
	std::optional<float64> _seek;

	QPixmap _frame;
	QPixmap _previousFrame;
	QPixmap _strip;
	QPixmap _previousStrip;
	Ui::Animations::Simple _frameShown;
	QRect _coverRect;
	QRect _column;
	int _textTop = 0;
	bool _roundedBottom = false;
	bool _onScreen = false;

	rpl::event_stream<> _expandRequests;
	rpl::event_stream<> _screenRequests;
	rpl::event_stream<> _closeRequests;

};

void ShowFullPlayer(not_null<QWidget*> from);
