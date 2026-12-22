#include "window.h"
#include <QNetworkProxy>
#include <QTemporaryDir>
#include <QtTest>

class Tests : public QObject {
    Q_OBJECT

private slots:
    void rules()
    {
        Game game;
        QVERIFY(!game.move(0, 'O'));
        QVERIFY(!game.move(-1, 'X'));
        QVERIFY(!game.move(9, 'X'));
        QVERIFY(game.move(0, 'X'));
        QVERIFY(!game.move(0, 'O'));
        for (int i : {1, 4, 2, 8})
            QVERIFY(game.move(i, game.turn));
        QCOMPARE(game.result, "win");
        QCOMPARE(game.winningLine(), "048");
        QCOMPARE(game.turn, QChar('X'));
        QVERIFY(!game.move(7, 'X'));
    }

    void draw()
    {
        Game game;
        for (int i : {0, 1, 2, 4, 3, 5, 7, 6, 8})
            QVERIFY(game.move(i, game.turn));
        QCOMPARE(game.result, "draw");
    }

    void config()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile config(dir.filePath("config.ini"));
        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write("[game]\nname=test\nport=45001\nseconds=15\n[users]\ntest=abc\n");
        config.close();
        Window window(dir.path());
        QCOMPARE(window.name->text(), "test");
        QCOMPARE(window.port, 45001);
        QCOMPARE(window.seconds, 15);
        QCOMPARE(window.users.value("test"), "abc");
        QVERIFY(!window.users.contains("andrey"));
    }

    void portCheck()
    {
        QTemporaryDir a, b;
        Window host(a.path()), guest(b.path());
        host.port = 0;
        host.password->setText("apple27");
        host.action->click();
        QVERIFY(host.server.isListening());
        QCOMPARE(host.server.proxy().type(), QNetworkProxy::NoProxy);
        quint16 port = host.server.serverPort();

        // Test-NetConnection открывает TCP и сразу отключается без входа.
        QTcpSocket probe;
        probe.connectToHost(QHostAddress::LocalHost, port);
        QTRY_VERIFY(probe.canReadLine());
        QVERIFY(probe.readLine().startsWith("HELLO "));
        probe.disconnectFromHost();
        QTRY_VERIFY(!host.peer);
        QVERIFY(host.server.isListening());

        // Если клиент молчит до тайм-аута, игра тоже должна остаться открытой.
        QTcpSocket silent;
        silent.connectToHost(QHostAddress::LocalHost, port);
        QTRY_VERIFY(silent.canReadLine());
        host.handshake.start(30);
        QTRY_VERIFY(!host.peer);
        QVERIFY(host.server.isListening());

        guest.join->click();
        guest.port = port;
        guest.address->setText("127.0.0.1");
        guest.name->setText("makar");
        guest.password->setText("lemon42");
        // Даже если Qt по умолчанию использует HTTP-прокси, игра подключается напрямую.
        const auto previous = QNetworkProxy::applicationProxy();
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpCachingProxy, "127.0.0.1", 1));
        guest.action->click();
        QNetworkProxy::setApplicationProxy(previous);
        QVERIFY(guest.peer);
        QCOMPARE(guest.peer->proxy().type(), QNetworkProxy::NoProxy);
        QTRY_COMPARE(guest.pages->currentIndex(), 1);
        QCOMPARE(host.pages->currentIndex(), 1);
    }

    void network()
    {
        QTemporaryDir a, b;
        QVERIFY(a.isValid() && b.isValid());
        Window host(a.path()), guest(b.path());
        host.show();
        guest.show();
        host.port = 0; // Свободный порт для теста выбирает ОС.
        host.password->setText("wrong");
        host.action->click();
        QVERIFY(!host.server.isListening());
        host.password->setText("apple27");
        host.action->click();
        QVERIFY(host.server.isListening());
        guest.port = host.server.serverPort();
        guest.join->click();
        guest.address->setText("127.0.0.1");
        guest.password->setText("apple27");
        guest.action->click();
        QTRY_VERIFY(!guest.peer);
        QVERIFY(guest.notice->text().contains("Имена"));
        guest.name->setText("makar");
        guest.password->setText("wrong");
        guest.action->click();
        QTRY_VERIFY(!guest.peer);
        QVERIFY(guest.notice->text().contains("пароль"));
        QVERIFY(host.server.isListening());
        guest.password->setText("lemon42");
        guest.action->click();
        QTRY_COMPARE(guest.pages->currentIndex(), 1);
        QCOMPARE(host.pages->currentIndex(), 1);
        QVERIFY(host.mark != guest.mark);
        for (auto window : {&host, &guest}) {
            auto board = window->cells[0]->parentWidget();
            QTRY_COMPARE(board->size(), QSize(392, 392));
            for (int i = 0; i < 9; ++i) {
                QTRY_COMPARE(window->cells[i]->geometry(),
                             QRect(i % 3 * 134, i / 3 * 134, 124, 124));
            }
        }

        Window &x = host.mark == 'X' ? host : guest;
        Window &o = host.mark == 'O' ? host : guest;
        QVERIFY(!o.cells[0]->isEnabled());
        for (int i : {0, 4, 2, 6, 1}) {
            auto &current = host.game.turn == 'X' ? x : o;
            QVERIFY(current.cells[i]->isEnabled());
            current.cells[i]->click();
            QTRY_VERIFY(host.game.board[i] != '.');
            QTRY_COMPARE(guest.game.board, host.game.board);
            QCOMPARE(host.cells[i]->property("mark").toString(), QString(host.game.board[i]));
            QCOMPARE(host.cells[i]->size(), QSize(124, 124));
            QCOMPARE(guest.cells[i]->property("mark").toString(), QString(host.game.board[i]));
            QCOMPARE(guest.cells[i]->size(), QSize(124, 124));
            QVERIFY(!current.cells[i]->isEnabled());
        }
        QCOMPARE(x.status->text(), "Вы победили");
        QCOMPARE(o.status->text(), "Вы проиграли");

        host.seconds = 1;
        host.again->click();
        QTRY_COMPARE(guest.game.result, "playing");
        QCOMPARE(guest.limit, 1);
        QCOMPARE(guest.game.board, ".........");
        for (auto cell : guest.cells)
            QCOMPARE(cell->property("mark").toString(), QString("."));
        QTRY_COMPARE(guest.game.result, "time");
        QCOMPARE(host.game.turn, QChar('O'));
        QCOMPARE(guest.game.turn, host.game.turn);
        guest.stop("Выход");
        QTRY_COMPARE(host.pages->currentIndex(), 0);

        for (const auto &folder : {a.path(), b.path()}) {
            QFile file(folder + "/game.log");
            QVERIFY(file.open(QIODevice::ReadOnly));
            auto data = file.readAll();
            QVERIFY(data.contains("time"));
            QVERIFY(!data.contains("apple27"));
            QVERIFY(!data.contains("lemon42"));
        }
    }
};

QTEST_MAIN(Tests)
#include "tests.moc"
