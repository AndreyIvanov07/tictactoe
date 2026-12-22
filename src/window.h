#pragma once
#include "game.h"
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

class Window : public QWidget {
public:
    explicit Window(const QString &directory);
    ~Window() override;

private:
    friend class Tests;

    QString folder;
    QMap<QString, QString> users;
    int port, seconds, limit = 0;
    bool hosting = true;
    QString login, nonce, xName, oName;
    QChar mark;
    Game game;

    QTcpServer server;
    QTcpSocket *peer = nullptr;
    QTimer handshake, timer;
    QElapsedTimer clock;

    QStackedWidget *pages;
    QLineEdit *name, *password, *address;
    QPushButton *create, *join, *action, *again;
    QLabel *notice, *xLabel, *oLabel, *status, *countdown;
    QProgressBar *progress;
    QPushButton *cells[9];

    void setMode(bool host);
    void busy(bool waiting);
    void refresh();
    void tick();
    void log(const QString &event);
    void start();
    void stop(const QString &reason);
    void dropPeer();
    void connectionFailed(const QString &reason);
    void acceptPlayer();
    void attach(QTcpSocket *socket);
    void send(const QString &message);
    void receive();
    bool handle(const QStringList &parts);
    void newRound();
    void play(int cell, QChar player);
    void publish();
};
