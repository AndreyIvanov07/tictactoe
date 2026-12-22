#include "window.h"
#include <QApplication>
#include <QStandardPaths>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("TicTacToe");
    app.setStyle("Fusion");

    Window window(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    window.show();
    return app.exec();
}
