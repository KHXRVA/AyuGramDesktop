// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "data/data_audio_msg_id.h"
#include "ui/rp_widget.h"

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
	explicit NowPlaying(QWidget *parent);
	~NowPlaying();

	[[nodiscard]] bool available() const;
	[[nodiscard]] bool seeking() const;

protected:
	void paintEvent(QPaintEvent *e) override;
	int resizeGetHeight(int newWidth) override;

private:
	using IconPaint = Fn<void(QPainter &p, QRect rect, float64 over)>;

	[[nodiscard]] not_null<Ui::AbstractButton*> addButton(
		int size,
		IconPaint paint,
		Fn<void()> callback);
	void setupButtons();
	void refreshTrack();
	void refreshCover();
	void refreshState(const Media::Player::TrackState &state);
	void paintCover(QPainter &p, QRect rect);
	void paintBackground(QPainter &p);

	AudioMsgId _track;
	std::shared_ptr<Data::DocumentMedia> _view;
	QImage _cover;
	QImage _blurred;
	QString _title;
	QString _performer;

	Ui::FilledSlider *_slider = nullptr;
	Ui::AbstractButton *_order = nullptr;
	Ui::AbstractButton *_previous = nullptr;
	Ui::AbstractButton *_play = nullptr;
	Ui::AbstractButton *_next = nullptr;
	Ui::AbstractButton *_repeat = nullptr;

	bool _paused = true;
	crl::time _position = 0;
	crl::time _length = 0;
	std::optional<float64> _seek;

};
