// 3-4 / `exec(QCursor::pos())`Android

// ****  build 62 **** tap
// `QCursor::setPos()` ****  build 63  `setPos(533,333)`
// `QCursor::pos()`
// ****`customContextMenuRequested`
// **** mapToGlobal
// `(-1,-1)` "English text" `QCursor::pos()`
// Android  `QCursor::pos()`
//
// logcattag `OBS-display` `3-4 `
// "/"****
// 3-3  FAIL  "English text"
#pragma once

#include <QCursor>
#include <QPoint>
#include <QtGlobal>
#include <QWidget>

#ifdef __ANDROID__
#include "widgets/OBSAndroidDisplay.hpp"

#include <QString>

// objectNameUI
inline QString OBSMenuPosAnchorName(const QWidget *anchor)
{
	const QString name = anchor->objectName();
	return name.isEmpty() ? QString::fromUtf8(anchor->metaObject()->className()) : name;
}
#endif

inline QPoint OBSMenuPos(const QPoint &androidGlobalPos)
{
#ifdef __ANDROID__
	if (androidGlobalPos.x() >= 0) {
		const QPoint cursor = QCursor::pos();
		obsAndroidDisplayLog("3-4 (%d,%d)(%d,%d)", androidGlobalPos.x(), androidGlobalPos.y(),
				     cursor.x(), cursor.y());
		return androidGlobalPos;
	}
	obsAndroidDisplayLog("3-4   (%d,%d)", QCursor::pos().x(), QCursor::pos().y());
#else
	Q_UNUSED(androidGlobalPos);
#endif
	return QCursor::pos();
}

// "English text"
// / (-1,-1)
inline QPoint OBSMenuPosBelow(const QWidget *anchor)
{
	if (anchor && anchor->isVisible() && anchor->height() > 0) {
		const QPoint pos = anchor->mapToGlobal(QPoint(0, anchor->height()));
#ifdef __ANDROID__
		const QString name = OBSMenuPosAnchorName(anchor);
		obsAndroidDisplayLog("3-4 %s  (%d,%d)", name.toUtf8().constData(), pos.x(), pos.y());
#endif
		return pos;
	}
	return QPoint(-1, -1);
}

// "/"
inline QPoint OBSMenuPosCenter(const QWidget *anchor)
{
	if (anchor && anchor->isVisible() && !anchor->rect().isEmpty()) {
		const QPoint pos = anchor->mapToGlobal(anchor->rect().center());
#ifdef __ANDROID__
		const QString name = OBSMenuPosAnchorName(anchor);
		obsAndroidDisplayLog("3-4 %s  (%d,%d)", name.toUtf8().constData(), pos.x(), pos.y());
#endif
		return pos;
	}
	return QPoint(-1, -1);
}
