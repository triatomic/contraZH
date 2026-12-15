// WBQtCopyIcon.cpp -- see WBQtCopyIcon.h.
#include "WBQtCopyIcon.h"

#include <QColor>
#include <QIcon>
#include <QPainter>
#include <QPixmap>

// Draw the little "copy" glyph (two offset outlined rectangles).
// Painted rather than shipped as an asset because the Qt side carries no icon resources at all,
// and QStyle has no standard copy icon that renders consistently across styles. Stroked in the
// supplied text colour so it follows whichever theme is active.
QIcon WBQt_MakeCopyIcon(const QColor &ink)
{
	const int px = 16;
	QPixmap pm(px, px);
	pm.fill(Qt::transparent);

	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);
	QPen pen(ink);
	pen.setWidthF(1.2);
	p.setPen(pen);
	p.setBrush(Qt::NoBrush);
	// back sheet (up-right), then the front sheet overlapping it (down-left). Kept inside
	// 1.5..14.5 so the 1.2px stroke can't clip against the pixmap edge.
	p.drawRect(QRectF(5.5, 1.5, 8.0, 8.0));
	p.drawRect(QRectF(2.5, 6.5, 8.0, 8.0));
	p.end();

	return QIcon(pm);
}
