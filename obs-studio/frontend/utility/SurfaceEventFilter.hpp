#pragma once

#include <widgets/OBSQTDisplay.hpp>

#include <QObject>
#include <QPlatformSurfaceEvent>

class SurfaceEventFilter : public QObject {
	Q_OBJECT

	OBSQTDisplay *display;

public:
	SurfaceEventFilter(OBSQTDisplay *src) : QObject(src), display(src) {}

protected:
	bool eventFilter(QObject *obj, QEvent *event) override
	{
		bool result = QObject::eventFilter(obj, event);
		QPlatformSurfaceEvent *surfaceEvent;

		switch (event->type()) {
		case QEvent::PlatformSurface:
			surfaceEvent = static_cast<QPlatformSurfaceEvent *>(event);

			switch (surfaceEvent->surfaceEventType()) {
			case QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed:
#ifdef __ANDROID__
				/* Android  Activity  Qt IME /insets
				 *  surface   "widget"DestroyDisplay()
				 * destroying  true 2026-09-06 00:25
				 *  insets    Java
				 * SurfaceView  ANativeWindow ObsDisplayHost  surface
				 * B-8 */
				break;
#else
				display->DestroyDisplay();
				break;
#endif
			default:
				break;
			}
			break;
		default:
			break;
		}

		return result;
	}
};
