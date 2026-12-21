// SPDX-License-Identifier: LGPL-2.1-or-later

#include "playerselection.h"

#include <QtTest>

class PlayerSelectionTest : public QObject
{
    Q_OBJECT

private slots:
    void followsAlreadyPlayingPlayer()
    {
        const QHash<QString, QString> statuses{
            {QStringLiteral("player.paused"), QStringLiteral("Paused")},
            {QStringLiteral("player.playing"), QStringLiteral("Playing")},
        };

        QCOMPARE(MediaControlInternal::chooseAutoPlayer(statuses, QStringLiteral("player.paused")),
                 QStringLiteral("player.playing"));
    }

    void keepsCurrentPlayerWhenItIsPlaying()
    {
        const QHash<QString, QString> statuses{
            {QStringLiteral("player.current"), QStringLiteral("Playing")},
            {QStringLiteral("player.other"), QStringLiteral("Playing")},
        };

        QCOMPARE(MediaControlInternal::chooseAutoPlayer(statuses, QStringLiteral("player.current")),
                 QStringLiteral("player.current"));
    }

    void keepsPausedPlayerWhenNothingIsPlaying()
    {
        const QHash<QString, QString> statuses{
            {QStringLiteral("player.current"), QStringLiteral("Paused")},
            {QStringLiteral("player.other"), QStringLiteral("Stopped")},
        };

        QCOMPARE(MediaControlInternal::chooseAutoPlayer(statuses, QStringLiteral("player.current")),
                 QStringLiteral("player.current"));
    }
};

QTEST_APPLESS_MAIN(PlayerSelectionTest)

#include "test_playerselection.moc"
