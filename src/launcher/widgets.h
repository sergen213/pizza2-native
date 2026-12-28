#pragma once
#include <QAbstractButton>
#include <QBoxLayout>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <filesystem>
#include <functional>

class QButtonGroup;
namespace pc2::launcher {
// Red and cream shop awning along the top edge.
class Awning : public QWidget {
public:
    explicit Awning(QWidget* parent = nullptr);
protected:
    void paintEvent(QPaintEvent*) override;
};

// The oven scene. Text and buttons placed inside sit on its dark left side.
class Hero : public QWidget {
public:
    explicit Hero(QWidget* parent = nullptr);
protected:
    void paintEvent(QPaintEvent*) override;
private:
    QPixmap art_;
};

class Toggle : public QAbstractButton {
public:
    explicit Toggle(QWidget* parent = nullptr);
    QSize sizeHint() const override { return {54, 32}; }
protected:
    void paintEvent(QPaintEvent*) override;
};

// Combo box painted in the theme. Ignores the wheel unless focused, so scrolling a page changes nothing.
class Choice : public QComboBox {
public:
    explicit Choice(QWidget* parent = nullptr);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return {150, 38}; }
protected:
    void paintEvent(QPaintEvent*) override;
    void wheelEvent(QWheelEvent*) override;
};

// A few exclusive options side by side.
class Segmented : public QWidget {
public:
    Segmented(const QStringList& options, QWidget* parent = nullptr);
    void set_index(int);
    void on_change(std::function<void(int)>);
    void set_accessible_name(const QString&);
private:
    QButtonGroup* group_;
};

// Selectable picture card for a presentation profile. The preview shows what changes: a 4:3 picture with
// hard pixels, or a wide smooth one.
class ProfileCard : public QAbstractButton {
public:
    ProfileCard(const QString& title, const QString& text, bool enhanced, QWidget* parent = nullptr);
    QSize sizeHint() const override { return {380, 118}; }
    int height_at(int width) const; // the description wraps
protected:
    void paintEvent(QPaintEvent*) override;
    bool event(QEvent*) override;
private:
    QString description_;
    bool enhanced_;
};

// Two cards side by side, or stacked when narrow.
class CardPair : public QWidget {
public:
    CardPair(ProfileCard* first, ProfileCard* second);
protected:
    void resizeEvent(QResizeEvent*) override;
private:
    QBoxLayout* layout_;
    ProfileCard *first_, *second_;
};

enum class Tone { Info, Good, Warn, Bad };
QColor tone_color(Tone);
// Coloured message strip with an icon; hidden while empty.
class Banner : public QFrame {
public:
    explicit Banner(QWidget* parent = nullptr);
    void show_message(Tone, const QString& headline, const QString& detail = {});
    void clear();
private:
    QLabel *icon_, *text_;
};

// Rounded box of setting rows.
class Card : public QFrame {
public:
    explicit Card(const QString& title = {}, QWidget* parent = nullptr);
    QLabel* add_row(const QString& title, const QString& description, QWidget* control); // the label of the description, if there is one
    QVBoxLayout* body;
private:
    bool first_row_ = true;
};

// Scrolling page with a title; content stays at a readable width.
class Page : public QScrollArea {
public:
    explicit Page(const QString& title, const QString& subtitle = {}, QWidget* parent = nullptr);
    QVBoxLayout* body;
protected:
    void resizeEvent(QResizeEvent*) override;
private:
    QVBoxLayout* outer_;
};

QLabel* text_label(const QString& text, const char* style = nullptr); // wraps, plain text
QPushButton* button(const QString& text, const char* icon_name = nullptr, bool primary = false);
QLayout* button_row(std::initializer_list<QWidget*> buttons);          // wraps on narrow windows
void repolish(QWidget*);
QString human_size(uint64_t bytes);

// Message with a details box, for errors that need an answer. Non-blocking.
void show_problem(QWidget* parent, const QString& headline, const QString& detail, const std::filesystem::path& log_folder = {});
void ask(QWidget* parent, const QString& question, const QString& detail, const QString& yes, std::function<void()> on_yes);
void open_folder(const std::filesystem::path&); // creates it first, so an empty save folder opens too
} // namespace pc2::launcher
