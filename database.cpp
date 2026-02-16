#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QStandardPaths>
#include <QDir>
#include <QApplication>
#include <QDebug>

Database::Database(QObject *parent)
    : QObject(parent)
{
    QString dataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataPath);

    QString dbPath = dataPath + "/pdfcatalog.db";
    qDebug() << "Database path:" << dbPath;

    db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName(dbPath);

    if (!initialize()) {
        qCritical() << "Failed to initialize database:" << db.lastError().text();
    } else {
        qDebug() << "Database initialized successfully";
    }
}

Database::~Database()
{
    if (db.isOpen()) {
        db.close();
    }
}

bool Database::initialize()
{
    qDebug() << "=== Database initialize ===";

    if (!db.open()) {
        qCritical() << "Cannot open database:" << db.lastError().text();
        return false;
    }

    qDebug() << "Database opened successfully";
    createTables();

    // Проверяем, существуют ли таблицы
    QSqlQuery checkQuery(db);
    checkQuery.exec("SELECT name FROM sqlite_master WHERE type='table'");
    qDebug() << "Existing tables:";
    while (checkQuery.next()) {
        qDebug() << "  -" << checkQuery.value(0).toString();
    }

    return true;
}

void Database::createTables()
{
    qDebug() << "=== Creating tables ===";

    QSqlQuery query(db);

    // Create files table with file type
    bool result1 = query.exec("CREATE TABLE IF NOT EXISTS files ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT,"
               "filepath TEXT UNIQUE NOT NULL,"
               "filetype TEXT DEFAULT 'pdf',"
               "indexed_at DATETIME DEFAULT CURRENT_TIMESTAMP"
               ")");

    if (!result1) {
        qCritical() << "Failed to create files table:" << query.lastError().text();
    } else {
        qDebug() << "Files table created/verified successfully";
    }

    // Create content table
    bool result2 = query.exec("CREATE TABLE IF NOT EXISTS content ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT,"
               "file_id INTEGER,"
               "page_number INTEGER,"
               "text_content TEXT,"
               "FOREIGN KEY(file_id) REFERENCES files(id) ON DELETE CASCADE"
               ")");

    if (!result2) {
        qCritical() << "Failed to create content table:" << query.lastError().text();
    } else {
        qDebug() << "Content table created/verified successfully";
    }

    // Create indexes
    query.exec("CREATE INDEX IF NOT EXISTS idx_files_path ON files(filepath)");
    query.exec("CREATE INDEX IF NOT EXISTS idx_content_file ON content(file_id)");
    query.exec("CREATE INDEX IF NOT EXISTS idx_content_text ON content(text_content)");

    qDebug() << "Indexes created/verified";
}

void Database::addFile(const QString &filePath, const QString &content, const QString &fileType)
{
    qDebug() << "=== addFile called ===" << filePath << fileType << "Content length:" << content.length();

    // Проверяем существование таблиц
    QSqlQuery checkQuery(db);
    checkQuery.exec("SELECT name FROM sqlite_master WHERE type='table' AND name='files'");
    if (!checkQuery.next()) {
        qWarning() << "Files table does not exist, creating tables";
        createTables();
    }

    QSqlQuery query(db);

    // Начинаем транзакцию
    if (!db.transaction()) {
        qCritical() << "Failed to start transaction:" << db.lastError().text();
        return;
    }

    try {
        // Вставляем или обновляем файл
        query.prepare("INSERT OR REPLACE INTO files (filepath, filetype) VALUES (?, ?)");
        query.addBindValue(filePath);
        query.addBindValue(fileType.isEmpty() ? "unknown" : fileType);

        qDebug() << "Executing INSERT OR REPLACE with 2 parameters";
        qDebug() << "  Parameter 1 (filepath):" << filePath;
        qDebug() << "  Parameter 2 (filetype):" << (fileType.isEmpty() ? "unknown" : fileType);

        if (!query.exec()) {
            throw QString("Failed to insert file: %1\nQuery: %2\nError: %3")
                .arg(query.lastQuery())
                .arg(query.lastError().text());
        }

        qDebug() << "INSERT OR REPLACE executed successfully";

        // Получаем ID файла
        int fileId = -1;
        query.prepare("SELECT id FROM files WHERE filepath = ?");
        query.addBindValue(filePath);

        qDebug() << "Executing SELECT with 1 parameter";
        qDebug() << "  Parameter 1 (filepath):" << filePath;

        if (query.exec() && query.next()) {
            fileId = query.value(0).toInt();
            qDebug() << "File ID found:" << fileId;
        } else {
            throw QString("Failed to get file ID: %1").arg(query.lastError().text());
        }

        // Удаляем старое содержимое
        query.prepare("DELETE FROM content WHERE file_id = ?");
        query.addBindValue(fileId);

        qDebug() << "Executing DELETE with 1 parameter";
        qDebug() << "  Parameter 1 (file_id):" << fileId;

        if (!query.exec()) {
            throw QString("Failed to delete old content: %1").arg(query.lastError().text());
        }

        qDebug() << "DELETE executed successfully";

        // Вставляем новое содержимое
        if (fileId > 0 && !content.isEmpty()) {
            query.prepare("INSERT INTO content (file_id, page_number, text_content) VALUES (?, ?, ?)");
            query.addBindValue(fileId);
            query.addBindValue(1);  // page_number
            query.addBindValue(content);  // text_content

            qDebug() << "Executing INSERT with 3 parameters";
            qDebug() << "  Parameter 1 (file_id):" << fileId;
            qDebug() << "  Parameter 2 (page_number):" << 1;
            qDebug() << "  Parameter 3 (text_content):" << (content.length() > 100 ? content.left(100) + "..." : content);

            if (!query.exec()) {
                throw QString("Failed to insert content: %1").arg(query.lastError().text());
            }

            qDebug() << "INSERT executed successfully";
        }

        // Коммитим транзакцию
        if (!db.commit()) {
            throw QString("Failed to commit transaction: %1").arg(db.lastError().text());
        }

        qDebug() << "File successfully added to database, ID:" << fileId;

    } catch (const QString &error) {
        qCritical() << "Error in addFile:" << error;
        db.rollback();
    }
}

QList<SearchResult> Database::searchText(const QString &searchText)
{
    QList<SearchResult> results;

    qDebug() << "=== searchText called ===" << searchText;

    if (searchText.trimmed().isEmpty()) {
        qDebug() << "Empty search text";
        return results;
    }

    QSqlQuery query(db);

    query.prepare("SELECT f.filepath, c.page_number, c.text_content, f.filetype "
                  "FROM content c "
                  "JOIN files f ON c.file_id = f.id "
                  "WHERE c.text_content LIKE ? "
                  "ORDER BY f.filepath");

    query.addBindValue("%" + searchText + "%");

    qDebug() << "Executing search with 1 parameter";
    qDebug() << "  Parameter 1 (search text):" << "%" + searchText + "%";

    if (!query.exec()) {
        qCritical() << "Search query failed:" << query.lastError().text();
        return results;
    }

    qDebug() << "Search query executed successfully";

    int count = 0;
    while (query.next()) {
        SearchResult result;
        result.filePath = query.value(0).toString();
        result.pageNumber = query.value(1).toInt();
        result.context = query.value(2).toString();
        result.fileType = query.value(3).toString();
        results.append(result);
        count++;
    }

    qDebug() << "Found" << count << "results";
    return results;
}

int Database::getFileCount()
{
    qDebug() << "=== getFileCount called ===";

    QSqlQuery query(db);
    query.prepare("SELECT COUNT(*) FROM files");

    if (query.exec() && query.next()) {
        int count = query.value(0).toInt();
        qDebug() << "File count:" << count;
        return count;
    }

    qDebug() << "Failed to get file count:" << query.lastError().text();
    return 0;
}

void Database::clearDatabase()
{
    qDebug() << "=== clearDatabase called ===";

    QSqlQuery query(db);

    bool result1 = query.exec("DELETE FROM content");
    bool result2 = query.exec("DELETE FROM files");

    if (!result1 || !result2) {
        qCritical() << "Failed to clear database:" << query.lastError().text();
    } else {
        qDebug() << "Database cleared successfully";
    }

    query.exec("DELETE FROM sqlite_sequence WHERE name='files'");
    query.exec("DELETE FROM sqlite_sequence WHERE name='content'");
}

bool Database::fileExists(const QString &filePath)
{
    QSqlQuery query(db);
    query.prepare("SELECT COUNT(*) FROM files WHERE filepath = ?");
    query.addBindValue(filePath);

    if (query.exec() && query.next()) {
        bool exists = query.value(0).toInt() > 0;
        qDebug() << "File exists check for" << filePath << ":" << exists;
        return exists;
    }

    qDebug() << "File exists check failed:" << query.lastError().text();
    return false;
}
