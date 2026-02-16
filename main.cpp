#include <QApplication>
#include <QDebug>
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    qDebug() << "Starting PDF Catalog application";

    QApplication app(argc, argv);

    app.setApplicationName("PDF Catalog");
    app.setApplicationVersion("1.0");
    app.setOrganizationName("Squee&Dragon");

    qDebug() << "Creating main window";
    MainWindow window;
    window.show();

    qDebug() << "Application started";
    int result = app.exec();
    qDebug() << "Application finished with code:" << result;

    return result;
}
