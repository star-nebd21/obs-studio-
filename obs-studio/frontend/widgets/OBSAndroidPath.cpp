#include "OBSAndroidPath.hpp"

#include "OBSAndroidDisplay.hpp" // obsAndroidDisplayLog 3-3/3-4  tag logcat

#include <qt-wrappers.hpp> // OBSMessageBox

#include <QApplication>
#include <QClipboard>

void obsAndroidShowLocalPath(QWidget *parent, const QString &title, const QString &path)
{
	QClipboard *clipboard = QApplication::clipboard();
	clipboard->setText(path);

	// Android "English text"
	const bool copied = (clipboard->text(QClipboard::Clipboard) == path);
	obsAndroidDisplayLog("3-4 openUrl %s  %s | =%s", title.toUtf8().constData(),
			     path.toUtf8().constData(), copied ? "English text" : "English text");

	OBSMessageBox::information(parent, title,
				   QString("%1\n\nAndroid %2")
					   .arg(path, copied ? "\n\n" : ""));
}
