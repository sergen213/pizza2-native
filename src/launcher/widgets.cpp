#include "launcher/widgets.h"
#include <QAccessible>
#include <QButtonGroup>
#include <QDesktopServices>
#include <QEvent>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QStyle>
#include <QTimer>
#include <QUrl>
#include <QWheelEvent>
#include "launcher/theme.h"

namespace pc2::launcher {
namespace {
const QString kPizza = ":/icon/pizza2-native.svg";

// Left to right, wrapping, one row height per line.
class FlowLayout : public QLayout {
public:
    ~FlowLayout() override { while (auto* item = takeAt(0)) delete item; }
    void addItem(QLayoutItem* item) override { items_.append(item); }
    int count() const override { return int(items_.size()); }
    QLayoutItem* itemAt(int i) const override { return items_.value(i); }
    QLayoutItem* takeAt(int i) override { return i >= 0 && i < items_.size() ? items_.takeAt(i) : nullptr; }
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return arrange({0, 0, width, 0}, false); }
    void setGeometry(const QRect& r) override { QLayout::setGeometry(r); arrange(r, true); }
    QSize sizeHint() const override {
        QSize s;
        for (const auto* item : items_) if (!item->isEmpty()) s = {s.width() + item->sizeHint().width() + kGap, std::max(s.height(), item->sizeHint().height())};
        return s;
    }
    QSize minimumSize() const override {
        QSize s;
        for (const auto* item : items_) s = s.expandedTo(item->minimumSize());
        return s;
    }
private:
    static constexpr int kGap = 10;
    int arrange(const QRect& r, bool apply) const {
        int y = r.y();
        for (qsizetype first = 0; first < items_.size();) {
            int x = r.x(), height = 0;
            qsizetype end = first;
            for (; end < items_.size(); ++end) {
                if (items_[end]->isEmpty()) continue;
                const QSize hint = items_[end]->sizeHint();
                if (x > r.x() && x + hint.width() > r.x() + r.width()) break;
                x += hint.width() + kGap;
                height = std::max(height, hint.height());
            }
            x = r.x();
            for (; apply && first < end; ++first) {
                if (items_[first]->isEmpty()) continue;
                const QSize hint = items_[first]->sizeHint().boundedTo({r.width(), height});
                items_[first]->setGeometry({{x, y + (height - hint.height()) / 2}, hint});
                x += hint.width() + kGap;
            }
            first = end;
            y += height + (height ? kGap : 0);
        }
        return std::max(0, y - kGap - r.y());
    }
    QList<QLayoutItem*> items_;
};
} // namespace

Awning::Awning(QWidget* parent) : QWidget(parent) { setFixedHeight(26); }
void Awning::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int count = std::max(8, width() / 34);
    const double w = double(width()) / count, drop = 10;
    p.fillRect(rect(), theme().window);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < count; ++i) {
        QPainterPath flap;
        const double x = i * w;
        flap.moveTo(x, 0);
        flap.lineTo(x + w, 0);
        flap.lineTo(x + w, height() - drop - 2);
        flap.arcTo(QRectF(x, height() - 2 * drop - 2, w, 2 * drop), 0, -180);
        flap.closeSubpath();
        p.fillPath(flap.translated(0, 2), QColor(60, 20, 10, 50));
        p.fillPath(flap, i % 2 ? QColor("#fff6e4") : QColor("#c8372d"));
    }
    QLinearGradient shade(0, 0, 0, height());
    shade.setColorAt(0, QColor(0, 0, 0, 0));
    shade.setColorAt(0.6, QColor(60, 20, 10, 26));
    p.fillRect(QRectF(0, 0, width(), height() - drop - 2), shade);
}

Hero::Hero(QWidget* parent) : QWidget(parent) {}
void Hero::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(rect(), 12, 12);
    p.setClipPath(clip);
    p.fillRect(rect(), QColor("#241510"));
    const int art_height = std::min(height(), width() * 9 / 16);
    const QSize art(art_height * 16 / 9, art_height);
    if (art_.isNull() || art_.deviceIndependentSize().toSize() != art) art_ = svg_pixmap(":/art/oven.svg", art, devicePixelRatioF());
    const int x = std::max(width() - art.width(), 190); // cut off on the right rather than run under the text
    p.drawPixmap(x, height() - art.height(), art_);
    QLinearGradient fade(x, 0, x + art.width() * 0.55, 0); // keeps text readable where it meets the picture
    fade.setColorAt(0, QColor("#241510"));
    fade.setColorAt(1, QColor(36, 21, 16, 0));
    p.fillRect(QRectF(x - 1, 0, art.width() * 0.55 + 1, height()), fade);
}

Toggle::Toggle(QWidget* parent) : QAbstractButton(parent) {
    setCheckable(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(sizeHint());
}
void Toggle::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto& t = theme();
    const QRectF track(4, 5, width() - 8, height() - 10);
    p.setPen(isChecked() ? QPen(Qt::NoPen) : QPen(t.control, 1.5));
    p.setBrush(!isEnabled() ? t.border : isChecked() ? t.accent : t.raised);
    p.drawRoundedRect(track, track.height() / 2, track.height() / 2);
    const double d = track.height() - 6;
    p.setPen(Qt::NoPen);
    p.setBrush(isChecked() ? t.on_accent : t.control);
    p.drawEllipse(QRectF(isChecked() ? track.right() - d - 3 : track.left() + 3, track.top() + 3, d, d));
    if (hasFocus()) {
        p.setPen(QPen(t.focus, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), height() / 2.0, height() / 2.0);
    }
}

Choice::Choice(QWidget* parent) : QComboBox(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setSizeAdjustPolicy(QComboBox::AdjustToContents);
    setMaxVisibleItems(14);
}
QSize Choice::sizeHint() const {
    int w = 0;
    for (int i = 0; i < count(); ++i) w = std::max(w, fontMetrics().horizontalAdvance(itemText(i)));
    return {std::clamp(w + 54, 190, 380), 38};
}
void Choice::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto& t = theme();
    const bool focus = hasFocus();
    const double inset = focus ? 1 : 0.5;
    p.setPen(QPen(focus ? t.focus : isEnabled() ? t.control : t.border, focus ? 2 : 1));
    p.setBrush(isEnabled() ? t.raised : t.surface);
    p.drawRoundedRect(QRectF(rect()).adjusted(inset, inset, -inset, -inset), 7, 7);
    p.setPen(isEnabled() ? t.text : t.muted);
    const QRect text = rect().adjusted(12, 0, -34, 0);
    p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(currentText(), Qt::ElideRight, text.width()));
    p.setPen(QPen(isEnabled() ? t.muted : t.border, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF c(width() - 20, height() / 2.0);
    p.drawPolyline(QPolygonF({c + QPointF(-5, -2.5), c + QPointF(0, 2.5), c + QPointF(5, -2.5)}));
}
void Choice::wheelEvent(QWheelEvent* e) { hasFocus() ? QComboBox::wheelEvent(e) : e->ignore(); }

Segmented::Segmented(const QStringList& options, QWidget* parent) : QWidget(parent), group_(new QButtonGroup(this)) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    for (int i = 0; i < options.size(); ++i) {
        auto* b = new QPushButton(options[i]);
        b->setCheckable(true);
        b->setProperty("segment", i == 0 ? "first" : i + 1 == options.size() ? "last" : "true");
        group_->addButton(b, i);
        row->addWidget(b);
    }
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}
void Segmented::set_index(int index) { if (auto* b = group_->button(index)) b->setChecked(true); }
void Segmented::on_change(std::function<void(int)> f) {
    connect(group_, &QButtonGroup::idToggled, this, [f = std::move(f)](int id, bool on) { if (on) f(id); });
}
void Segmented::set_accessible_name(const QString& name) {
    setAccessibleName(name);
    for (auto* b : group_->buttons()) b->setAccessibleName(name + ": " + b->text());
}

ProfileCard::ProfileCard(const QString& title, const QString& text, bool enhanced, QWidget* parent) : QAbstractButton(parent), description_(text), enhanced_(enhanced) {
    setText(title);
    setCheckable(true);
    setAccessibleDescription(text);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}
int ProfileCard::height_at(int width) const {
    const int text_width = std::max(80, width - 14 - 128 - 16 - 36);
    const int text_height = fontMetrics().boundingRect(0, 0, text_width, 1000, Qt::TextWordWrap, description_).height();
    return std::max(118, 16 + 26 + text_height + 16);
}
bool ProfileCard::event(QEvent* e) {
    if (e->type() == QEvent::Enter || e->type() == QEvent::Leave) update();
    return QAbstractButton::event(e);
}
void ProfileCard::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto& t = theme();
    const bool on = isChecked();
    const double pen = hasFocus() || on ? 2.5 : 1;
    p.setPen(QPen(hasFocus() ? t.focus : on ? t.accent : underMouse() ? t.control : t.border, pen));
    p.setBrush(t.surface);
    p.drawRoundedRect(QRectF(rect()).adjusted(pen / 2, pen / 2, -pen / 2, -pen / 2), 10, 10);

    // The same drawing twice: at 30 pixels enlarged without smoothing, and at full resolution.
    const QRectF screen(14, height() / 2.0 - 41, 128, 82);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#17100d"));
    p.drawRoundedRect(screen, 5, 5);
    const QRectF picture = enhanced_ ? screen.adjusted(5, 5, -5, -5) : QRectF(screen.center().x() - 48, screen.top() + 5, 96, 72);
    p.fillRect(picture, QColor("#2f6b34"));
    const double pizza = 64;
    const QRectF place(picture.center() - QPointF(pizza / 2, pizza / 2), QSizeF(pizza, pizza));
    if (enhanced_) p.drawPixmap(place, svg_pixmap(kPizza, {64, 64}, devicePixelRatioF()), QRectF(QPointF(), QSizeF(64, 64) * devicePixelRatioF()));
    else p.drawPixmap(place, svg_pixmap(kPizza, {18, 18}, 1), QRectF(0, 0, 18, 18));

    const int x = int(screen.right()) + 16;
    QFont bold = font();
    bold.setPixelSize(17);
    bold.setWeight(QFont::Bold);
    p.setFont(bold);
    p.setPen(t.text);
    p.drawText(QRect(x, 16, width() - x - 40, 24), Qt::AlignLeft | Qt::AlignVCenter, text());
    p.setFont(font());
    p.setPen(t.muted);
    p.drawText(QRect(x, 42, width() - x - 14, height() - 46), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, description_);

    const QRectF mark(width() - 34, 16, 20, 20);
    p.setPen(QPen(on ? t.accent : t.control, 2));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(mark);
    if (on) { p.setPen(Qt::NoPen); p.setBrush(t.accent); p.drawEllipse(mark.adjusted(5, 5, -5, -5)); }
}

CardPair::CardPair(ProfileCard* first, ProfileCard* second) : layout_(new QBoxLayout(QBoxLayout::LeftToRight, this)), first_(first), second_(second) {
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(14);
    layout_->addWidget(first, 1);
    layout_->addWidget(second, 1);
}
void CardPair::resizeEvent(QResizeEvent* e) {
    const int width = e->size().width();
    const bool stacked = width < 640;
    layout_->setDirection(stacked ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    const int card = stacked ? width : (width - layout_->spacing()) / 2;
    const int height = std::max(first_->height_at(card), second_->height_at(card));
    first_->setFixedHeight(height);
    second_->setFixedHeight(height);
}

QColor tone_color(Tone tone) {
    switch (tone) {
    case Tone::Good: return theme().good;
    case Tone::Warn: return theme().warn;
    case Tone::Bad: return theme().bad;
    case Tone::Info: break;
    }
    return theme().focus;
}

Banner::Banner(QWidget* parent) : QFrame(parent), icon_(new QLabel), text_(new QLabel) {
    setObjectName("banner");
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(14, 11, 14, 11);
    row->setSpacing(12);
    icon_->setFixedSize(24, 24);
    text_->setWordWrap(true);
    text_->setTextFormat(Qt::RichText);
    text_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    row->addWidget(icon_, 0, Qt::AlignTop);
    row->addWidget(text_, 1);
    hide();
}
void Banner::show_message(Tone tone, const QString& headline, const QString& detail) {
    const QColor color = tone_color(tone);
    setStyleSheet(QString("QFrame#banner { background: %1; border: 1px solid %2; border-left: 5px solid %2; border-radius: 8px; }").arg(theme().raised.name(), color.name()));
    icon_->setPixmap(icon(tone == Tone::Good ? "check" : tone == Tone::Info ? "info" : "warning", color).pixmap(QSize(24, 24), devicePixelRatioF()));
    text_->setText("<b>" + headline.toHtmlEscaped() + "</b>" + (detail.isEmpty() ? QString() : "<br>" + detail.toHtmlEscaped().replace('\n', "<br>")));
    text_->setAccessibleName(headline + ". " + detail);
    show();
    // The button that caused the message may be further down the page; wait for the new layout, then scroll up to it.
    QTimer::singleShot(0, this, [this] {
        for (auto* p = parentWidget(); p; p = p->parentWidget())
            if (auto* area = qobject_cast<QScrollArea*>(p)) { area->ensureWidgetVisible(this, 0, 20); break; }
    });
    QAccessibleEvent event(this, QAccessible::Alert);
    QAccessible::updateAccessibility(&event);
}
void Banner::clear() { hide(); }

Card::Card(const QString& title, QWidget* parent) : QFrame(parent), body(new QVBoxLayout(this)) {
    setObjectName("card");
    body->setContentsMargins(18, 14, 18, 14);
    body->setSpacing(10);
    if (!title.isEmpty()) body->addWidget(text_label(title, "section"));
}
QLabel* Card::add_row(const QString& title, const QString& description, QWidget* control) {
    if (!first_row_) {
        auto* line = new QFrame;
        line->setObjectName("line");
        body->addWidget(line);
    }
    first_row_ = false;
    auto* row = new QHBoxLayout;
    row->setSpacing(18);
    auto* words = new QVBoxLayout;
    words->setSpacing(2);
    auto* name = text_label(title, "rowtitle");
    words->addWidget(name);
    QLabel* explained = nullptr;
    if (!description.isEmpty()) words->addWidget(explained = text_label(description, "muted"));
    row->addLayout(words, 1);
    if (control) {
        if (auto* segmented = dynamic_cast<Segmented*>(control)) segmented->set_accessible_name(title);
        else control->setAccessibleName(title);
        control->setAccessibleDescription(description);
        name->setBuddy(control);
        row->addWidget(control, 0, Qt::AlignVCenter | Qt::AlignRight);
    }
    body->addLayout(row);
    return explained;
}

Page::Page(const QString& title, const QString& subtitle, QWidget* parent) : QScrollArea(parent) {
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::NoFocus);
    auto* content = new QWidget;
    content->setObjectName("page");
    outer_ = new QVBoxLayout(content);
    body = new QVBoxLayout;
    body->setSpacing(16);
    outer_->addLayout(body);
    outer_->addStretch(1);
    if (!title.isEmpty()) {
        auto* head = new QVBoxLayout;
        head->setSpacing(3);
        head->addWidget(text_label(title, "title"));
        if (!subtitle.isEmpty()) head->addWidget(text_label(subtitle, "muted"));
        body->addLayout(head);
    }
    setWidget(content);
}
void Page::resizeEvent(QResizeEvent* e) {
    const int side = std::max(e->size().width() < 700 ? 16 : 28, (e->size().width() - 1080) / 2);
    outer_->setContentsMargins(side, 20, side, 24);
    QScrollArea::resizeEvent(e);
}

QLabel* text_label(const QString& text, const char* style) {
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    if (style) label->setObjectName(style);
    return label;
}
QPushButton* button(const QString& text, const char* icon_name, bool primary) {
    auto* b = new QPushButton(text);
    if (icon_name) { b->setIcon(icon(icon_name, primary ? theme().on_accent : theme().text)); b->setIconSize({20, 20}); }
    b->setProperty("primary", primary);
    b->setAutoDefault(true); // Enter activates the focused button
    return b;
}
QLayout* button_row(std::initializer_list<QWidget*> buttons) {
    auto* row = new FlowLayout;
    for (auto* b : buttons) row->addWidget(b);
    return row;
}
void repolish(QWidget* w) { w->style()->unpolish(w); w->style()->polish(w); }

QString human_size(uint64_t bytes) { return QLocale().formattedDataSize(qint64(bytes), 1, QLocale::DataSizeTraditionalFormat); }

void show_problem(QWidget* parent, const QString& headline, const QString& detail, const std::filesystem::path& log_folder) {
    auto* box = new QMessageBox(QMessageBox::Warning, headline, headline, QMessageBox::NoButton, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName("problem");
    box->setInformativeText(detail);
    box->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (!log_folder.empty()) {
        auto* open = box->addButton(QObject::tr("Open log folder"), QMessageBox::ActionRole);
        QObject::connect(open, &QAbstractButton::clicked, box, [log_folder] { open_folder(log_folder); });
    }
    box->setDefaultButton(box->addButton(QObject::tr("Close"), QMessageBox::RejectRole));
    box->open();
}
void ask(QWidget* parent, const QString& question, const QString& detail, const QString& yes, std::function<void()> on_yes) {
    auto* box = new QMessageBox(QMessageBox::Question, question, question, QMessageBox::NoButton, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName("question");
    box->setInformativeText(detail);
    auto* accept = box->addButton(yes, QMessageBox::AcceptRole);
    box->setDefaultButton(box->addButton(QObject::tr("Cancel"), QMessageBox::RejectRole));
    QObject::connect(accept, &QAbstractButton::clicked, parent, std::move(on_yes));
    box->open();
}
void open_folder(const std::filesystem::path& folder) {
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(folder.native())));
}
} // namespace pc2::launcher
