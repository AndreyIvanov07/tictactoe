#include "window.h"
#include <QPainter>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include "ui_window.h"
#include <QSettings>
#include <QUrl>

// Рисуем знаки сами, чтобы их форма не зависела от системного шрифта.
static void drawMark(QPainter &painter, QChar mark, int size)
{
    painter.setRenderHint(QPainter::Antialiasing);
    int radius = size / 2;
    if (mark == 'X') {
        painter.setPen(QPen(QColor("#365df3"), size / 6, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(-radius, -radius, radius, radius);
        painter.drawLine(-radius, radius, radius, -radius);
    } else {
        painter.setPen(QPen(QColor("#ed6943"), size / 6));
        painter.drawEllipse(QPoint(0, 0), radius, radius);
    }
}

void Cell::paintEvent(QPaintEvent *event)
{
    QPushButton::paintEvent(event);
    const QString sign = property("mark").toString();
    if (sign == "X" || sign == "O") {
        QPainter painter(this);
        painter.translate(width() / 2, height() / 2);
        drawMark(painter, sign.at(0), 54);
    }
}

Window::Window(const QString &directory) : folder(directory)
{
    Ui::Window ui;
    ui.setupUi(this);
    pages = ui.pages;
    pages->setCurrentWidget(ui.lobby);
    name = ui.name;
    password = ui.password;
    address = ui.address;
    create = ui.create;
    join = ui.join;
    action = ui.action;
    again = ui.again;
    notice = ui.notice;
    xLabel = ui.xLabel;
    oLabel = ui.oLabel;
    status = ui.status;
    countdown = ui.countdown;
    progress = ui.progress;

    QPushButton *buttons[] = {ui.cell0, ui.cell1, ui.cell2, ui.cell3, ui.cell4,
                              ui.cell5, ui.cell6, ui.cell7, ui.cell8};
    for (int i = 0; i < 9; ++i) {
        cells[i] = buttons[i];
        connect(cells[i], &QPushButton::clicked, this, [this, i] { play(i, mark); });
    }
    connect(ui.leave, &QPushButton::clicked, this, [this] { stop("Вы вышли из игры"); });
    connect(again, &QPushButton::clicked, this, &Window::newRound);
    QFile style(":/style.qss");
    if (style.open(QIODevice::ReadOnly))
        setStyleSheet(QString::fromUtf8(style.readAll()));

    // Сохраняем квадратную сетку даже после изменения формы в Designer.
    constexpr int side = 124;
    const int boardSide = 3 * side + 2 * ui.grid->spacing();
    ui.board->setFixedSize(boardSide, boardSide);
    for (auto cell : cells)
        cell->setFixedSize(side, side);

    QDir().mkpath(folder);
    QString path = folder + "/config.ini";
    if (!QFile::exists(path)) {
        QFile example(":/config.example.ini");
        QFile config(path);
        if (example.open(QIODevice::ReadOnly) && config.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            config.write(example.readAll());
    }

    QSettings settings(path, QSettings::IniFormat);
    port = settings.value("game/port", 45454).toInt();
    seconds = settings.value("game/seconds", 30).toInt();
    if (seconds < 1 || seconds > 600)
        seconds = 30;
    if (port < 1 || port > 65535)
        port = 45454;
    settings.beginGroup("users");
    for (const auto &key : settings.childKeys())
        users.insert(key, settings.value(key).toString());
    settings.endGroup();

    QPixmap symbols(100, 72);
    symbols.setDevicePixelRatio(2);
    symbols.fill(Qt::transparent);
    QPainter painter(&symbols);
    painter.translate(11, 18);
    drawMark(painter, 'X', 18);
    painter.translate(26, 0);
    drawMark(painter, 'O', 18);
    painter.end();
    ui.logo->setPixmap(symbols);
    connect(create, &QPushButton::clicked, this, [this] { setMode(true); });
    connect(join, &QPushButton::clicked, this, [this] { setMode(false); });
    connect(action, &QPushButton::clicked, this, &Window::start);
    connect(password, &QLineEdit::returnPressed, action, &QPushButton::click);
    connect(address, &QLineEdit::returnPressed, action, &QPushButton::click);

    connect(ui.link, &QPushButton::clicked, this, [this] {
        log("Открытие папки настроек");
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(folder)))
            notice->setText(folder);
    });
    name->setText(settings.value("game/name", "andrey").toString());
    setMode(true);
    if (users.isEmpty() || settings.status() != QSettings::NoError)
        notice->setText("Проверьте config.ini и раздел [users]");

    connect(&server, &QTcpServer::newConnection, this, &Window::acceptPlayer);
    handshake.setSingleShot(true);
    connect(&handshake, &QTimer::timeout, this, [this] {
        connectionFailed("Время подключения истекло");
    });
    connect(&timer, &QTimer::timeout, this, &Window::tick);
    log("Запуск. Порт " + QString::number(port) + ", ход " + QString::number(seconds) + " с");
}

Window::~Window()
{
    if (peer)
        peer->disconnect(this);
    log("Выход");
}

void Window::setMode(bool host)
{
    hosting = host;
    create->setChecked(host);
    join->setChecked(!host);
    address->setPlaceholderText(host ? "Определится при создании" : "192.168.1.5");
    notice->setText(host ? QString("На ход %1 с  ·  Порт %2\nПервый игрок выбирается случайно").arg(seconds).arg(port)
                         : "Введите IP с экрана второго игрока");
    busy(false);
}

void Window::busy(bool waiting)
{
    create->setEnabled(!waiting);
    join->setEnabled(!waiting);
    name->setEnabled(!waiting);
    password->setEnabled(!waiting);
    address->setEnabled(!waiting && !hosting);
    action->setText(waiting ? "Отмена" : hosting ? "Создать игру" : "Подключиться");
}

void Window::refresh()
{
    pages->setCurrentIndex(1);
    bool playing = game.result == "playing";
    bool mine = game.turn == mark;
    QString turnName = game.turn == 'X' ? xName : oName;
    auto playerText = [this](QChar sign, const QString &user) {
        return QString(sign) + "   " + user + (mark == sign ? " (вы)" : "");
    };
    xLabel->setText(xLabel->fontMetrics().elidedText(playerText('X', xName), Qt::ElideMiddle, 172));
    oLabel->setText(oLabel->fontMetrics().elidedText(playerText('O', oName), Qt::ElideMiddle, 172));
    if (playing)
        status->setText(mine ? "Ваш ход" : "Ход соперника");
    else if (game.result == "draw")
        status->setText("Ничья");
    else {
        QString result = mine ? "Вы победили" : "Вы проиграли";
        status->setText(result + (game.result == "time" ? " по времени" : ""));
    }
    log(game.board + " " + game.turn + " " + game.result + " " + turnName);
    again->setEnabled(hosting && !playing);
    again->setText(hosting || playing ? "Играть ещё" : "Ждём создателя");
    QString line = game.winningLine();
    for (int i = 0; i < 9; ++i) {
        QChar c = game.board[i];
        cells[i]->setProperty("mark", QString(c));
        cells[i]->setAccessibleName("Клетка " + QString::number(i + 1) + " " + c);
        cells[i]->setEnabled(playing && mine && c == '.');
        QString color = c == 'X' ? "#365df3" : "#e86136";
        QString bg = c == 'X' ? "#e5ebff" : "#ffe7db";
        cells[i]->setStyleSheet(line.contains(QString::number(i))
            ? "background:" + bg + ";border:2px solid " + color : "");
        cells[i]->update();
    }
    progress->setRange(0, limit * 1000);
    if (playing) {
        clock.restart();
        timer.start(100);
        tick();
    } else {
        timer.stop();
        progress->setValue(0);
        countdown->clear();
    }
}

void Window::tick()
{
    int left = qMax(0, limit * 1000 - int(clock.elapsed()));
    countdown->setText(QString::number((left + 999) / 1000) + " с");
    progress->setValue(left);
    if (!hosting && clock.elapsed() > limit * 1000 + 10000) {
        stop("Сервер не отвечает");
    } else if (!left && hosting) {
        game.timeout();
        publish();
    }
}
