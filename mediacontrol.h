#ifndef MEDIACONTROL_H
#define MEDIACONTROL_H

#include <lxqt/ilxqtpanelplugin.h>

#include <QWidget>
#include <QToolButton>
#include <QLabel>
#include <QSlider>
#include <QHBoxLayout>
#include <QMenu>
#include <QAction>
#include <QTimer>
#include <QToolTip>
#include <QEnterEvent>
#include <QDBusInterface>
#include <QVariantMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>

#include <QtPlugin>

class MediaControl : public QObject, public ILXQtPanelPlugin
{
    Q_OBJECT

public:
    MediaControl(const ILXQtPanelPluginStartupInfo &startupInfo);
    ~MediaControl() override;

    QWidget *widget() override { return &m_container; }
    QString themeId() const override { return QStringLiteral("MediaControl"); }
    Flags flags() const override { return NoFlags; }

    bool eventFilter(QObject *watched, QEvent *event) override;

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
    void onAlbumArtReply(QNetworkReply *reply);

private:
    QString currentService();
    QString playbackStatus(const QString &service);
    QVariantMap metadata(const QString &service);
    QString loopStatus(const QString &service);
    bool shuffleState(const QString &service);
    qint64 positionUs(const QString &service);
    void callMethod(const QString &service, const QString &method);
    void callSetProperty(const QString &service, const QString &prop, const QVariant &value);
    void fetchAlbumArt(const QString &url);
    QString formatTime(qint64 us);

    QWidget m_container;
    QHBoxLayout m_layout;
    QToolButton m_repeatButton;
    QToolButton m_prevButton;
    QToolButton m_playPauseButton;
    QToolButton m_nextButton;
    QLabel m_albumArtLabel;

    QMenu m_menu;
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

    QTimer m_timer;
    QString m_playerService;
    QString m_loopStatusValue;
    bool m_shuffleValue = false;
    qint64 m_position = 0;
    qint64 m_length = 0;
    QString m_trackId;
    QString m_artUrl;
    QNetworkAccessManager m_nam;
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
