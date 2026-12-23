#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include "launcher/diagnostics.h"
#include "launcher/pages.h"
#include "launcher/theme.h"

namespace pc2::launcher {
namespace {
constexpr TestStatus kStatuses[] = {TestStatus::Pass, TestStatus::Fail, TestStatus::Skipped, TestStatus::Blocked, TestStatus::Unverified};
// The report's own words, the same in every language.
const char* status_name(TestStatus s) {
    static const char* const names[] = {"PASS", "FAIL", "SKIPPED", "BLOCKED", "UNVERIFIED"};
    return names[int(s)];
}
Tone status_tone(TestStatus s) { return s == TestStatus::Pass ? Tone::Good : s == TestStatus::Fail ? Tone::Bad : s == TestStatus::Skipped ? Tone::Info : Tone::Warn; }

class DiagnosticsView : public Page {
    Q_DECLARE_TR_FUNCTIONS(DiagnosticsPage)
public:
    explicit DiagnosticsView(Context& context) : Page(tr("Diagnostics")), context_(context) {
        banner_ = new Banner;
        body->addWidget(banner_);
        auto* tests = new Card(tr("Self-test"));
        tests->body->addWidget(text_label(tr("Checks the game files, graphics, sound and the save folder on this computer. Every result is shown as the game reports it."), "muted"));
        self_test_ = button(tr("Run self-test"), "diagnostics", true);
        self_test_->setObjectName("self_test");
        benchmark_ = button(tr("Run benchmark"));
        stop_ = button(tr("Stop"));
        stop_->hide();
        tests->body->addLayout(button_row({self_test_, benchmark_, stop_}));
        bar_ = new QProgressBar;
        bar_->setRange(0, 0);
        bar_->setTextVisible(false);
        bar_->setAccessibleName(tr("Running"));
        bar_->hide();
        tests->body->addWidget(bar_);
        results_ = new QTableWidget(0, 3);
        results_->setObjectName("results");
        results_->setAccessibleName(tr("Self-test results"));
        results_->setHorizontalHeaderLabels({tr("Result"), tr("Test"), tr("Details")});
        results_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        results_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        results_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        results_->verticalHeader()->hide();
        results_->setShowGrid(false);
        results_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        results_->setSelectionBehavior(QAbstractItemView::SelectRows);
        results_->setTabKeyNavigation(false);
        results_->hide();
        tests->body->addWidget(results_);
        output_ = new QPlainTextEdit;
        output_->setObjectName("output");
        output_->setReadOnly(true);
        output_->setAccessibleName(tr("Program output"));
        output_->setMinimumHeight(140);
        output_->hide();
        tests->body->addWidget(output_);
        body->addWidget(tests);

        auto* report = new Card(tr("Help with a problem"));
        export_ = button(tr("Export report…"));
        export_->setObjectName("export");
        report->add_row(tr("Diagnostic report"), tr("Saves settings, logs and system details to one file. It contains no game files."), export_);
        auto* logs = button(tr("Open log folder"), "folder");
        report->add_row(tr("Log files"), qs(context_.services.paths.log_file().parent_path()), logs);
        report->add_row(tr("Log detail"), {}, bind_choice<std::string>(context_, &Settings::log_level, {{tr("Errors only"), "error"}, {tr("Warnings"), "warn"}, {tr("Normal"), "info"}, {tr("Detailed"), "debug"}, {tr("Everything"), "trace"}}));
        report->add_row(tr("Performance display"), tr("Shows frame rate and timing on top of the game."), bind_toggle(context_, &Settings::overlay));
        body->addWidget(report);

        auto* hardware = new Card(tr("This computer"));
        auto* form = new QFormLayout;
        form->setHorizontalSpacing(24);
        form->setVerticalSpacing(7);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        for (const auto& fact : hardware_facts()) add_fact(form, fact.name, fact.value);
        renderer_ = add_fact(form, tr("Renderer"), tr("Shown after the self-test"));
        hardware->body->addLayout(form);
        body->addWidget(hardware);

        connect(self_test_, &QPushButton::clicked, this, [this] { run_self_test(); });
        connect(benchmark_, &QPushButton::clicked, this, [this] {
            start({"--benchmark"}, [this](const ToolResult& r) {
                show_output(r);
                if (!r.started) return not_started(r);
                if (r.crashed || r.exit_code) return banner_->show_message(Tone::Bad, tr("The benchmark did not finish"), r.crashed ? tr("The program stopped unexpectedly.") : tr("Error code %1").arg(r.exit_code));
                banner_->show_message(Tone::Info, tr("The benchmark has ended"), tr("Its output is shown below."));
            });
        });
        connect(export_, &QPushButton::clicked, this, [this] {
            const QString file = QFileDialog::getSaveFileName(this, tr("Save the diagnostic report"), QDir::home().filePath("pizza2-diagnostics-" + QDate::currentDate().toString(Qt::ISODate) + ".txt"));
            if (!file.isEmpty()) export_report(file);
        });
        connect(logs, &QPushButton::clicked, this, [this] { open_folder(context_.services.paths.log_file().parent_path()); });
        connect(stop_, &QPushButton::clicked, this, [this] { stopped_ = true; if (process_) process_->kill(); });
    }

private:
    QLabel* add_fact(QFormLayout* form, const QString& name, const QString& value) {
        auto* text = text_label(value);
        text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(text_label(name, "muted"), text);
        return text;
    }

    void start(const QStringList& arguments, std::function<void(ToolResult)> done) {
        if (context_.busy()) return;
        context_.settings.flush();
        banner_->clear();
        results_->hide();
        output_->hide();
        stopped_ = false;
        for (auto* b : {self_test_, benchmark_, export_}) b->setEnabled(false);
        bar_->show();
        stop_->show();
        stop_->setFocus();
        context_.begin_job();
        process_ = run_tool(this, context_.services.game_binary, context_.game_arguments(arguments), [this, done = std::move(done)](const ToolResult& r) {
            context_.end_job();
            for (auto* b : {self_test_, benchmark_, export_}) b->setEnabled(true);
            bar_->hide();
            stop_->hide();
            if (stopped_) return banner_->show_message(Tone::Info, tr("Stopped"), tr("There is no result."));
            done(r);
        });
    }
    void not_started(const ToolResult& r) { banner_->show_message(Tone::Bad, tr("The game program could not be started"), qs(context_.services.game_binary) + "\n" + r.output); }
    void show_output(const ToolResult& r) {
        if (!r.started || r.output.trimmed().isEmpty()) return;
        output_->setPlainText(r.output.trimmed());
        output_->show();
    }

    void run_self_test() {
        auto folder = std::make_shared<QTemporaryDir>();
        const QString file = folder->filePath("self-test.json");
        start({"--self-test", "--self-test-json", file}, [this, folder, file](const ToolResult& r) {
            if (!r.started) return not_started(r);
            QFile json(file);
            const auto report = json.open(QIODevice::ReadOnly) ? parse_self_test(json.readAll()) : SelfTestReport{};
            if (!report.valid) {
                show_output(r);
                return banner_->show_message(Tone::Bad, tr("The self-test gave no results"), r.crashed ? tr("The program stopped unexpectedly.") : tr("Error code %1").arg(r.exit_code));
            }
            show_report(report, r);
        });
    }

    void show_report(const SelfTestReport& report, const ToolResult& r) {
        QStringList counts;
        for (const auto s : kStatuses) if (const int n = report.count(s)) counts << QString("%1 %2").arg(n).arg(status_name(s));
        const int failed = report.count(TestStatus::Fail), passed = report.count(TestStatus::Pass), total = int(report.tests.size());
        // The game exits with 1 for failed and 2 for blocked tests; any other mix means the report is not the whole story.
        const bool bad_exit = r.crashed || (r.exit_code != 0 && failed == 0 && report.count(TestStatus::Blocked) == 0);
        if (bad_exit) counts << (r.crashed ? tr("The program stopped unexpectedly after writing its report.") : tr("The program returned error code %1.").arg(r.exit_code));
        if (failed) banner_->show_message(Tone::Bad, tr("%n tests failed", nullptr, failed), counts.join(", "));
        else if (passed == total && !bad_exit) banner_->show_message(Tone::Good, tr("All tests passed"), counts.join(", "));
        else banner_->show_message(Tone::Warn, tr("No test failed, but not everything was checked"), counts.join(", "));

        results_->setRowCount(total);
        for (int row = 0; row < total; ++row) {
            const auto& t = report.tests[size_t(row)];
            auto* status = new QTableWidgetItem(status_name(t.status));
            status->setForeground(tone_color(status_tone(t.status)));
            QFont bold = results_->font();
            bold.setBold(true);
            status->setFont(bold);
            results_->setItem(row, 0, status);
            results_->setItem(row, 1, new QTableWidgetItem(QString(t.name).replace('_', ' ')));
            QStringList details;
            if (!t.reason.isEmpty()) details << t.reason;
            if (t.duration_ms >= 0) details << QString("%1 ms").arg(t.duration_ms);
            results_->setItem(row, 2, new QTableWidgetItem(details.join(" – ")));
        }
        results_->resizeRowsToContents();
        int height = results_->horizontalHeader()->sizeHint().height() + 6;
        for (int row = 0; row < std::min(12, total); ++row) height += results_->rowHeight(row);
        results_->setFixedHeight(height);
        results_->show();
        renderer_->setText(report.backend.isEmpty() ? tr("Not reported") : report.renderer_initialized ? report.backend : tr("%1 (did not start)").arg(report.backend));
    }

    void export_report(const QString& file) {
        const auto before = QFileInfo(file).lastModified();
        start({"--export-diagnostics", file}, [this, file, before](const ToolResult& r) {
            if (!r.started) return not_started(r);
            const QFileInfo written(file);
            if (r.crashed || r.exit_code || !written.exists() || !written.size() || (before.isValid() && written.lastModified() == before)) {
                show_output(r);
                return banner_->show_message(Tone::Bad, tr("The report was not written"), file);
            }
            banner_->show_message(Tone::Good, tr("Report saved"), file);
        });
    }

    Context& context_;
    Banner* banner_;
    QPushButton *self_test_, *benchmark_, *stop_, *export_;
    QProgressBar* bar_;
    QTableWidget* results_;
    QPlainTextEdit* output_;
    QLabel* renderer_;
    QPointer<QProcess> process_;
    bool stopped_ = false;
};
} // namespace

QWidget* make_diagnostics_page(Context& context) { return new DiagnosticsView(context); }
} // namespace pc2::launcher
