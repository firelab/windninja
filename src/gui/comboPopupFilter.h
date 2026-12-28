#pragma once

#include <QAbstractItemView>
#include <QComboBox>
#include <QEvent>
#include <QGuiApplication>
#include <QScreen>

class ComboPopupFilter final : public QObject
{
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if(event->type() != QEvent::Show)
            return false;
        auto *popup = qobject_cast<QWidget *>(object);
        if(!popup || popup->windowType() != Qt::Popup)
            return false;
        auto *combo = qobject_cast<QComboBox *>(popup->parentWidget());
        if(!combo || combo->view()->window() != popup)
            return false;

        // Preserve Qt's placement unless the list entirely misses the control's screen.
        auto *screen = QGuiApplication::screenAt(combo->mapToGlobal(combo->rect().center()));
        if(!screen || screen->geometry().intersects(popup->geometry()))
            return false;

        const QRect area = screen->availableGeometry();
        QPoint pos = combo->mapToGlobal(QPoint(0, combo->height()));
        if(pos.y() + popup->height() > area.y() + area.height())
            pos.setY(combo->mapToGlobal(QPoint()).y() - popup->height());
        popup->move(qBound(area.x(), pos.x(), area.x() + qMax(0, area.width() - popup->width())),
                    qBound(area.y(), pos.y(), area.y() + qMax(0, area.height() - popup->height())));
        return false;
    }
};
