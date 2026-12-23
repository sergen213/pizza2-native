#pragma once
#include <QMainWindow>
#include <QStackedWidget>
#include "launcher/game_runner.h"
#include "launcher/pages.h"

class QToolButton;
namespace pc2::launcher {
class ImportWizard;
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(Services);

    Context& context() { return context_; }
    GameRunner& game() { return game_; }
    ImportWizard* wizard() const { return wizard_; } // null while the launcher pages are shown
    PageId page() const { return page_; }
    void open_page(PageId);
    void open_wizard(const QString& setup_file = {});
    void play();
    void stop_after_game() { quit_after_game_ = true; } // started with --skip-launcher: close with the game

protected:
    void closeEvent(QCloseEvent*) override;
    void resizeEvent(QResizeEvent*) override;

private:
    void apply_look(); // language and theme from the settings
    void rebuild();    // new widgets in the current language and theme
    void leave_wizard();
    QWidget* build_shell();
    QToolButton* preferences_button();
    void fit_sidebar();

    Context context_;
    GameRunner game_;
    ImportWizard* wizard_ = nullptr;
    PageId page_ = PlayPage;
    bool closing_ = false, quit_after_game_ = false;
    std::string language_, theme_;
    QWidget* sidebar_ = nullptr;
    QLabel* brand_ = nullptr;
    Banner* banner_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    std::vector<QToolButton*> nav_;
};

// Loads the launcher's translation; empty follows the desktop. Returns the language in use ("en", "de", "tr").
QString apply_language(const std::string& choice);
} // namespace pc2::launcher
