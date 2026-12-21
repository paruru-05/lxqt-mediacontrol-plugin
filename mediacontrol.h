// SPDX-License-Identifier: LGPL-2.1-or-later

#ifndef MEDIACONTROL_H
#define MEDIACONTROL_H

#include <lxqt/ilxqtpanelplugin.h>

#include <QAction>
#include <QHash>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPixmap>
#include <QPointer>
#include <QSlider>
#include <QStringList>
#include <QTimer>
#include <QToolButton>
#include <QVariantMap>
#include <QWidget>

#include <QtPlugin>

// Watches PropertiesChanged / Seeked of a single MPRIS player and re-emits
// them with the service name attached (QDBusConnection::connect() cannot
// tell us the sender's well-known name on its own).
class MprisWatcher : public QObject
{
    Q_OBJECT

public:
    explicit MprisWatcher(const QString &service, QObject *parent = nullptr);
    ~MprisWatcher() override;

    QString service() const { return m_service; }

signals:
    void propertiesChanged(const QString &service, const QVariantMap &changed, const QStringList &invalidated);
    void seeked(const QString &service, qint64 positionUs);

private slots:
    void handlePropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);
    void handleSeeked(qlonglong positionUs);

private:
    QString m_service;
};

class MediaControl : public QObject, public ILXQtPanelPlugin
{
    Q_OBJECT

public:
    MediaControl(const ILXQtPanelPluginStartupInfo &startupInfo);
    ~MediaControl() override = default;

    QWidget *widget() override { return &m_container; }
    QString themeId() const override { return QStringLiteral("MediaControl"); }
    Flags flags() const override { return NoFlags; }

private slots:
    void doRepeatCycle();
    void doPrevious();
    void doPlayPause();
    void doNext();
    void doStop();
    void doShuffleToggle();
    void updateState();
    void showContextMenu();
    void showSeekBar();
    void onSeekReleased();
    void onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);

private:
    struct PlayerInfo {
        QString status;       // Playing / Paused / Stopped
        QVariantMap metadata;
        QString loopStatus;   // None / Playlist / Track
        bool shuffle = false;
        QString identity;
    };

    // service discovery
    void scanBusServices();
    void addPlayer(const QString &service);
    void removePlayer(const QString &service);

    // asynchronous D-Bus requests (never block the GUI thread)
    void requestState(const QString &service);
    void requestIdentity(const QString &service);
    void requestPosition();
    void callMethod(const QString &service, const QString &method);
    void callSetProperty(const QString &service, const QString &prop, const QVariant &value);
    void callSeekSet(const QString &service, const QString &trackId, qint64 positionUs);
    void scheduleFallbackRefresh();

    // state handling
    void applyPlayerState(const QString &service, const QVariantMap &props);
    void onPropertiesChanged(const QString &service, const QVariantMap &changed, const QStringList &invalidated);
    void onSeekedSignal(const QString &service, qint64 positionUs);
    void selectAutoPlayer();

    // UI helpers
    void fetchAlbumArt(const QString &url);
    void onAlbumArtReply(QNetworkReply *reply);
    void setAlbumArt(const QPixmap &pixmap);
    void updateSeekUi();
    QString displayName(const QString &service) const;

    static QVariantMap demarshalMap(const QVariant &value);
    static QStringList demarshalStringList(const QVariant &value);
    static QString variantPath(const QVariant &value);
    static QString formatTime(qint64 us);
    static QIcon fadedIcon(const QIcon &icon, qreal opacity);

    QWidget m_container;
    QHBoxLayout m_layout;
    QToolButton m_repeatButton;
    QToolButton m_prevButton;
    QToolButton m_playPauseButton;
    QToolButton m_nextButton;
    QLabel m_albumArtLabel;

    QMenu m_menu;
    QMenu *m_playerMenu = nullptr;
    QAction *m_playPauseAction = nullptr;
    QAction *m_stopAction = nullptr;
    QAction *m_nextAction = nullptr;
    QAction *m_prevAction = nullptr;
    QAction *m_shuffleAction = nullptr;

    QWidget *m_seekPopup = nullptr;
    QSlider *m_seekSlider = nullptr;
    QLabel *m_elapsedLabel = nullptr;
    QLabel *m_totalLabel = nullptr;
    bool m_seeking = false;

    QTimer m_positionTimer;  // runs only while the seek popup is visible
    QTimer m_syncTimer;      // low-frequency safety net for quirky players

    QHash<QString, PlayerInfo> m_players;
    QHash<QString, MprisWatcher *> m_watchers;
    QString m_playerService;
    bool m_userPinned = false;
    bool m_fallbackPending = false;

    qint64 m_position = 0;
    qint64 m_length = 0;
    QString m_trackId;
    QString m_artUrl;

    QNetworkAccessManager m_nam;
    QPointer<QNetworkReply> m_artReply;
};

class MediaControlLibrary : public QObject, public ILXQtPanelPluginLibrary
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "lxqt.org/Panel/PluginInterface/3.0")
    Q_INTERFACES(ILXQtPanelPluginLibrary)

public:
    ILXQtPanelPlugin *instance(const ILXQtPanelPluginStartupInfo &startupInfo) const override
    {
        return new MediaControl(startupInfo);
    }
};

#endif // MEDIACONTROL_H
