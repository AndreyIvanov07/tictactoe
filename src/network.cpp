#include "window.h"
#include <QDateTime>
#include <QFile>
#include <QMessageAuthenticationCode>
#include <QNetworkInterface>
#include <QNetworkProxy>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QUuid>

static bool validName(const QString &name)
{
    static const QRegularExpression pattern(R"(^[A-Za-zА-Яа-яЁё0-9_-]{1,16}$)");
    return pattern.match(name).hasMatch();
}

// Пароль остаётся на компьютере. Для каждой попытки входа сервер выдаёт новый код.
static QString proof(const QString &name, const QString &password, const QString &nonce)
{
    return QString::fromLatin1(QMessageAuthenticationCode::hash(
        (nonce + ":" + name).toUtf8(), password.toUtf8(), QCryptographicHash::Sha256).toHex());
}

void Window::log(const QString &event)
{
    QFile file(folder + "/game.log");
    if (file.open(QIODevice::WriteOnly | QIODevice::Append)) {
        QString time = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
        file.write((time + " " + event + "\n").toUtf8());
    } else {
        notice->setText("Не удалось записать game.log");
    }
}

void Window::start()
{
    if (server.isListening() || peer) {
        stop("Подключение отменено");
        return;
    }
    login = name->text().trimmed();
    if (!validName(login) || password->text().isEmpty()) {
        notice->setText("Введите имя (до 16 букв, цифр, _ или -) и пароль");
        log("Ошибка ввода имени или пароля");
        return;
    }
    if (hosting) {
        if (users.value(login) != password->text()) {
            stop("Неверное имя или пароль");
            return;
        }
        password->clear();
        // Игра работает по локальной сети. Системный HTTP-прокси здесь не нужен.
        server.setProxy(QNetworkProxy::NoProxy);
        if (!server.listen(QHostAddress::AnyIPv4, port)) {
            stop("Не удалось открыть порт " + QString::number(port) + ". " + server.errorString());
            return;
        }
        QStringList ips;
        for (const auto &ip : QNetworkInterface::allAddresses())
            if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback())
                ips << ip.toString();
        if (ips.isEmpty())
            ips << "127.0.0.1";
        notice->setText("Ждём второго игрока. Ваш IP\n" + ips.join(", "));
        log(login + " создал игру, порт " + QString::number(port));
    } else {
        QHostAddress ip(address->text().trimmed());
        if (ip.protocol() != QAbstractSocket::IPv4Protocol) {
            notice->setText("Укажите IPv4, например 192.168.1.5");
            log("Ошибка ввода IP");
            return;
        }
        notice->setText("Подключаемся…");
        log(login + " подключается к " + ip.toString() + ":" + QString::number(port));
        attach(new QTcpSocket(this));
        peer->setProxy(QNetworkProxy::NoProxy);
        peer->connectToHost(ip, port);
    }
    busy(server.isListening() || peer);
}

void Window::dropPeer()
{
    handshake.stop();
    if (peer) {
        peer->disconnect(this);
        peer->disconnectFromHost();
        peer->deleteLater();
        peer = nullptr;
    }
}

// Проверка порта может завершиться без авторизации. Оставляем игру открытой.
void Window::connectionFailed(const QString &reason)
{
    if (hosting && server.isListening()) {
        log(reason + ". Продолжаем ждать игрока");
        dropPeer();
    } else {
        stop(reason);
    }
}

void Window::stop(const QString &reason)
{
    log(reason);
    timer.stop();
    server.close();
    dropPeer();
    mark = QChar();
    password->clear();
    pages->setCurrentIndex(0);
    busy(false);
    notice->setText(reason);
}

void Window::acceptPlayer()
{
    while (server.hasPendingConnections()) {
        auto socket = server.nextPendingConnection();
        if (peer) {
            log("Лишнее подключение отклонено");
            socket->disconnectFromHost();
            socket->deleteLater();
            continue;
        }
        attach(socket);
        log("Подключение с " + peer->peerAddress().toString());
        nonce = QUuid::createUuid().toString(QUuid::Id128);
        send("HELLO " + nonce);
    }
}

void Window::attach(QTcpSocket *socket)
{
    peer = socket;
    peer->setReadBufferSize(4096);
    handshake.start(10000);
    connect(peer, &QTcpSocket::readyRead, this, &Window::receive);
    connect(peer, &QTcpSocket::connected, this, [this] {
        log("TCP-соединение установлено, ждём ответ создателя");
    });
    connect(peer, &QTcpSocket::disconnected, this, [this] { connectionFailed("Соединение закрыто"); });
    connect(peer, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError error) {
        if (error != QAbstractSocket::RemoteHostClosedError)
            connectionFailed("Ошибка сети. " + peer->errorString());
    });
}

void Window::send(const QString &message)
{
    peer->write(message.toUtf8() + '\n');
}

void Window::receive()
{
    // Один вызов readyRead может содержать часть строки или сразу несколько строк.
    while (peer && peer->canReadLine()) {
        auto line = peer->readLine();
        if (line.size() > 512 || !handle(QString::fromUtf8(line).trimmed().split(' '))) {
            connectionFailed("Ошибка протокола");
            return;
        }
    }
    if (peer && peer->bytesAvailable() > 512)
        connectionFailed("Слишком длинное сообщение");
}

bool Window::handle(const QStringList &p)
{
    if (hosting) {
        if (mark.isNull() && p.size() == 3 && p[0] == "LOGIN") {
            QString guest = p[1];
            if (!validName(guest) || guest == login || users.value(guest).isEmpty()
                || proof(guest, users[guest], nonce) != p[2]) {
                send("DENIED");
                peer->flush();
                log("Отказ во входе с " + peer->peerAddress().toString());
                dropPeer();
                return true;
            }
            handshake.stop();
            server.close();
            log(guest + " вошёл в игру");
            xName = login;
            oName = guest;
            newRound();
            return true;
        }
        if (!mark.isNull() && p.size() == 2 && p[0] == "MOVE") {
            bool ok;
            int cell = p[1].toInt(&ok);
            if (!ok)
                return false;
            play(cell, mark == 'X' ? 'O' : 'X');
            return true;
        }
        return false;
    }

    if (p[0] == "HELLO" && p.size() == 2 && !password->text().isEmpty()) {
        send("LOGIN " + login + " " + proof(login, password->text(), p[1]));
        password->clear();
        return true;
    }
    if (p[0] == "DENIED") {
        stop("Проверьте имя и пароль. Имена игроков должны отличаться");
        return true;
    }
    if (p[0] == "START" && p.size() == 4 && validName(p[1]) && validName(p[2])
        && p[1] != p[2] && (login == p[1] || login == p[2])) {
        limit = p[3].toInt();
        if (limit < 1 || limit > 600)
            return false;
        xName = p[1];
        oName = p[2];
        mark = login == xName ? 'X' : 'O';
        log("Начало партии. X " + xName + ", O " + oName);
        return true;
    }
    if (p[0] == "STATE" && p.size() == 4 && !mark.isNull()) {
        static const QRegularExpression boardPattern("^[XO.]{9}$");
        if (!boardPattern.match(p[1]).hasMatch() || (p[2] != "X" && p[2] != "O")
            || !QStringList{"playing", "win", "draw", "time"}.contains(p[3]))
            return false;
        handshake.stop();
        game = {p[1], p[2][0], p[3]};
        refresh();
        return true;
    }
    return false;
}

void Window::newRound()
{
    if (QRandomGenerator::global()->bounded(2))
        xName.swap(oName);
    mark = login == xName ? 'X' : 'O';
    game = Game();
    limit = seconds;
    log("Начало партии. X " + xName + ", O " + oName);
    send("START " + xName + " " + oName + " " + QString::number(limit));
    publish();
}

void Window::play(int cell, QChar player)
{
    if (!hosting) {
        send("MOVE " + QString::number(cell));
        log("Отправлен ход " + QString::number(cell));
        return;
    }
    if (clock.elapsed() >= limit * 1000 && game.result == "playing") {
        game.timeout();
        publish();
    } else if (game.move(cell, player)) {
        log("Ход " + QString(player) + " в клетку " + QString::number(cell));
        publish();
    } else {
        log("Отклонён ход " + QString(player) + " " + QString::number(cell));
    }
}

void Window::publish()
{
    send("STATE " + game.board + " " + game.turn + " " + game.result);
    refresh();
}
