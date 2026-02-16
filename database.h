#ifndef DATABASE_H
#define DATABASE_H

#include <QObject>
#include <QSqlDatabase>
#include <QList>
#include <QString>

struct SearchResult {
    QString filePath;
    int pageNumber;
    QString context;
    QString fileType;  // Добавлен тип файла
};

class Database : public QObject
{
    Q_OBJECT

public:
    explicit Database(QObject *parent = nullptr);
    ~Database();

    bool initialize();
    void addFile(const QString &filePath, const QString &content, const QString &fileType = "pdf");
    QList<SearchResult> searchText(const QString &searchText);
    int getFileCount();
    void clearDatabase();
    bool fileExists(const QString &filePath);

private:
    QSqlDatabase db;
    void createTables();
};

#endif // DATABASE_H
