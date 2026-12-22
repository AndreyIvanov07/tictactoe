#include "game.h"

// Номера клеток идут слева направо, начиная с нуля.
QString Game::winningLine() const
{
    static const QString lines[] = {
        "012", "345", "678", "036", "147", "258", "048", "246"
    };
    for (const QString &line : lines) {
        QChar a = board[line[0].digitValue()];
        if (a != '.' && a == board[line[1].digitValue()] && a == board[line[2].digitValue()])
            return line;
    }
    return {};
}

bool Game::move(int cell, QChar player)
{
    if (result != "playing" || player != turn || cell < 0 || cell >= 9 || board[cell] != '.')
        return false;

    board[cell] = player;
    if (!winningLine().isEmpty())
        result = "win";
    else if (!board.contains('.'))
        result = "draw";
    else
        turn = turn == 'X' ? 'O' : 'X';
    return true;
}

void Game::timeout()
{
    if (result == "playing") {
        turn = turn == 'X' ? 'O' : 'X';
        result = "time";
    }
}
