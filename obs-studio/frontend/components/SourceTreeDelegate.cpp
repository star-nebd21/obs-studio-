#include "SourceTree.hpp"
#include "SourceTreeDelegate.hpp"
#include "moc_SourceTreeDelegate.cpp"

SourceTreeDelegate::SourceTreeDelegate(QObject *parent) : QStyledItemDelegate(parent) {}

QSize SourceTreeDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
	SourceTree *tree = qobject_cast<SourceTree *>(parent());
	QWidget *item = tree->indexWidget(index);

	if (!item) {
		return QStyledItemDelegate::sizeHint(option, index);
	}

	QSize hint = item->sizeHint();
#ifdef __ANDROID__
	/* 3-4  30 =30 dpAndroid  48
	 * QListView::item{min-height}
	 * 34i  3030 */
	hint.setHeight(qMax(hint.height(), 48));
#endif
	return hint;
}
