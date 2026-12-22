#pragma once
#include <QString>

struct Game {
    QString board = ".........";
    QChar turn = 'X';
    QString result = "playing";

    bool move(int cell, QChar player);
    void timeout();
    QString winningLine() const;
};
