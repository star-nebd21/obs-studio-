#pragma once

#include <obs.hpp>

#include <QWidget>

#define GREY_COLOR_BACKGROUND 0xFF4C4C4C

class OBSQTDisplay : public QWidget {
	Q_OBJECT
	Q_PROPERTY(QColor displayBackgroundColor MEMBER backgroundColor READ GetDisplayBackgroundColor WRITE
			   SetDisplayBackgroundColor)

	OBSDisplay display;
	bool destroying = false;

protected:
	virtual void paintEvent(QPaintEvent *event) override;
	virtual void moveEvent(QMoveEvent *event) override;
	virtual void resizeEvent(QResizeEvent *event) override;
	virtual bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

signals:
	void DisplayCreated(OBSQTDisplay *window);
	void DisplayResized();

public:
	OBSQTDisplay(QWidget *parent = nullptr, Qt::WindowFlags flags = Qt::WindowFlags());
	~OBSQTDisplay() override;

	virtual QPaintEngine *paintEngine() const override;

	inline obs_display_t *GetDisplay() const { return display; }

	uint32_t backgroundColor = GREY_COLOR_BACKGROUND;

	QColor GetDisplayBackgroundColor() const;
	void SetDisplayBackgroundColor(const QColor &color);
	void UpdateDisplayBackgroundColor();
	void CreateDisplay();
	void DestroyDisplay();

	void OnMove();
	void OnDisplayChange();

private:
	/*  obs_displaydisplay = nullptrAndroid  Java
	 *  swapchain  gs_swapchain_destroy "English text" removeView */
	void releaseDisplay();

#ifdef __ANDROID__
	/*  Java  surface  ANativeWindow  obs_display_create attach
	 *  CreateDisplay  attach  onAndroidSurfaceEvent
	 *  true emit DisplayCreated */
	bool createDisplayFromExistingSurface();
	/* B-4/B-8Java surface  OBSAndroidDisplay  Qt
	 * what  surfaceSerial */
	void onAndroidSurfaceEvent(int what);
	/*  obs_display -1 = Java      */
	int androidSerial = -1;
	/* B-7 "paint/resize  CreateDisplay"
	 *   Granted  */
	bool androidSuspended = false;
#endif
};
