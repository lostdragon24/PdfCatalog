#include "pdfmanager.h"
#include "database.h"
#include <QDirIterator>
#include <QFileInfo>
#include <QDebug>
#include <QProcess>

PdfManager::PdfManager(Database *db, QObject *parent)
    : QObject(parent), database(db)
{
}

void PdfManager::indexDirectory(const QString &directoryPath)
{
    QDirIterator it(directoryPath, QStringList() << "*.pdf" << "*.PDF", QDir::Files, QDirIterator::Subdirectories);

    int fileCount = 0;
    while (it.hasNext()) {
        QString filePath = it.next();
        processFile(filePath);
        fileCount++;
        qDebug() << "Indexed file:" << filePath;
    }

    qDebug() << "Total files indexed:" << fileCount;
}

void PdfManager::processFile(const QString &filePath)
{
    if (database->fileExists(filePath)) {
        qDebug() << "File already indexed, skipping:" << filePath;
        return; // Already indexed
    }

    qDebug() << "Processing file:" << filePath;
    QString text = extractText(filePath);
    if (!text.isEmpty() && !text.startsWith("Error")) {
        database->addFile(filePath, text);
        qDebug() << "Successfully indexed:" << filePath;
    } else {
        qDebug() << "Failed to extract text from:" << filePath << "Error:" << text;
    }
}

QString PdfManager::extractText(const QString &filePath)
{
    // Используем pdftotext команду
    QProcess process;
    process.start("pdftotext", QStringList() << "-layout" << filePath << "-");
    process.waitForFinished(20000); // 20 секунд таймаут

    if (process.exitCode() == 0) {
        QString output = process.readAllStandardOutput();
        if (!output.trimmed().isEmpty()) {
            return output;
        } else {
            return QString("No text content found in %1").arg(filePath);
        }
    } else {
        QString error = process.readAllStandardError();
        qDebug() << "pdftotext error for" << filePath << ":" << error;
        return QString("Error extracting text from %1: %2").arg(filePath).arg(error);
    }
}
