// blur-sync integration probe — drives the PRODUCTION BackgroundEffect
// against a real layer-shell surface and asserts scheduling/order:
// every staged region revision must be submitted inside a
// synchronization that started after the staging call, and followed by
// a Qt-owned frame (swap => buffer commit), then confirmed in a newer
// sync after the surface callback. It does not judge visible blur.
//
//   blur-sync-probe --scenario startup|idle|resize|recreate
//
// Exit: 0 = all checks passed; 1 = a check failed or hit its bounded
// timeout. The decisive scenario is `idle`: after rendering settles,
// only the requested region changes (A→B). The old client submits B
// immediately from the GUI setter but schedules no frame, so no new
// sync/commit follows and the check times out (nonzero). The patched
// client stages + schedules, submits inside afterSynchronizing, and the
// carrying frame swaps right after.
//
// Observation channel: the production component's opt-in luch.blur
// diagnostics (force-enabled here so the probe is self-contained), plus
// the probe's own sync/frame counters on the same window. WAYLAND_DEBUG
// and QSG_INFO are supplied by the runner, not the probe.

#include <LayerShellQt/Shell>
#include <LayerShellQt/Window>

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSurfaceFormat>
#include <QThread>
#include <QTimer>
#include <QVariantMap>

#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>

#include "backgroundeffect.h"

namespace {

Q_LOGGING_CATEGORY(lcProbe, "luch.blur.probe")

// Latest values parsed out of the production luch.blur diagnostics.
// Counters only move forward, so cross-thread reads never tear.
struct BlurTrace
{
    std::atomic<quint64> stageRev { 0 };
    std::atomic<quint64> submitRev { 0 };
    // The production frame/sync counters as they were when the last
    // submit was marshalled. submitSyncSeq numbers the same signal the
    // probe counts, so the two numberings are directly comparable.
    std::atomic<quint64> submitSyncSeq { 0 };
    std::atomic<quint64> submitFrameSwappedSeq { 0 };
    std::atomic<quint64> appliedRev { 0 };
    std::atomic<quint64> confirmRev { 0 };
    std::atomic<quint64> confirmSyncSeq { 0 };
    std::atomic<quint64> confirmFrameSwappedSeq { 0 };
    std::atomic<quint64> confirmCount { 0 };
};

BlurTrace g_trace;

void probeMessageHandler(QtMsgType, const QMessageLogContext &context,
                         const QString &msg)
{
    if (qstrcmp(context.category, "luch.blur") == 0) {
        static const QRegularExpression stageRe(
            QStringLiteral("^stage rev (\\d+)"));
        static const QRegularExpression submitRe(
            QStringLiteral("^submit rev (\\d+) surface \\S+ rects \\d+ "
                           "frameSwappedSeq (\\d+) syncSeq (\\d+)"));
        static const QRegularExpression appliedRe(
            QStringLiteral("^frame done rev (\\d+)"));
        static const QRegularExpression confirmRe(
            QStringLiteral("^confirm rev (\\d+) surface \\S+ rects \\d+ "
                           "frameSwappedSeq (\\d+) syncSeq (\\d+)"));
        const auto stage = stageRe.match(msg);
        if (stage.hasMatch())
            g_trace.stageRev.store(stage.captured(1).toULongLong());
        const auto submit = submitRe.match(msg);
        if (submit.hasMatch()) {
            g_trace.appliedRev.store(0);
            g_trace.submitRev.store(submit.captured(1).toULongLong());
            g_trace.submitFrameSwappedSeq.store(
                submit.captured(2).toULongLong());
            g_trace.submitSyncSeq.store(submit.captured(3).toULongLong());
        }
        const auto applied = appliedRe.match(msg);
        if (applied.hasMatch())
            g_trace.appliedRev.store(applied.captured(1).toULongLong());
        const auto confirm = confirmRe.match(msg);
        if (confirm.hasMatch()) {
            const auto rev = confirm.captured(1).toULongLong();
            g_trace.confirmRev.store(g_trace.appliedRev.load() == rev ? rev : 0);
            g_trace.confirmFrameSwappedSeq.store(confirm.captured(2).toULongLong());
            g_trace.confirmSyncSeq.store(confirm.captured(3).toULongLong());
            g_trace.confirmCount.fetch_add(1);
        }
    }
    // Make transcript evidence independent of Qt's system log sink.
    std::fprintf(stderr, "%s: %s\n", context.category, qPrintable(msg));
}

QVariantMap rect(int x, int y, int w, int h)
{
    return {
        { QStringLiteral("x"), x },
        { QStringLiteral("y"), y },
        { QStringLiteral("width"), w },
        { QStringLiteral("height"), h },
    };
}

// Two disjoint valid rectangles inside the 400x300 fixture window.
QVariantList rectA() { return { rect(10, 10, 180, 130) }; }   // top-left
QVariantList rectB() { return { rect(210, 160, 180, 130) }; } // bottom-right
// Region matching the 480x360 resized window (resize scenario).
QVariantList rectB2() { return { rect(20, 20, 440, 320) }; }

class ProbeController : public QObject
{
public:
    ProbeController(QQuickWindow *window, BackgroundEffect *effect,
                    const QString &scenario)
        : m_window(window)
        , m_effect(effect)
        , m_scenario(scenario)
    {
        // Probe-side counters on the same signals the production
        // diagnostics count; connected before show(), so both count
        // every emission and the numberings match.
        connect(m_window, &QQuickWindow::afterSynchronizing, this,
                [this] {
                    if (m_syncs.fetch_add(1) == 0)
                        qCInfo(lcProbe) << "probe: first sync on"
                                        << (QThread::currentThread() == qApp->thread()
                                            ? "GUI thread" : "render thread");
                }, Qt::DirectConnection);
        connect(m_window, &QQuickWindow::frameSwapped, this, [this] {
            m_frames.fetch_add(1);
            m_sinceFrame.restart();
        });
        connect(m_window, &QWindow::widthChanged, this, [this] {
            qCInfo(lcProbe) << "probe: window size"
                            << m_window->width() << m_window->height()
                            << "dpr" << m_window->devicePixelRatio();
        });
        m_sinceFrame.start();

        // Global watchdog — no scenario may hang the run.
        QTimer::singleShot(60000, this, [this] {
            fail(QStringLiteral("global watchdog (60s)"));
        });
    }

    void start()
    {
        // Region A is staged before the window is shown: the startup
        // condition the production picker hits (setter runs before the
        // surface exists).
        m_effect->setBlurRects(rectA());
        qCInfo(lcProbe) << "probe: staged A pre-show";
        m_window->show();
        runStartupPhase();
    }

private:
    // Poll `met` every 25ms; on success continue with `next()`, on
    // timeout fail the run. `midway` fires once at half the timeout —
    // used only for the plan-sanctioned, explicitly logged seed
    // repaint that may establish A on the baseline.
    void await(const QString &label, std::function<bool()> met, int timeoutMs,
               std::function<void()> next,
               std::function<void()> midway = {})
    {
        auto *poll = new QTimer(this);
        auto deadline = std::make_shared<QElapsedTimer>();
        deadline->start();
        auto midwayFired = std::make_shared<bool>(false);
        connect(poll, &QTimer::timeout, this,
                [this, label, met, timeoutMs, next, midway, poll, deadline,
                 midwayFired]() mutable {
                    if (met()) {
                        poll->stop();
                        poll->deleteLater();
                        qCInfo(lcProbe) << "probe: step ok:" << label;
                        next();
                        return;
                    }
                    if (midway && !*midwayFired
                        && deadline->elapsed() > timeoutMs / 2) {
                        *midwayFired = true;
                        midway();
                        return;
                    }
                    if (deadline->elapsed() > timeoutMs) {
                        poll->stop();
                        poll->deleteLater();
                        fail(label);
                    }
                });
        poll->start(25);
    }

    // Rendering is idle when at least one frame has been swapped and no
    // new frame arrived for `quietMs`.
    void awaitIdle(const QString &label, std::function<void()> next)
    {
        await(label,
              [this] {
                  return m_frames.load() > 0 && m_sinceFrame.elapsed() > 600;
              },
              10000, next);
    }

    // The strict scheduling assertion shared by all scenarios: the
    // staged revision must be submitted inside a synchronization that
    // started AFTER the staging call (submitSyncSeq > sync0), and a
    // Qt-owned frame must follow the staging (its swap is the commit
    // that applies the double-buffered region).
    bool submittedInNewSyncAndCommitted(quint64 rev, quint64 sync0,
                                        quint64 frames0) const
    {
        return g_trace.submitRev.load() >= rev
            && g_trace.submitSyncSeq.load() > sync0
            && m_frames.load() > frames0;
    }

    bool confirmedAndCommitted(quint64 rev, quint64 sync0, quint64 frames0,
                               quint64 expectedConfirmCount) const
    {
        return submittedInNewSyncAndCommitted(rev, sync0, frames0)
            && g_trace.confirmRev.load() == rev
            && g_trace.confirmSyncSeq.load() > g_trace.submitSyncSeq.load()
            && m_frames.load() > g_trace.confirmFrameSwappedSeq.load()
            && g_trace.confirmCount.load() == expectedConfirmCount;
    }

    void runStartupPhase()
    {
        await(QStringLiteral("startup: A submitted, confirmed and committed"),
              [this] { return confirmedAndCommitted(1, 0, 0, 1); },
              15000,
              [this] {
                  if (m_scenario == QStringLiteral("startup")) {
                      pass();
                      return;
                  }
                   if (m_scenario == QStringLiteral("idle"))
                       runIdlePhase();
                   else if (m_scenario == QStringLiteral("recreate"))
                       runRecreatePhase();
                  else
                      runResizePhase();
              },
              // Plan §3.4: an explicitly logged seed repaint may
              // establish A on the baseline if startup frames stop
              // before readiness. It never applies to the B transition.
              [this] {
                  if (g_trace.submitRev.load() < 1 && m_frames.load() > 0) {
                      qCInfo(lcProbe) << "probe: seed repaint for A"
                                         " (allowed for baseline startup)";
                      m_window->update();
                  }
              });
    }

    void runIdlePhase()
    {
        awaitIdle(QStringLiteral("idle: startup rendering settled"), [this] {
            const quint64 sync0 = m_syncs.load();
            const quint64 frames0 = m_frames.load();
            qCInfo(lcProbe) << "probe: staging B at sync" << sync0 << "frame"
                            << frames0 << "(no fixture update)";
            // The only producer of the B transition. Deliberately no
            // window->update() here — the component under test must
            // schedule its own frame.
            m_effect->setBlurRects(rectB());
            await(QStringLiteral("idle: B submitted in a NEW sync and committed"),
                  [this, sync0, frames0] {
                      return confirmedAndCommitted(2, sync0, frames0, 2);
                  },
                  5000, [this] { pass(); });
        });
    }

    void runResizePhase()
    {
        awaitIdle(QStringLiteral("resize: startup rendering settled"), [this] {
            m_window->resize(480, 360);
            qCInfo(lcProbe) << "probe: requested resize to 480x360";
            const quint64 framesAtResize = m_frames.load();
            // Let the resize paint and go idle BEFORE staging the new
            // region, so no resize-induced sync can mask the ordering
            // assertion (this keeps the check deterministic).
            await(QStringLiteral("resize: new size painted and idle"),
                  [this, framesAtResize] {
                      return m_window->width() == 480
                          && m_window->height() == 360
                          && m_frames.load() > framesAtResize
                          && m_sinceFrame.elapsed() > 600;
                  },
                  10000,
                  [this] {
                      const quint64 sync0 = m_syncs.load();
                      const quint64 frames0 = m_frames.load();
                      qCInfo(lcProbe)
                          << "probe: staging resized region at sync" << sync0
                          << "frame" << frames0 << "(no fixture update)";
                      m_effect->setBlurRects(rectB2());
                      await(QStringLiteral("resize: new region submitted in a "
                                           "NEW sync and committed"),
                            [this, sync0, frames0] {
                                 return confirmedAndCommitted(2, sync0, frames0, 2);
                            },
                            5000, [this] { pass(); });
                  });
        });
    }

    void runRecreatePhase()
    {
        awaitIdle(QStringLiteral("recreate: startup rendering settled"), [this] {
            const auto sync0 = m_syncs.load();
            const auto frames0 = m_frames.load();
            qCInfo(lcProbe) << "probe: recreating without staging a new region";
            m_window->hide();
            // Hide/show alone can retain the same wl_surface on Qt Wayland.
            m_window->destroy();
            m_window->show();
            await(QStringLiteral("recreate: original region replayed and confirmed"),
                  [this, sync0, frames0] {
                      return g_trace.stageRev.load() == 1
                          && confirmedAndCommitted(1, sync0, frames0, 2);
                  },
                  5000, [this] { pass(); });
        });
    }

    void pass()
    {
        qCInfo(lcProbe) << "probe: PASS scenario" << m_scenario;
        QCoreApplication::exit(0);
    }

    void fail(const QString &why)
    {
        qCritical(lcProbe) << "probe: FAIL scenario" << m_scenario << "-" << why;
        QCoreApplication::exit(1);
    }

    QQuickWindow *m_window;
    BackgroundEffect *m_effect;
    QString m_scenario;
    std::atomic<quint64> m_syncs { 0 };
    std::atomic<quint64> m_frames { 0 };
    QElapsedTimer m_sinceFrame; // GUI thread only (frameSwapped is queued here)
};

} // namespace

int main(int argc, char *argv[])
{
    // Same shell integration as the production picker: must precede
    // QGuiApplication construction.
#if defined(__GNUC__)
#    pragma GCC diagnostic push
#    pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
    LayerShellQt::Shell::useLayerShell();
#if defined(__GNUC__)
#    pragma GCC diagnostic pop
#endif

    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("luch-blur-sync-probe"));

    // Translucent surface (alpha in the default format) so the
    // compositor actually has backdrop to blur; MSAA mirrors the picker.
    {
        QSurfaceFormat format;
        format.setAlphaBufferSize(8);
        format.setSamples(4);
        QSurfaceFormat::setDefaultFormat(format);
    }

    // The probe observes the production diagnostics — enable them
    // unconditionally so the fixture is self-contained.
    QLoggingCategory::setFilterRules(QStringLiteral("luch.blur.debug=true"));
    qInstallMessageHandler(probeMessageHandler);

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("blur-sync scheduling probe (startup|idle|resize|recreate)"));
    parser.addHelpOption();
    const QCommandLineOption scenarioOption(
        QStringLiteral("scenario"),
        QStringLiteral("Which transition: startup, idle, resize, recreate."),
        QStringLiteral("name"), QStringLiteral("idle"));
    parser.addOption(scenarioOption);
    parser.process(app);

    const QString scenario = parser.value(scenarioOption);
    if (scenario != QStringLiteral("startup")
        && scenario != QStringLiteral("idle")
        && scenario != QStringLiteral("resize")
        && scenario != QStringLiteral("recreate")) {
        qCritical() << "unknown scenario:" << scenario;
        return 2;
    }

    QQuickWindow window;
    window.setTitle(QStringLiteral("luch blur-sync probe"));
    window.resize(400, 300);
    window.setColor(QColor(24, 28, 36, 200)); // translucent over backdrop

    // Same layer-shell role as the picker: overlay, no anchors, same
    // namespace class — so compositor layer rules treat it identically.
    auto *layer = LayerShellQt::Window::get(&window);
    layer->setLayer(LayerShellQt::Window::LayerOverlay);
    layer->setAnchors({});
    layer->setKeyboardInteractivity(
        LayerShellQt::Window::KeyboardInteractivityExclusive);
    layer->setScope(QStringLiteral("luch-picker"));

    BackgroundEffect effect;
    effect.setWindow(&window);

    // Declared last: destroyed first, before the window whose signals
    // it observes.
    ProbeController controller(&window, &effect, scenario);
    controller.start();

    return app.exec();
}
