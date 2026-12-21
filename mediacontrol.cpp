// SPDX-License-Identifier: LGPL-2.1-or-later

#include "mediacontrol.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QLocale>
#include <QNetworkDiskCache>
#include <QNetworkRequest>
#include <QPainter>
#include <QStandardPaths>
#include <QTranslator>
#include <QUrl>

namespace {

const QString kRootIface = QStringLiteral("org.mpris.MediaPlayer2");
const QString kPlayerIface = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString kPropsIface = QStringLiteral("org.freedesktop.DBus.Properties");
const QString kMprisPath = QStringLiteral("/org/mpris/MediaPlayer2");
const QString kMprisPrefix = QStringLiteral("org.mpris.MediaPlayer2.");

constexpr qint64 kMaxArtBytes = 8 * 1024 * 1024;

void installTranslations()
{
    static bool installed = false;
    if (installed)
        return;
    installed = true;
    auto *translator = new QTranslator(QCoreApplication::instance());
    if (translator->load(QLocale(), QStringLiteral("mediacontrol"), QStringLiteral("_"), QStringLiteral(":/i18n")))
        QCoreApplication::installTranslator(translator);
    else
        delete translator;
}

} // namespace

// ---------------------------------------------------------------- MprisWatcher

MprisWatcher::MprisWatcher(const QString &service, QObject *parent)
    : QObject(parent)
    , m_service(service)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(m_service, kMprisPath, kPropsIface,
                QStringLiteral("PropertiesChanged"),
                this, SLOT(handlePropertiesChanged(QString,QVariantMap,QStringList)));
    bus.connect(m_service, kMprisPath, kPlayerIface,
                QStringLiteral("Seeked"),
                this, SLOT(handleSeeked(qlonglong)));
}

MprisWatcher::~MprisWatcher()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.disconnect(m_service, kMprisPath, kPropsIface,
                   QStringLiteral("PropertiesChanged"),
                   this, SLOT(handlePropertiesChanged(QString,QVariantMap,QStringList)));
    bus.disconnect(m_service, kMprisPath, kPlayerIface,
                   QStringLiteral("Seeked"),
                   this, SLOT(handleSeeked(qlonglong)));
}

void MprisWatcher::handlePropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated)
{
    if (interface == kPlayerIface)
        emit propertiesChanged(m_service, changed, invalidated);
}

void MprisWatcher::handleSeeked(qlonglong positionUs)
{
    emit seeked(m_service, positionUs);
}

// ---------------------------------------------------------------- MediaControl

MediaControl::MediaControl(const ILXQtPanelPluginStartupInfo &startupInfo)
    : QObject(),
      ILXQtPanelPlugin(startupInfo),
      m_container(),
      m_layout(&m_container),
      m_repeatButton(&m_container),
      m_prevButton(&m_container),
      m_playPauseButton(&m_container),
      m_nextButton(&m_container),
      m_albumArtLabel(&m_container),
      m_menu(&m_container)
{
    installTranslations();

    m_layout.setContentsMargins(0, 0, 0, 0);
    m_layout.setSpacing(2);

    m_repeatButton.setAutoRaise(true);
    m_repeatButton.setIcon(QIcon::fromTheme(QStringLiteral("media-playlist-repeat")));
    m_repeatButton.setToolTip(tr("Repeat"));

    m_prevButton.setAutoRaise(true);
    m_prevButton.setIcon(QIcon::fromTheme(QStringLiteral("media-skip-backward")));
    m_prevButton.setToolTip(tr("Previous"));

    m_playPauseButton.setAutoRaise(true);
    m_playPauseButton.setIcon(QIcon::fromTheme(QStringLiteral("media-playback-start")));
    m_playPauseButton.setToolTip(tr("Play/Pause"));

    m_nextButton.setAutoRaise(true);
    m_nextButton.setIcon(QIcon::fromTheme(QStringLiteral("media-skip-forward")));
    m_nextButton.setToolTip(tr("Next"));

    m_albumArtLabel.setFixedSize(24, 24);
    m_albumArtLabel.setToolTip(tr("Album art"));

    m_layout.addWidget(&m_repeatButton);
    m_layout.addWidget(&m_prevButton);
    m_layout.addWidget(&m_playPauseButton);
    m_layout.addWidget(&m_nextButton);
    m_layout.addWidget(&m_albumArtLabel);

    m_prevAction = m_menu.addAction(QIcon::fromTheme(QStringLiteral("media-skip-backward")), tr("Previous"));
    m_playPauseAction = m_menu.addAction(QIcon::fromTheme(QStringLiteral("media-playback-start")), tr("Play/Pause"));
    m_nextAction = m_menu.addAction(QIcon::fromTheme(QStringLiteral("media-skip-forward")), tr("Next"));
    m_stopAction = m_menu.addAction(QIcon::fromTheme(QStringLiteral("media-playback-stop")), tr("Stop"));
    m_shuffleAction = m_menu.addAction(QIcon::fromTheme(QStringLiteral("media-playlist-shuffle")), tr("Shuffle"));
    m_shuffleAction->setCheckable(true);
    m_menu.addSeparator();
    m_playerMenu = m_menu.addMenu(tr("Player"));

    connect(&m_repeatButton, &QToolButton::clicked, this, &MediaControl::doRepeatCycle);
    connect(&m_prevButton, &QToolButton::clicked, this, &MediaControl::doPrevious);
    connect(&m_playPauseButton, &QToolButton::clicked, this, &MediaControl::doPlayPause);
    connect(&m_nextButton, &QToolButton::clicked, this, &MediaControl::doNext);

    connect(m_prevAction, &QAction::triggered, this, &MediaControl::doPrevious);
    connect(m_playPauseAction, &QAction::triggered, this, &MediaControl::doPlayPause);
    connect(m_nextAction, &QAction::triggered, this, &MediaControl::doNext);
    connect(m_stopAction, &QAction::triggered, this, &MediaControl::doStop);
    connect(m_shuffleAction, &QAction::triggered, this, &MediaControl::doShuffleToggle);

    for (QToolButton *btn : {&m_repeatButton, &m_prevButton, &m_nextButton}) {
        btn->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(btn, &QWidget::customContextMenuRequested, this, &MediaControl::showContextMenu);
    }
    m_playPauseButton.setContextMenuPolicy(Qt::CustomContextMenu);
    connect(&m_playPauseButton, &QWidget::customContextMenuRequested, this, &MediaControl::showSeekBar);

    // Seek popup (owned by the container widget; destroyed with it)
    m_seekPopup = new QWidget(&m_container, Qt::Popup);
    m_seekPopup->setFixedWidth(260);
    QHBoxLayout *seekLayout = new QHBoxLayout(m_seekPopup);
    seekLayout->setContentsMargins(6, 4, 6, 4);
    m_elapsedLabel = new QLabel(QStringLiteral("0:00"), m_seekPopup);
    m_seekSlider = new QSlider(Qt::Horizontal, m_seekPopup);
    m_seekSlider->setRange(0, 1000);
    m_totalLabel = new QLabel(QStringLiteral("0:00"), m_seekPopup);
    seekLayout->addWidget(m_elapsedLabel);
    seekLayout->addWidget(m_seekSlider);
    seekLayout->addWidget(m_totalLabel);
    connect(m_seekSlider, &QSlider::sliderPressed, this, [this]() { m_seeking = true; });
    connect(m_seekSlider, &QSlider::sliderMoved, this, [this](int v) {
        if (m_length > 0)
            m_elapsedLabel->setText(formatTime(static_cast<qint64>(v) * m_length / 1000));
    });
    connect(m_seekSlider, &QSlider::sliderReleased, this, &MediaControl::onSeekReleased);

    // Album art downloads with a small on-disk cache
    auto *diskCache = new QNetworkDiskCache(&m_nam);
    diskCache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                                 + QStringLiteral("/lxqt-mediacontrol"));
    m_nam.setCache(diskCache);
    connect(&m_nam, &QNetworkAccessManager::finished, this, &MediaControl::onAlbumArtReply);

    // Position polling only while the seek popup is visible
    m_positionTimer.setInterval(1000);
    connect(&m_positionTimer, &QTimer::timeout, this, [this]() {
        if (!m_seekPopup->isVisible()) {
            m_positionTimer.stop();
            return;
        }
        requestPosition();
    });

    // Safety net for players that do not emit PropertiesChanged properly
    m_syncTimer.setInterval(10000);
    connect(&m_syncTimer, &QTimer::timeout, this, [this]() { requestState(m_playerService); });
    m_syncTimer.start();

    // React to players appearing / disappearing
    QDBusConnection::sessionBus().connect(
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("NameOwnerChanged"),
        this, SLOT(onNameOwnerChanged(QString,QString,QString)));

    scanBusServices();
    updateState();
}

// ------------------------------------------------------------ service discovery

void MediaControl::scanBusServices()
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("ListNames"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QStringList> reply = *w;
        if (reply.isError())
            return;
        const QStringList names = reply.value();
        for (const QString &name : names) {
            if (name.startsWith(kMprisPrefix))
                addPlayer(name);
        }
    });
}

void MediaControl::onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner)
{
    Q_UNUSED(oldOwner);
    if (!name.startsWith(kMprisPrefix))
        return;
    if (newOwner.isEmpty())
        removePlayer(name);
    else
        addPlayer(name);
}

void MediaControl::addPlayer(const QString &service)
{
    if (m_watchers.contains(service))
        return;

    auto *watcher = new MprisWatcher(service, this);
    m_watchers.insert(service, watcher);
    connect(watcher, &MprisWatcher::propertiesChanged, this, &MediaControl::onPropertiesChanged);
    connect(watcher, &MprisWatcher::seeked, this, &MediaControl::onSeekedSignal);

    m_players.insert(service, PlayerInfo());
    requestState(service);
    requestIdentity(service);

    if (m_playerService.isEmpty()) {
        m_playerService = service;
        updateState();
    }
}

void MediaControl::removePlayer(const QString &service)
{
    if (!m_watchers.contains(service))
        return;

    delete m_watchers.take(service);
    m_players.remove(service);

    if (m_playerService == service) {
        m_playerService.clear();
        m_userPinned = false;
        for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
            if (it.value().status == QLatin1String("Playing")) {
                m_playerService = it.key();
                break;
            }
        }
        if (m_playerService.isEmpty() && !m_players.isEmpty())
            m_playerService = m_players.constBegin().key();
    }
    updateState();
}

// --------------------------------------------------- asynchronous D-Bus requests

void MediaControl::requestState(const QString &service)
{
    if (service.isEmpty())
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(service, kMprisPath, kPropsIface, QStringLiteral("GetAll"));
    msg << kPlayerIface;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, service](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QVariantMap> reply = *w;
        if (reply.isError())
            return;
        applyPlayerState(service, reply.value());
    });
}

void MediaControl::requestIdentity(const QString &service)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(service, kMprisPath, kPropsIface, QStringLiteral("GetAll"));
    msg << kRootIface;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, service](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QVariantMap> reply = *w;
        if (reply.isError() || !m_players.contains(service))
            return;
        m_players[service].identity = reply.value().value(QStringLiteral("Identity")).toString();
        updateState();
    });
}

void MediaControl::requestPosition()
{
    const QString service = m_playerService;
    if (service.isEmpty())
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(service, kMprisPath, kPropsIface, QStringLiteral("Get"));
    msg << kPlayerIface << QStringLiteral("Position");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, service](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (service != m_playerService || m_seeking)
            return;
        QDBusPendingReply<QDBusVariant> reply = *w;
        if (reply.isError())
            return;
        m_position = reply.value().variant().toLongLong();
        if (m_seekPopup->isVisible())
            updateSeekUi();
    });
}

void MediaControl::callMethod(const QString &service, const QString &method)
{
    if (service.isEmpty())
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(service, kMprisPath, kPlayerIface, method);
    QDBusConnection::sessionBus().asyncCall(msg);
    scheduleFallbackRefresh();
}

void MediaControl::callSetProperty(const QString &service, const QString &prop, const QVariant &value)
{
    if (service.isEmpty())
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(service, kMprisPath, kPropsIface, QStringLiteral("Set"));
    msg << kPlayerIface << prop << QVariant::fromValue(QDBusVariant(value));
    QDBusConnection::sessionBus().asyncCall(msg);
    scheduleFallbackRefresh();
}

void MediaControl::callSeekSet(const QString &service, const QString &trackId, qint64 positionUs)
{
    if (service.isEmpty())
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(service, kMprisPath, kPlayerIface, QStringLiteral("SetPosition"));
    msg << QVariant::fromValue(QDBusObjectPath(trackId)) << positionUs;
    QDBusConnection::sessionBus().asyncCall(msg);
    scheduleFallbackRefresh();
}

void MediaControl::scheduleFallbackRefresh()
{
    if (m_fallbackPending)
        return;
    m_fallbackPending = true;
    QTimer::singleShot(300, this, [this]() {
        m_fallbackPending = false;
        requestState(m_playerService);
    });
}

// -------------------------------------------------------------- state handling

void MediaControl::applyPlayerState(const QString &service, const QVariantMap &props)
{
    if (!m_players.contains(service))
        return;

    PlayerInfo &info = m_players[service];
    if (props.contains(QStringLiteral("PlaybackStatus")))
        info.status = props.value(QStringLiteral("PlaybackStatus")).toString();
    if (props.contains(QStringLiteral("Metadata")))
        info.metadata = demarshalMap(props.value(QStringLiteral("Metadata")));
    if (props.contains(QStringLiteral("LoopStatus")))
        info.loopStatus = props.value(QStringLiteral("LoopStatus")).toString();
    if (props.contains(QStringLiteral("Shuffle")))
        info.shuffle = props.value(QStringLiteral("Shuffle")).toBool();

    // Focus a playing player when nothing is playing on the current one
    if (!m_userPinned && info.status == QLatin1String("Playing")) {
        const PlayerInfo current = m_players.value(m_playerService);
        if (m_playerService.isEmpty()
            || (service != m_playerService && current.status != QLatin1String("Playing")))
            m_playerService = service;
    } else if (m_playerService.isEmpty()) {
        m_playerService = service;
    }

    updateState();
}

void MediaControl::onPropertiesChanged(const QString &service, const QVariantMap &changed, const QStringList &invalidated)
{
    if (!m_players.contains(service))
        return;

    PlayerInfo &info = m_players[service];
    if (changed.contains(QStringLiteral("PlaybackStatus"))) {
        info.status = changed.value(QStringLiteral("PlaybackStatus")).toString();
        // A player that just started playing takes focus (unless the user pinned one)
        if (!m_userPinned && info.status == QLatin1String("Playing") && service != m_playerService) {
            const PlayerInfo current = m_players.value(m_playerService);
            if (m_playerService.isEmpty() || current.status != QLatin1String("Playing"))
                m_playerService = service;
        }
    }
    if (changed.contains(QStringLiteral("Metadata")))
        info.metadata = demarshalMap(changed.value(QStringLiteral("Metadata")));
    if (changed.contains(QStringLiteral("LoopStatus")))
        info.loopStatus = changed.value(QStringLiteral("LoopStatus")).toString();
    if (changed.contains(QStringLiteral("Shuffle")))
        info.shuffle = changed.value(QStringLiteral("Shuffle")).toBool();

    if (!invalidated.isEmpty())
        requestState(service);

    updateState();
}

void MediaControl::onSeekedSignal(const QString &service, qint64 positionUs)
{
    if (service != m_playerService)
        return;
    m_position = positionUs;
    if (m_seekPopup->isVisible() && !m_seeking)
        updateSeekUi();
}

// ----------------------------------------------------------------- user actions

void MediaControl::doRepeatCycle()
{
    const QString service = m_playerService;
    if (service.isEmpty() || !m_players.contains(service))
        return;
    PlayerInfo &info = m_players[service];
    const QString cur = info.loopStatus.isEmpty() ? QStringLiteral("None") : info.loopStatus;
    QString next = QStringLiteral("None");
    if (cur == QLatin1String("None"))
        next = QStringLiteral("Playlist");
    else if (cur == QLatin1String("Playlist"))
        next = QStringLiteral("Track");
    info.loopStatus = next;
    callSetProperty(service, QStringLiteral("LoopStatus"), next);
    updateState();
}

void MediaControl::doShuffleToggle()
{
    const QString service = m_playerService;
    if (service.isEmpty() || !m_players.contains(service))
        return;
    PlayerInfo &info = m_players[service];
    info.shuffle = !info.shuffle;
    callSetProperty(service, QStringLiteral("Shuffle"), info.shuffle);
    updateState();
}

void MediaControl::doPrevious()
{
    callMethod(m_playerService, QStringLiteral("Previous"));
}

void MediaControl::doPlayPause()
{
    callMethod(m_playerService, QStringLiteral("PlayPause"));
}

void MediaControl::doNext()
{
    callMethod(m_playerService, QStringLiteral("Next"));
}

void MediaControl::doStop()
{
    callMethod(m_playerService, QStringLiteral("Stop"));
}

void MediaControl::onSeekReleased()
{
    m_seeking = false;
    const QString service = m_playerService;
    if (service.isEmpty() || m_length <= 0)
        return;

    const qint64 target = static_cast<qint64>(m_seekSlider->value()) * m_length / 1000;
    if (!m_trackId.isEmpty() && m_trackId != QLatin1String("/")) {
        // Absolute seek (recommended by the MPRIS spec)
        callSeekSet(service, m_trackId, target);
    } else {
        // Fall back to a relative seek when the track id is unknown
        QDBusMessage msg = QDBusMessage::createMethodCall(service, kMprisPath, kPlayerIface, QStringLiteral("Seek"));
        msg << (target - m_position);
        QDBusConnection::sessionBus().asyncCall(msg);
        scheduleFallbackRefresh();
    }
    m_position = target;
    updateSeekUi();
}

// -------------------------------------------------------------------- rendering

void MediaControl::updateState()
{
    const QString service = m_playerService;
    const bool has = !service.isEmpty();
    const PlayerInfo info = m_players.value(service);
    const QVariantMap &md = info.metadata;

    m_length = md.value(QStringLiteral("mpris:length")).toLongLong();
    m_trackId = variantPath(md.value(QStringLiteral("mpris:trackid")));

    // Title / artist
    QString text;
    if (has) {
        const QString title = md.value(QStringLiteral("xesam:title")).toString().trimmed();
        const QStringList artists = demarshalStringList(md.value(QStringLiteral("xesam:artist")));
        QStringList parts;
        if (!title.isEmpty())
            parts << title;
        if (!artists.isEmpty())
            parts << artists.join(QStringLiteral(", "));
        text = parts.join(QStringLiteral(" — "));
        if (text.isEmpty())
            text = displayName(service);
    }

    // Album art
    const QString artUrl = has ? md.value(QStringLiteral("mpris:artUrl")).toString() : QString();
    if (artUrl != m_artUrl) {
        m_artUrl = artUrl;
        fetchAlbumArt(artUrl);
    }

    // Enable / disable controls
    for (QToolButton *btn : {&m_repeatButton, &m_prevButton, &m_playPauseButton, &m_nextButton})
        btn->setEnabled(has);
    m_albumArtLabel.setEnabled(has);
    m_prevAction->setEnabled(has);
    m_playPauseAction->setEnabled(has);
    m_nextAction->setEnabled(has);
    m_stopAction->setEnabled(has);
    m_shuffleAction->setEnabled(has);

    // Play / pause
    const bool playing = info.status == QLatin1String("Playing");
    const QString icon = playing ? QStringLiteral("media-playback-pause")
                                 : QStringLiteral("media-playback-start");
    m_playPauseButton.setIcon(QIcon::fromTheme(icon));
    m_playPauseButton.setToolTip(text.isEmpty() ? tr("No media playing") : text);
    m_playPauseAction->setText(playing ? tr("Pause") : tr("Play"));
    m_playPauseAction->setIcon(QIcon::fromTheme(icon));

    // Repeat (dimmed while off so None / Playlist / Track are distinguishable)
    const QString loop = (has && !info.loopStatus.isEmpty()) ? info.loopStatus : QStringLiteral("None");
    QIcon repeatIcon;
    if (loop == QLatin1String("Track"))
        repeatIcon = QIcon::fromTheme(QStringLiteral("media-playlist-repeat-song"));
    else
        repeatIcon = QIcon::fromTheme(QStringLiteral("media-playlist-repeat"));
    if (loop == QLatin1String("None"))
        repeatIcon = fadedIcon(repeatIcon, 0.45);
    m_repeatButton.setIcon(repeatIcon);
    QString loopText;
    if (loop == QLatin1String("Playlist"))
        loopText = tr("Playlist");
    else if (loop == QLatin1String("Track"))
        loopText = tr("Track");
    else
        loopText = tr("None");
    m_repeatButton.setToolTip(tr("Repeat: %1").arg(loopText));

    // Shuffle
    m_shuffleAction->setChecked(info.shuffle);

    // Seek popup
    if (m_seekPopup->isVisible() && !m_seeking) {
        m_seekSlider->setEnabled(m_length > 0);
        updateSeekUi();
    }
}

QString MediaControl::displayName(const QString &service) const
{
    const PlayerInfo info = m_players.value(service);
    if (!info.identity.isEmpty())
        return info.identity;
    QString name = service.mid(kMprisPrefix.size());
    const int dot = name.indexOf(QLatin1Char('.'));
    if (dot > 0)
        name.truncate(dot);
    return name;
}

// --------------------------------------------------------------- album art

void MediaControl::fetchAlbumArt(const QString &url)
{
    if (m_artReply) {
        m_artReply->abort();
        m_artReply.clear();
    }
    if (url.isEmpty()) {
        m_albumArtLabel.clear();
        return;
    }

    const QUrl parsed(url);
    if (parsed.isLocalFile()) {
        const QPixmap pix(parsed.toLocalFile());
        if (!pix.isNull())
            setAlbumArt(pix);
        return;
    }

    QNetworkRequest request(parsed);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
    m_artReply = m_nam.get(request);
}

void MediaControl::onAlbumArtReply(QNetworkReply *reply)
{
    reply->deleteLater();
    if (reply != m_artReply)
        return; // superseded by a newer request
    m_artReply.clear();
    if (reply->error() != QNetworkReply::NoError)
        return;
    const qlonglong declared = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
    if (declared > kMaxArtBytes)
        return;
    const QByteArray data = reply->readAll();
    if (data.size() > kMaxArtBytes)
        return;
    QPixmap pix;
    if (pix.loadFromData(data))
        setAlbumArt(pix);
}

void MediaControl::setAlbumArt(const QPixmap &pixmap)
{
    m_albumArtLabel.setPixmap(pixmap.scaled(m_albumArtLabel.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

// ------------------------------------------------------------------ seek popup

void MediaControl::showSeekBar()
{
    updateState();
    m_seeking = false;
    m_seekSlider->setEnabled(m_length > 0);
    updateSeekUi();

    willShowWindow(m_seekPopup);
    const QRect pos = calculatePopupWindowPos(m_seekPopup->sizeHint());
    m_seekPopup->move(pos.topLeft());
    m_seekPopup->show();

    requestPosition();
    if (!m_positionTimer.isActive())
        m_positionTimer.start();
}

void MediaControl::updateSeekUi()
{
    m_seekSlider->blockSignals(true);
    m_seekSlider->setValue(m_length > 0 ? static_cast<int>(m_position * 1000 / m_length) : 0);
    m_seekSlider->blockSignals(false);
    m_elapsedLabel->setText(formatTime(m_position));
    m_totalLabel->setText(formatTime(m_length));
}

// --------------------------------------------------------------- context menu

void MediaControl::showContextMenu()
{
    updateState();

    // Rebuild the player list on every open
    m_playerMenu->clear();
    m_playerMenu->setEnabled(!m_players.isEmpty());
    QAction *autoAction = m_playerMenu->addAction(tr("Auto (follow playing player)"));
    autoAction->setCheckable(true);
    autoAction->setChecked(!m_userPinned);
    connect(autoAction, &QAction::triggered, this, [this]() {
        m_userPinned = false;
        updateState();
    });
    m_playerMenu->addSeparator();
    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        const QString service = it.key();
        QAction *action = m_playerMenu->addAction(displayName(service));
        action->setCheckable(true);
        action->setChecked(m_userPinned && service == m_playerService);
        connect(action, &QAction::triggered, this, [this, service]() {
            m_playerService = service;
            m_userPinned = true;
            requestState(service);
            requestPosition();
            updateState();
        });
    }

    willShowWindow(&m_menu);
    const QRect pos = calculatePopupWindowPos(m_menu.sizeHint());
    m_menu.popup(pos.topLeft());
}

// ------------------------------------------------------------------- utilities

QVariantMap MediaControl::demarshalMap(const QVariant &value)
{
    QVariantMap map;
    if (value.userType() == qMetaTypeId<QDBusArgument>()) {
        QDBusArgument arg = value.value<QDBusArgument>();
        if (arg.currentType() == QDBusArgument::MapType)
            arg >> map;
    } else if (value.canConvert<QVariantMap>()) {
        map = value.toMap();
    }
    return map;
}

QStringList MediaControl::demarshalStringList(const QVariant &value)
{
    if (value.userType() == qMetaTypeId<QDBusArgument>()) {
        QStringList list;
        QDBusArgument arg = value.value<QDBusArgument>();
        if (arg.currentType() == QDBusArgument::ArrayType)
            arg >> list;
        return list;
    }
    return value.toStringList();
}

QString MediaControl::variantPath(const QVariant &value)
{
    if (value.userType() == qMetaTypeId<QDBusObjectPath>())
        return value.value<QDBusObjectPath>().path();
    return value.toString();
}

QString MediaControl::formatTime(qint64 us)
{
    if (us < 0)
        us = 0;
    qint64 s = us / 1000000;
    const qint64 h = s / 3600;
    const qint64 m = (s % 3600) / 60;
    s %= 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

QIcon MediaControl::fadedIcon(const QIcon &icon, qreal opacity)
{
    const QPixmap pm = icon.pixmap(QSize(32, 32));
    if (pm.isNull())
        return icon;
    QPixmap faded(pm.size());
    faded.fill(Qt::transparent);
    QPainter painter(&faded);
    painter.setOpacity(opacity);
    painter.drawPixmap(0, 0, pm);
    painter.end();
    return QIcon(faded);
}
