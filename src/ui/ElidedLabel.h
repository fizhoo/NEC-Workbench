#pragma once

#include <QLabel>
#include <QPainter>

namespace necwb::ui {

// A one-line label that ends in "…" when its text does not fit, so a long value cannot set
// the minimum width of the panel it sits in.
class ElidedLabel final : public QLabel {
public:
    using QLabel::QLabel;

    [[nodiscard]] auto minimumSizeHint() const -> QSize override
    {
        return {0, QLabel::minimumSizeHint().height()};
    }

    // Items shown whole or not at all, never cut inside: where they do not all fit, they are
    // left out from the first, so the one to keep longest goes last. text() is them all.
    void setItems(const QStringList& items, const QString& separator)
    {
        items_ = items;
        separator_ = separator;
        setText(items.join(separator));
    }

    // What is drawn at the label's width.
    [[nodiscard]] auto shownText() const -> QString
    {
        const auto width = contentsRect().width();
        if (items_.isEmpty() || text() != items_.join(separator_))
            return fontMetrics().elidedText(text(), Qt::ElideRight, width);
        for (qsizetype first = 0; first < items_.size(); ++first) {
            const auto shown = items_.mid(first).join(separator_);
            if (fontMetrics().horizontalAdvance(shown) <= width) return shown;
        }
        return {};
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.drawText(contentsRect(), alignment() | Qt::TextSingleLine, shownText());
    }

private:
    QStringList items_;
    QString separator_;
};

}
