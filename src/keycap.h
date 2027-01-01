#pragma once

#include "theme.h"

#include <QAbstractButton>
#include <QEnterEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <functional>

class KeycapButton : public QAbstractButton {
public:
    explicit KeycapButton(bool isoEnter = false, bool modifierStyle = false,
                          bool fnStyle = false, QWidget *parent = nullptr)
        : QAbstractButton(parent), isoEnter_(isoEnter), modifierStyle_(modifierStyle), fnStyle_(fnStyle)
    {
        setCursor(Qt::PointingHandCursor);
        setMouseTracking(true);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setMinimumHeight(fnStyle ? 28 : 42);
    }

    void setTheme(const ThemeColors *theme)
    {
        theme_ = theme;
        update();
    }

    void setLabels(const QString &primary, const QString &subTopLeft, const QString &subBottomRight, bool dead)
    {
        if (primary_ == primary && subTopLeft_ == subTopLeft
            && subBottomRight_ == subBottomRight && dead_ == dead)
            return;
        primary_ = primary;
        subTopLeft_ = subTopLeft;
        subBottomRight_ = subBottomRight;
        dead_ = dead;
        setText(primary);
        update();
    }

    void setStates(bool selected, bool held, bool dirty)
    {
        if (selected_ == selected && held_ == held && dirty_ == dirty)
            return;
        selected_ = selected;
        held_ = held;
        dirty_ = dirty;
        update();
    }

    void setRightClickHandler(std::function<void()> handler)
    {
        onRightClick_ = std::move(handler);
    }

protected:
    bool hitButton(const QPoint &pos) const override
    {
        if (!rect().contains(pos))
            return false;
        if (!isoEnter_)
            return true;
        const int halfY = height() / 2;
        const int notchW = width() / 6;
        return !(pos.x() < notchW && pos.y() >= halfY);
    }

    void enterEvent(QEnterEvent *event) override
    {
        hovered_ = true;
        update();
        QAbstractButton::enterEvent(event);
    }

    void leaveEvent(QEvent *event) override
    {
        hovered_ = false;
        update();
        QAbstractButton::leaveEvent(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::RightButton && hitButton(event->pos())) {
            if (onRightClick_)
                onRightClick_();
            event->accept();
            return;
        }
        QAbstractButton::mousePressEvent(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        if (!theme_)
            return;
        const auto &t = *theme_;

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF r = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.5);
        const QPainterPath shape = buildShape(r);

        // Background fill
        QColor fill = modifierStyle_ ? t.keyMod : t.key;
        if (!isEnabled()) {
            fill = t.chassis;
        } else if (held_) {
            fill = t.heldBg;
        } else if (selected_) {
            fill = t.primarySoft;
        } else if (hovered_) {
            fill = t.keyHover;
        }

        // Bottom depth shadow (keycap lip)
        if (!held_ && isEnabled()) {
            QPainterPath lip = buildShape(r.translated(0.0, 1.5));
            p.fillPath(lip, selected_ ? t.primaryBorder : t.borderStrong);
        }

        p.fillPath(shape, fill);

        // Border
        QPen pen;
        if (held_) {
            pen = QPen(t.heldBorder, 1.4);
        } else if (selected_) {
            pen = QPen(t.primaryBorder, 1.8);
        } else if (dead_ && isEnabled()) {
            pen = QPen(t.brandA, 1.2, Qt::DashLine);
        } else if (hovered_ && isEnabled()) {
            pen = QPen(t.primaryBorder, 1.2);
        } else {
            pen = QPen(t.border, 1.0);
        }
        p.setPen(pen);
        p.drawPath(shape);

        // Content rect (for ISO Enter, center text inside the right/upper area)
        QRectF content = r.adjusted(4, 2, -4, -3);
        if (isoEnter_)
            content.adjust(r.width() / 6.0, 0, 0, 0);

        if (!isEnabled())
            p.setOpacity(0.45);

        // Secondary top-left legend (opposite Shift/Base level)
        if (!modifierStyle_ && !subTopLeft_.isEmpty()) {
            QFont subFont = font();
            subFont.setPixelSize(9);
            subFont.setWeight(QFont::Normal);
            p.setFont(subFont);
            p.setPen(held_ ? t.heldFg : t.textMuted);
            p.drawText(content, Qt::AlignLeft | Qt::AlignTop, subTopLeft_);
        }

        // Secondary bottom-right legend (AltGr level)
        if (!modifierStyle_ && !dead_ && !subBottomRight_.isEmpty()) {
            QFont subFont = font();
            subFont.setPixelSize(9);
            subFont.setWeight(QFont::Medium);
            p.setFont(subFont);
            p.setPen(held_ ? t.heldFg : t.subAltGr);
            p.drawText(content, Qt::AlignRight | Qt::AlignBottom, subBottomRight_);
        }

        // Primary label
        QFont mainFont = font();
        if (dead_) {
            mainFont.setPixelSize(16);
            mainFont.setWeight(QFont::Bold);
        } else if (modifierStyle_ || fnStyle_ || primary_.size() > 2) {
            mainFont.setPixelSize(primary_.size() > 5 ? 9 : 10);
            mainFont.setWeight(held_ ? QFont::DemiBold : QFont::Medium);
        } else {
            mainFont.setPixelSize(13);
            mainFont.setWeight(QFont::DemiBold);
        }
        p.setFont(mainFont);

        QColor mainColor = t.text;
        if (held_)
            mainColor = t.heldFg;
        else if (dead_)
            mainColor = t.dead;
        else if (modifierStyle_)
            mainColor = t.textMuted;

        p.setPen(mainColor);
        if (dead_) {
            QRectF topArea = content.adjusted(0, 1, 0, -10);
            p.drawText(topArea, Qt::AlignCenter, primary_);
            QFont tagFont = font();
            tagFont.setPixelSize(7);
            tagFont.setWeight(QFont::Bold);
            tagFont.setLetterSpacing(QFont::AbsoluteSpacing, 0.4);
            p.setFont(tagFont);
            p.drawText(content.adjusted(0, 0, 0, -1), Qt::AlignHCenter | Qt::AlignBottom,
                       QStringLiteral("DEAD"));
        } else {
            p.drawText(content, Qt::AlignCenter, primary_);
        }

        // Dirty dot (top-right corner)
        if (dirty_) {
            p.setPen(Qt::NoPen);
            p.setBrush(t.dirty);
            p.drawEllipse(QPointF(r.right() - 5.5, r.top() + 5.5), 2.8, 2.8);
        }
    }

private:
    QPainterPath buildShape(const QRectF &r) const
    {
        constexpr qreal rad = 5.0;
        QPainterPath path;
        if (!isoEnter_) {
            path.addRoundedRect(r, rad, rad);
            return path;
        }
        const qreal x0 = r.left();
        const qreal x1 = r.left() + r.width() / 6.0;
        const qreal x2 = r.right();
        const qreal y0 = r.top();
        const qreal y1 = r.top() + r.height() / 2.0;
        const qreal y2 = r.bottom();

        path.moveTo(x0 + rad, y0);
        path.lineTo(x2 - rad, y0);
        path.quadTo(x2, y0, x2, y0 + rad);
        path.lineTo(x2, y2 - rad);
        path.quadTo(x2, y2, x2 - rad, y2);
        path.lineTo(x1 + rad, y2);
        path.quadTo(x1, y2, x1, y2 - rad);
        path.lineTo(x1, y1 + rad);
        path.quadTo(x1, y1, x1 - rad, y1);
        path.lineTo(x0 + rad, y1);
        path.quadTo(x0, y1, x0, y1 - rad);
        path.lineTo(x0, y0 + rad);
        path.quadTo(x0, y0, x0 + rad, y0);
        path.closeSubpath();
        return path;
    }

    const ThemeColors *theme_ = nullptr;
    bool isoEnter_ = false;
    bool modifierStyle_ = false;
    bool fnStyle_ = false;
    bool hovered_ = false;
    bool selected_ = false;
    bool held_ = false;
    bool dirty_ = false;
    bool dead_ = false;
    QString primary_;
    QString subTopLeft_;
    QString subBottomRight_;
    std::function<void()> onRightClick_;
};
