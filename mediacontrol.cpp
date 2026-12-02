#include "mediacontrol.h"

#include <QIcon>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDBusArgument>
#include <QCursor>
#include <QNetworkRequest>
#include <QUrl>
#include <QPixmap>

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
    m_albumArtLabel.setScaledContents(true);
    m_albumArtLabel.setToolTip(tr("Album art"));

    m_layout.addWidget(&m_repeatButton);
    m_layout.addWidget(&m_prevButton);
    m_layout.addWidget(&m_playPauseButton);
    m_layout.addWidget(&m_nextButton);
    m_layout.addWidget(&m_albumArtLabel);

    m_playPauseButton.installEventFilter(this);

    m_prevAction = m_menu.addAction(QIcon::fromTheme(QStringLiteral("media-skip-backward")), tr("Previous"));
    m_playPauseAction = m_menu.addAction(QIcon::fromTheme(QStringLiteral("media-playback-start")), tr("Play/Pause"));
    m_nextAction = m_menu.addAction(QIcon::fromTheme(QStringLiteral("media-skip-forward")), tr("Next"));
    m_stopAction = m_menu.addAction(QIcon::fromTheme(QStringLiteral("media-playback-stop")), tr("Stop"));
    m_shuffleAction = m_menu.addAction(QIcon::fromTheme(QStringLiteral("media-playlist-shuffle")), tr("Shuffle"));
    m_shuffleAction->setCheckable(true);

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

    m_seekPopup = new QWidget(nullptr, Qt::Popup);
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

    connect(&m_nam, &QNetworkAccessManager::finished, this, &MediaControl::onAlbumArtReply);

    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &MediaControl::updateState);
    m_timer.start();
    QTimer::singleShot(0, this, &MediaControl::updateState);
}

MediaControl::~MediaControl()
{
    delete m_seekPopup;
}

bool MediaControl::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == &m_playPauseButton) {
        if (event->type() == QEvent::Enter) {
            updateState();
            auto *e = static_cast<QEnterEvent *>(event);
            QToolTip::showText(e->globalPosition().toPoint(), m_playPauseButton.toolTip(), &m_playPauseButton);
            return false;
        }
        if (event->type() == QEvent::MouseMove) {
            if (!QToolTip::isVisible()) {
                QToolTip::showText(QCursor::pos(), m_playPauseButton.toolTip(), &m_playPauseButton);
            }
            return false;
        }
    }
    return QObject::eventFilter(watched, event);
}

void MediaControl::doRepeatCycle()
{
    QString s = currentService();
    QString cur = loopStatus(s);
    QString next = QStringLiteral("None");
    if (cur == QStringLiteral("None")) next = QStringLiteral("Playlist");
    else if (cur == QStringLiteral("Playlist")) next = QStringLiteral("Track");
    callSetProperty(s, QStringLiteral("LoopStatus"), next);
}

void MediaControl::doShuffleToggle()
{
    QString s = currentService();
    callSetProperty(s, QStringLiteral("Shuffle"), !m_shuffleValue);
}

void MediaControl::doPrevious()
{
    callMethod(currentService(), QStringLiteral("Previous"));
}

void MediaControl::doPlayPause()
{
    callMethod(currentService(), QStringLiteral("PlayPause"));
}

void MediaControl::doNext()
{
    callMethod(currentService(), QStringLiteral("Next"));
}

void MediaControl::doStop()
{
    callMethod(currentService(), QStringLiteral("Stop"));
}

void MediaControl::callMethod(const QString &service, const QString &method)
{
    if (service.isEmpty())
        return;
    QDBusInterface iface(service, QStringLiteral("/org/mpris/MediaPlayer2"),
                         QStringLiteral("org.mpris.MediaPlayer2.Player"),
                         QDBusConnection::sessionBus());
    iface.call(method);
    QTimer::singleShot(150, this, &MediaControl::updateState);
}

void MediaControl::callSetProperty(const QString &service, const QString &prop, const QVariant &value)
{
    if (service.isEmpty())
        return;
    QDBusInterface iface(service, QStringLiteral("/org/mpris/MediaPlayer2"),
                         QStringLiteral("org.freedesktop.DBus.Properties"),
                         QDBusConnection::sessionBus());
    iface.call(QStringLiteral("Set"),
               QStringLiteral("org.mpris.MediaPlayer2.Player"),
               prop, QVariant::fromValue(QDBusVariant(value)));
    QTimer::singleShot(150, this, &MediaControl::updateState);
}

QString MediaControl::currentService()
{
    QDBusInterface dbus(QStringLiteral("org.freedesktop.DBus"),
                        QStringLiteral("/org/freedesktop/DBus"),
                        QStringLiteral("org.freedesktop.DBus"),
                        QDBusConnection::sessionBus());
    QDBusReply<QStringList> reply = dbus.call(QStringLiteral("ListNames"));
    QStringList services;
    if (reply.isValid()) {
        for (const QString &name : reply.value()) {
            if (name.startsWith(QStringLiteral("org.mpris.MediaPlayer2.")))
                services << name;
        }
    }

    if (!services.contains(m_playerService))
        m_playerService.clear();

    for (const QString &s : services) {
        if (playbackStatus(s) == QStringLiteral("Playing")) {
            m_playerService = s;
            break;
        }
    }
    if (m_playerService.isEmpty() && !services.isEmpty())
        m_playerService = services.first();

    return m_playerService;
}

QString MediaControl::playbackStatus(const QString &service)
{
    if (service.isEmpty())
        return QString();
    QDBusInterface iface(service, QStringLiteral("/org/mpris/MediaPlayer2"),
                         QStringLiteral("org.freedesktop.DBus.Properties"),
                         QDBusConnection::sessionBus());
    QDBusMessage msg = iface.call(QStringLiteral("Get"),
                                 QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                 QStringLiteral("PlaybackStatus"));
    if (msg.type() != QDBusMessage::ReplyMessage || msg.arguments().isEmpty())
        return QString();
    QDBusVariant dv = msg.arguments().first().value<QDBusVariant>();
    return dv.variant().toString();
}

QVariantMap MediaControl::metadata(const QString &service)
{
    QVariantMap map;
    if (service.isEmpty())
        return map;
    QDBusInterface iface(service, QStringLiteral("/org/mpris/MediaPlayer2"),
                         QStringLiteral("org.freedesktop.DBus.Properties"),
                         QDBusConnection::sessionBus());
    QDBusMessage msg = iface.call(QStringLiteral("Get"),
                                 QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                 QStringLiteral("Metadata"));
    if (msg.type() != QDBusMessage::ReplyMessage || msg.arguments().isEmpty())
        return map;
    QDBusVariant dv = msg.arguments().first().value<QDBusVariant>();
    QVariant inner = dv.variant();
    if (inner.userType() == qMetaTypeId<QDBusArgument>()) {
        QDBusArgument arg = inner.value<QDBusArgument>();
        arg >> map;
    }
    return map;
}

QString MediaControl::loopStatus(const QString &service)
{
    if (service.isEmpty())
        return QStringLiteral("None");
    QDBusInterface iface(service, QStringLiteral("/org/mpris/MediaPlayer2"),
                         QStringLiteral("org.freedesktop.DBus.Properties"),
                         QDBusConnection::sessionBus());
    QDBusMessage msg = iface.call(QStringLiteral("Get"),
                                 QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                 QStringLiteral("LoopStatus"));
    if (msg.type() != QDBusMessage::ReplyMessage || msg.arguments().isEmpty())
        return QStringLiteral("None");
    QDBusVariant dv = msg.arguments().first().value<QDBusVariant>();
    return dv.variant().toString();
}

bool MediaControl::shuffleState(const QString &service)
{
    if (service.isEmpty())
        return false;
    QDBusInterface iface(service, QStringLiteral("/org/mpris/MediaPlayer2"),
                         QStringLiteral("org.freedesktop.DBus.Properties"),
                         QDBusConnection::sessionBus());
    QDBusMessage msg = iface.call(QStringLiteral("Get"),
                                 QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                 QStringLiteral("Shuffle"));
    if (msg.type() != QDBusMessage::ReplyMessage || msg.arguments().isEmpty())
        return false;
    QDBusVariant dv = msg.arguments().first().value<QDBusVariant>();
    return dv.variant().toBool();
}

qint64 MediaControl::positionUs(const QString &service)
{
    if (service.isEmpty())
        return 0;
    QDBusInterface iface(service, QStringLiteral("/org/mpris/MediaPlayer2"),
                         QStringLiteral("org.freedesktop.DBus.Properties"),
                         QDBusConnection::sessionBus());
    QDBusMessage msg = iface.call(QStringLiteral("Get"),
                                 QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                 QStringLiteral("Position"));
    if (msg.type() != QDBusMessage::ReplyMessage || msg.arguments().isEmpty())
        return 0;
    QDBusVariant dv = msg.arguments().first().value<QDBusVariant>();
    return dv.variant().toLongLong();
}

void MediaControl::updateState()
{
    QString service = currentService();
    const bool has = !service.isEmpty();

    m_repeatButton.setEnabled(has);
    m_prevButton.setEnabled(has);
    m_playPauseButton.setEnabled(has);
    m_nextButton.setEnabled(has);
    m_albumArtLabel.setEnabled(has);
    m_prevAction->setEnabled(has);
    m_playPauseAction->setEnabled(has);
    m_nextAction->setEnabled(has);
    m_stopAction->setEnabled(has);
    m_shuffleAction->setEnabled(has);

    QString status;
    QString title;
    if (has) {
        status = playbackStatus(service);
        QVariantMap md = metadata(service);
        title = md.value(QStringLiteral("xesam:title")).toString();
        QStringList artists = md.value(QStringLiteral("xesam:artist")).toStringList();
        if (!artists.isEmpty())
            title = title + QStringLiteral(" — ") + artists.join(QStringLiteral(", "));
        if (title.trimmed().isEmpty())
            title = service.section(QLatin1Char('.'), -1);

        m_loopStatusValue = loopStatus(service);
        m_shuffleValue = shuffleState(service);
        m_position = positionUs(service);
        m_length = md.value(QStringLiteral("mpris:length")).toLongLong();
        m_trackId = md.value(QStringLiteral("mpris:trackid")).toString();

        const QString artUrl = md.value(QStringLiteral("mpris:artUrl")).toString();
        if (artUrl != m_artUrl) {
            m_artUrl = artUrl;
            fetchAlbumArt(artUrl);
        }
    }

    const QString icon = (status == QStringLiteral("Playing"))
                             ? QStringLiteral("media-playback-pause")
                             : QStringLiteral("media-playback-start");
    m_playPauseButton.setIcon(QIcon::fromTheme(icon));
    m_playPauseButton.setToolTip(title.isEmpty() ? tr("No media playing") : title);

    if (m_playPauseAction) {
        m_playPauseAction->setText(status == QStringLiteral("Playing") ? tr("Pause") : tr("Play"));
        m_playPauseAction->setIcon(QIcon::fromTheme(icon));
    }

    QString repeatIcon = QStringLiteral("media-playlist-repeat");
    if (m_loopStatusValue == QStringLiteral("Track"))
        repeatIcon = QStringLiteral("media-playlist-repeat-song");
    else if (m_loopStatusValue == QStringLiteral("Playlist"))
        repeatIcon = QStringLiteral("media-playlist-repeat");
    m_repeatButton.setIcon(QIcon::fromTheme(repeatIcon));
    m_repeatButton.setToolTip(tr("Repeat: %1").arg(m_loopStatusValue));

    m_shuffleAction->setChecked(m_shuffleValue);

    // update seek popup if visible
    if (m_seekPopup && m_seekPopup->isVisible() && !m_seeking) {
        m_seekSlider->blockSignals(true);
        if (m_length > 0)
            m_seekSlider->setValue(static_cast<int>(m_position * 1000 / m_length));
        m_seekSlider->blockSignals(false);
        m_elapsedLabel->setText(formatTime(m_position));
        m_totalLabel->setText(formatTime(m_length));
    }
}

void MediaControl::fetchAlbumArt(const QString &url)
{
    if (url.isEmpty()) {
        m_albumArtLabel.clear();
        return;
    }
    if (url.startsWith(QStringLiteral("file://"))) {
        QString path = url.mid(7);
        QPixmap pix(path);
        if (!pix.isNull())
            m_albumArtLabel.setPixmap(pix.scaled(24, 24, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        return;
    }
    QNetworkRequest req((QUrl(url)));
    m_nam.get(req);
}

void MediaControl::onAlbumArtReply(QNetworkReply *reply)
{
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError)
        return;
    QPixmap pix;
    pix.loadFromData(reply->readAll());
    if (!pix.isNull())
        m_albumArtLabel.setPixmap(pix.scaled(24, 24, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

QString MediaControl::formatTime(qint64 us)
{
    qint64 s = us / 1000000;
    qint64 m = s / 60;
    s = s % 60;
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

void MediaControl::showContextMenu()
{
    updateState();
    const QString status = playbackStatus(m_playerService);
    m_playPauseAction->setText(status == QStringLiteral("Playing") ? tr("Pause") : tr("Play"));

    willShowWindow(&m_menu);
    const QRect pos = calculatePopupWindowPos(m_menu.sizeHint());
    m_menu.popup(pos.topLeft());
}

void MediaControl::showSeekBar()
{
    updateState();
    m_seeking = false;
    m_seekPopup->blockSignals(true);
    if (m_length > 0)
        m_seekSlider->setValue(static_cast<int>(m_position * 1000 / m_length));
    m_seekPopup->blockSignals(false);
    m_elapsedLabel->setText(formatTime(m_position));
    m_totalLabel->setText(formatTime(m_length));

    willShowWindow(m_seekPopup);
    const QRect pos = calculatePopupWindowPos(m_seekPopup->sizeHint());
    m_seekPopup->move(pos.topLeft());
    m_seekPopup->show();
}

void MediaControl::onSeekReleased()
{
    m_seeking = false;
    if (m_length <= 0)
        return;
    qint64 target = static_cast<qint64>(m_seekSlider->value()) * m_length / 1000;
    qint64 offset = target - m_position;
    QDBusInterface iface(m_playerService, QStringLiteral("/org/mpris/MediaPlayer2"),
                         QStringLiteral("org.mpris.MediaPlayer2.Player"),
                         QDBusConnection::sessionBus());
    iface.call(QStringLiteral("Seek"), offset);
    QTimer::singleShot(150, this, &MediaControl::updateState);
}
