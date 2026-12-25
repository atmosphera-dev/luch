#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSharedPointer>
#include <QVariantList>
#include <QVariantMap>

#include "pluginapi/luchaugmenter.h"

namespace Luch {

class OfflineWorker;
class InetWorker;
class WorkerRunner;

// Discovers, loads and runs target-augmenter plugins (.so + sidecar
// manifest). Discovery order (first id wins — userland always wins):
//   $LUCH_PLUGINS_DIR → ~/.local/share/luch/plugins → installed dir.
// Per-plugin user config: the plugins map of settings.json, see
// setPluginConfigs(); no entry = enabled if offline, disabled if online.
//
// Execution model — sequential chain over the system-owned phase
// ladder Unwrap → Clean → Detect. Each stage receives chain state
// {kind, url (working), raw, original} and runs to fixpoint: its own
// output is fed back until the slice noops or maxHops is reached.
// Every iteration is recorded as a trace entry
// {plugin, iteration, data}; the pipeline returns the full payload
// {"original": targetMap, "url": <effective>, "detected": […],
//  "trace": […]}. Stage order: phase ladder; within Unwrap
// inet:false before inet:true; within Clean/Detect: id order.
//
// Workers: inet:false stages run on the offline worker (seccomp
// network sandbox, sequential blocking dispatch — µs-fast stages make
// serialization free); inet:true stages run queued on the inet worker
// (event loop) — a slow plugin never blocks the caller, and the chain
// continues when its slice lands. A chain that reaches an inet stage
// returns its partial payload; every later step sends a complete new
// one by payloadUpdated, addressed to the owning queue entry.
// Late results for discarded targets are dropped.
class AugmentationPipeline : public QObject
{
    Q_OBJECT

public:
    explicit AugmentationPipeline(QObject *parent = nullptr);
    ~AugmentationPipeline() override;

    void discoverAndLoad(); // once, at startup; starts the workers
    // Full payload: {"original": targetMap, "url": <effective URL>,
    // "detected": [{plugin, verdict, source}, …],
    // "trace": [{plugin, iteration, data}, …]}
    QVariantMap run(const QVariantMap &targetMap, quint64 identity = 0);
    QString processingStage(quint64 identity) const;
    void discardTarget(quint64 identity);
    // [{id, title, description, phase, inet, enabled, loaded}]
    QVariantList roster() const;

    // Cap for per-stage fixpoint iteration (Matryoshka). Uniform for
    // every plugin; configurable later via settings.
    int maxHops() const { return m_maxHops; }
    void setMaxHops(int hops) { m_maxHops = qMax(1, hops); }

    // Plugin configuration source — the unified settings.json plugins
    // map ({"<id>": {"enabled": …, "inet": …, …}}), set before
    // discoverAndLoad(). Set again later, it can only restrict: a loaded
    // plugin that is no longer allowed is skipped, nothing more is loaded.
    // The superseded per-plugin config files are migrated into it by the
    // settings layer.
    void setPluginConfigs(const QVariantMap &configs)
    {
        m_pluginConfigs = configs;
    }

Q_SIGNALS:
    // The chain owns trace and verdict semantics, including async hops.
    void payloadUpdated(quint64 identity, const QVariantMap &payload,
                        const QString &processing);

private:
    enum class Phase { Unwrap = 0, Clean = 1, Detect = 2 };

    // Per-target chain execution state; shared pointers keep it alive
    // across async inet hops.
    struct ChainState {
        quint64 identity = 0;
        QVariantMap targetMap;
        QString original;
        QString working;
        QVariantList trace;
        QVariantList detected;
        int stage = 0;  // index into m_plugins
        int hop = 1;    // fixpoint iteration within the current stage
        quint64 token = 0; // active inet dispatch (0 = none)
    };

    struct Manifest {
        QString id;
        QString title;
        QString description;
        Phase phase = Phase::Clean;
        bool inet = false;
        QString pluginPath; // <id>.so
    };

    struct LoadedPlugin {
        QString id;
        Phase phase = Phase::Clean;
        bool declaredInet = false;
        bool effectiveInet = false; // user veto may downgrade to offline
        LuchTargetAugmenter *plugin = nullptr;
    };

    QStringList pluginDirs() const;
    // Reads + validates a sidecar manifest ({id,title,description,
    // phase,inet} where id must equal the file's base name and phase
    // must be in the closed set).
    static bool readManifest(const QString &manifestPath,
                             Manifest &manifest);
    static bool phaseFromString(const QString &name, Phase &phase);
    static QString phaseToString(Phase phase);

    bool stillAllowed(const LoadedPlugin &p) const;
    void runChain(const QSharedPointer<ChainState> &state);
    void runOfflineHop(const QSharedPointer<ChainState> &state,
                       const LoadedPlugin &p);
    void dispatchInetHop(const QSharedPointer<ChainState> &state,
                         const LoadedPlugin &p);
    void onInetDone(quint64 token, const QVariantMap &slice);
    QVariantMap chainStateMap(const QSharedPointer<ChainState> &state)
        const;
    static QVariantMap priorSlicesFrom(const QVariantList &trace);
    // Records one iteration: sanitizes the reserved "url" key, appends
    // the trace entry, harvests Detect verdicts. Returns the sanitized
    // slice data.
    QVariantMap recordSlice(const QSharedPointer<ChainState> &state,
                            const LoadedPlugin &p,
                            const QVariantMap &slice);
    void advanceChain(const QSharedPointer<ChainState> &state,
                      const QString &outUrl);
    QVariantMap payloadOf(const QSharedPointer<ChainState> &state) const;

    int m_maxHops = 10;

    OfflineWorker *m_offlineWorker = nullptr;
    InetWorker *m_inetWorker = nullptr;
    QPointer<QObject> m_offlineRunner;
    QPointer<QObject> m_inetRunner;
    QHash<quint64, QSharedPointer<ChainState>> m_activeChains;
    quint64 m_nextToken = 1;

    QList<LoadedPlugin> m_plugins;
    QVariantMap m_pluginConfigs;
    QVariantList m_roster;
    bool m_discovered = false;
};

} // namespace Luch
