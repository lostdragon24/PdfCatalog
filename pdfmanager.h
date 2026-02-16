#ifndef PDFMANAGER_H
#define PDFMANAGER_H

#include <QObject>
#include <QString>

class Database;

class PdfManager : public QObject
{
    Q_OBJECT

public:
    explicit PdfManager(Database *db, QObject *parent = nullptr);

    void indexDirectory(const QString &directoryPath);
    QString extractText(const QString &filePath);

private:
    Database *database;
    void processFile(const QString &filePath);
};

#endif // PDFMANAGER_H
