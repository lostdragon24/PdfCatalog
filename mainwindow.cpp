#include "mainwindow.h"
#include "pdfmanager.h"
#include "database.h"
#include "compressdialog.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QTreeWidgetItem>
#include <QListWidgetItem>
#include <QThread>
#include <QTimer>
#include <QCloseEvent>
#include <QStandardPaths>
#include <QProcess>
#include <QMenu>
#include <QDesktopServices>
#include <QUrl>
#include <QClipboard>
#include <QSettings>
#include <QMessageBox>
#include <QFileDialog>
#include <QWebEngineView>
#include <QWebEngineSettings>
#include <QWebEnginePage>
#include <QTextDocument>
#include <QTextCursor>
#include <QMimeDatabase>
#include <QMimeType>
#include <QDateTime>
#include <QFile>
#include <QTextStream>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , tesseractAvailable(false)
{
    ui->setupUi(this);

    database = new Database(this);
    pdfManager = new PdfManager(database, this);

    // Проверяем доступность Tesseract
    checkAndSetupOcr();

    // Создаем и настраиваем WebEngineView
    webView = new QWebEngineView(ui->pdfViewerWidget);
    ui->pdfViewerLayout->addWidget(webView);

    // Настройка WebEngine для работы с PDF
    webView->settings()->setAttribute(QWebEngineSettings::PluginsEnabled, true);
    webView->settings()->setAttribute(QWebEngineSettings::PdfViewerEnabled, true);

    // Начальное сообщение в PDF viewer
    webView->setHtml(
        "<html>"
        "<head><style>"
        "body { font-family: Arial, sans-serif; text-align: center; margin-top: 50px; background-color: #f0f0f0; }"
        "h3 { color: #333; }"
        "p { color: #666; }"
        "</style></head>"
        "<body>"
        "<h3>Просмотрщик документов</h3>"
        "<p>Выберите файл для просмотра</p>"
        "</body>"
        "</html>"
    );

    // Начальное сообщение в текстовом предпросмотре
    ui->textPreview->setPlainText("Выберите файл для текстового предпросмотра");

    // Скрываем прогресс бар по умолчанию
    ui->progressBar->setVisible(false);

    // Устанавливаем контекстное меню для списка результатов поиска
    ui->searchResults->setContextMenuPolicy(Qt::CustomContextMenu);

    // Настройка размеров сплиттеров
    QTimer::singleShot(100, [this]() {
        // Основной сплиттер: 30% - 70%
        QList<int> mainSizes;
        mainSizes << width() * 0.3 << width() * 0.7;
        ui->mainSplitter->setSizes(mainSizes);

        // Сплиттер предпросмотра: 80% - 20%
        QList<int> previewSizes;
        previewSizes << height() * 0.8 << height() * 0.2;
        ui->previewSplitter->setSizes(previewSizes);
    });

    setupConnections();
    loadSettings();
    updateStatus();
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::setupConnections()
{
    connect(ui->browseButton, &QPushButton::clicked, this, &MainWindow::selectDirectory);
    connect(ui->actionBrowse, &QAction::triggered, this, &MainWindow::selectDirectory);
    connect(ui->indexButton, &QPushButton::clicked, this, &MainWindow::indexFiles);
    connect(ui->actionIndex, &QAction::triggered, this, &MainWindow::indexFiles);
    connect(ui->searchButton, &QPushButton::clicked, this, &MainWindow::search);
    connect(ui->searchInput, &QLineEdit::returnPressed, this, &MainWindow::search);
    connect(ui->fileTree, &QTreeWidget::itemDoubleClicked, this, &MainWindow::showFileContent);

    connect(ui->searchResults, &QListWidget::itemDoubleClicked, [this](QListWidgetItem *item) {
        if (item) {
            QString filePath = item->data(Qt::UserRole).toString();
            if (!filePath.isEmpty()) {
                QFileInfo fileInfo(filePath);
                QString suffix = fileInfo.suffix().toLower();
                if (suffix == "pdf") {
                    showPdfPreview(filePath);
                } else {
                    showTextPreview(filePath);
                }
            }
        }
    });

    connect(ui->searchResults, &QListWidget::customContextMenuRequested,
            this, &MainWindow::showSearchResultContextMenu);

    connect(ui->actionExit, &QAction::triggered, this, &QMainWindow::close);
    connect(ui->actionClearDatabase, &QAction::triggered, this, &MainWindow::clearDatabase);
    connect(ui->actionAbout, &QAction::triggered, this, &MainWindow::about);
    connect(ui->actionAboutQt, &QAction::triggered, this, &MainWindow::aboutQt);
}

void MainWindow::selectDirectory()
{
    QString dir = QFileDialog::getExistingDirectory(this, "Выберите каталог", currentDirectory);
    if (!dir.isEmpty()) {
        currentDirectory = dir;
        statusBar()->showMessage(QString("Выбран каталог: %1").arg(dir));

        // Очищаем и заполняем дерево файлов
        ui->fileTree->clear();

        QDir directory(dir);
        QTreeWidgetItem *rootItem = new QTreeWidgetItem(ui->fileTree);
        rootItem->setText(0, QFileInfo(dir).fileName());
        rootItem->setData(0, Qt::UserRole, dir);

        // Рекурсивно сканируем все поддерживаемые файлы
        addFilesToTree(directory, rootItem);

        ui->fileTree->expandAll();
        ui->fileTree->resizeColumnToContents(0);
    }
}

void MainWindow::addFilesToTree(const QDir &dir, QTreeWidgetItem *parentItem)
{
    QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::DirsFirst);

    int supportedFileCount = 0;

    for (const QFileInfo &entryInfo : entries) {
        if (entryInfo.isDir()) {
            QTreeWidgetItem *dirItem = new QTreeWidgetItem(parentItem);
            dirItem->setText(0, entryInfo.fileName());
            dirItem->setData(0, Qt::UserRole, entryInfo.absoluteFilePath());
            QDir subDir(entryInfo.absoluteFilePath());
            addFilesToTree(subDir, dirItem);
        } else if (isSupportedFormat(entryInfo.fileName())) {
            QTreeWidgetItem *fileItem = new QTreeWidgetItem(parentItem);
            fileItem->setText(0, entryInfo.fileName());
            fileItem->setData(0, Qt::UserRole, entryInfo.absoluteFilePath());
            supportedFileCount++;
        }
    }
}

bool MainWindow::isSupportedFormat(const QString &fileName)
{
    QString suffix = QFileInfo(fileName).suffix().toLower();
    QStringList supportedFormats = {"pdf", "txt", "doc", "docx", "xls", "xlsx", "odt", "ods"};
    return supportedFormats.contains(suffix);
}

int MainWindow::countFiles(const QDir &dir)
{
    int count = 0;
    QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);

    for (const QFileInfo &entryInfo : entries) {
        if (entryInfo.isDir()) {
            QDir subDir(entryInfo.absoluteFilePath());
            count += countFiles(subDir);
        } else if (isSupportedFormat(entryInfo.fileName())) {
            count++;
        }
    }

    return count;
}

void MainWindow::indexFiles()
{
    if (currentDirectory.isEmpty()) {
        QMessageBox::warning(this, "Предупреждение", "Сначала выберите каталог.");
        return;
    }

    QDir directory(currentDirectory);
    int fileCount = countFiles(directory);

    if (fileCount == 0) {
        QMessageBox::information(this, "Информация", "В выбранном каталоге не найдено поддерживаемых файлов.");
        return;
    }

    QMessageBox::StandardButton reply = QMessageBox::question(this, "Подтверждение",
        QString("Найдено %1 поддерживаемых файлов. Хотите их проиндексировать?").arg(fileCount),
        QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::Yes) {
        ui->progressBar->setVisible(true);
        ui->progressBar->setRange(0, 0);
        statusBar()->showMessage("Индексирование файлов...");

        QTimer::singleShot(100, [this]() {
            indexDirectoryRecursively(currentDirectory);
            ui->progressBar->setVisible(false);
            updateStatus();
            QMessageBox::information(this, "Готово", "Индексирование завершено успешно!");
        });
    }
}

void MainWindow::indexDirectoryRecursively(const QString &directoryPath)
{
    QDir directory(directoryPath);
    QFileInfoList entries = directory.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);

    for (const QFileInfo &entryInfo : entries) {
        if (entryInfo.isDir()) {
            indexDirectoryRecursively(entryInfo.absoluteFilePath());
        } else if (isSupportedFormat(entryInfo.fileName())) {
            processFile(entryInfo.absoluteFilePath());
        }
    }
}

// Добавляем проверку в processFile
void MainWindow::processFile(const QString &filePath)
{
    // Проверяем существование файла
    if (!QFile::exists(filePath)) {
        qDebug() << "Файл не существует, пропускаем:" << filePath;
        return;
    }

    // Пропускаем временные файлы Office
    QFileInfo fileInfo(filePath);
    if (fileInfo.fileName().startsWith("~$")) {
        qDebug() << "Временный файл Office, пропущен:" << filePath;
        return;
    }

    if (database->fileExists(filePath)) {
        qDebug() << "Файл уже проиндексирован, пропускаем:" << filePath;
        return;
    }

    qDebug() << "Индексируем файл:" << filePath;
    QString text = extractTextFromFile(filePath);

    // Проверяем, является ли результат ошибкой
    bool isSuccessful = !text.isEmpty() &&
                       !text.startsWith("Не удалось извлечь текст") &&
                       !text.startsWith("Ошибка чтения файла") &&
                       !text.startsWith("Неподдерживаемый формат файла") &&
                       !text.startsWith("Файл не существует") &&
                       !text.startsWith("Временный файл Office") &&
                       !text.startsWith("Таймаут");

    if (isSuccessful) {
        QString fileType = fileInfo.suffix().toLower();
        qDebug() << "Успешно извлечен текст из файла:" << filePath << "Тип:" << fileType << "Размер текста:" << text.length();
        database->addFile(filePath, text, fileType);
    } else {
        qDebug() << "Не удалось проиндексировать файл:" << filePath << "Причина:" << text;
        // Не добавляем файлы с ошибками в базу данных
    }
}


QString MainWindow::extractTextFromFile(const QString &filePath)
{
    QFileInfo fileInfo(filePath);
    QString suffix = fileInfo.suffix().toLower();

    if (suffix == "pdf") {
        return pdfManager->extractText(filePath);
    } else if (suffix == "txt") {
        return extractTextFromTxt(filePath);
    } else if (suffix == "doc") {
        return extractTextFromDoc(filePath);
    } else if (suffix == "docx") {
        return extractTextFromDocx(filePath);
    } else if (suffix == "xls") {
        return extractTextFromXls(filePath);
    } else if (suffix == "xlsx") {
        return extractTextFromXlsx(filePath);
    } else if (suffix == "odt") {
        return extractTextFromOdt(filePath);
    } else if (suffix == "ods") {
        return extractTextFromOds(filePath);
    }

    return QString("Неподдерживаемый формат файла: %1").arg(suffix);
}

QString MainWindow::extractTextFromTxt(const QString &filePath)
{
    QFile file(filePath);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream stream(&file);
        // Для Qt 6 используем setEncoding вместо setCodec
        #if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        stream.setEncoding(QStringConverter::Utf8);
        #else
        stream.setCodec("UTF-8");
        #endif
        QString content = stream.readAll();
        file.close();
        return content;
    }
    return QString("Ошибка чтения файла: %1").arg(filePath);
}

QString MainWindow::extractTextFromDoc(const QString &filePath)
{
    // Проверяем наличие antiword
    QProcess checkProcess;
    checkProcess.start("which", QStringList() << "antiword");
    if (checkProcess.waitForFinished(3000) && checkProcess.exitCode() == 0) {
        QProcess process;
        process.start("antiword", QStringList() << filePath);
        if (process.waitForFinished(10000) && process.exitCode() == 0) {
            return QString::fromLocal8Bit(process.readAllStandardOutput());
        }
    }

    // Проверяем наличие unoconv
    checkProcess.start("which", QStringList() << "unoconv");
    if (checkProcess.waitForFinished(3000) && checkProcess.exitCode() == 0) {
        QString tempTxt = QDir::tempPath() + "/temp_" + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".txt";
        QProcess process;
        process.start("unoconv", QStringList() << "-f" << "txt" << "-o" << tempTxt << filePath);
        if (process.waitForFinished(15000) && process.exitCode() == 0) {
            QFile tempFile(tempTxt);
            if (tempFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                QString content = QString::fromLocal8Bit(tempFile.readAll());
                tempFile.close();
                QFile::remove(tempTxt);
                return content;
            }
            QFile::remove(tempTxt);
        }
    }

    return QString("Не удалось извлечь текст из DOC файла. Установите antiword или unoconv.");
}

QString MainWindow::extractTextFromXls(const QString &filePath)
{
    // Проверяем наличие xlscat
    QProcess checkProcess;
    checkProcess.start("which", QStringList() << "xlscat");
    if (checkProcess.waitForFinished(3000) && checkProcess.exitCode() == 0) {
        QProcess process;
        process.start("xlscat", QStringList() << filePath);
        if (process.waitForFinished(10000) && process.exitCode() == 0) {
            return QString::fromLocal8Bit(process.readAllStandardOutput());
        }
    }

    // Проверяем наличие unoconv
    checkProcess.start("which", QStringList() << "unoconv");
    if (checkProcess.waitForFinished(3000) && checkProcess.exitCode() == 0) {
        QString tempCsv = QDir::tempPath() + "/temp_" + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".csv";
        QProcess process;
        process.start("unoconv", QStringList() << "-f" << "csv" << "-o" << tempCsv << filePath);
        if (process.waitForFinished(15000) && process.exitCode() == 0) {
            QFile tempFile(tempCsv);
            if (tempFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                QString content = QString::fromLocal8Bit(tempFile.readAll());
                tempFile.close();
                QFile::remove(tempCsv);
                return content;
            }
            QFile::remove(tempCsv);
        }
    }

    return QString("Не удалось извлечь текст из XLS файла. Установите xlscat или unoconv.");
}

QString MainWindow::extractTextFromXlsx(const QString &filePath)
{
    // Проверяем существование файла
    if (!QFile::exists(filePath)) {
        return QString("Файл не существует: %1").arg(filePath);
    }

    // Пропускаем временные файлы Office
    QFileInfo fileInfo(filePath);
    if (fileInfo.fileName().startsWith("~$")) {
        return QString("Временный файл Office, пропущен: %1").arg(filePath);
    }

    // Проверяем размер файла
    qint64 fileSize = fileInfo.size();
    if (fileSize > 50 * 1024 * 1024) {  // 50 MB
        return QString("Файл слишком большой для обработки (%1 MB)").arg(fileSize / (1024 * 1024));
    }

    // Проверяем наличие unoconv
    QProcess checkProcess;
    checkProcess.start("which", QStringList() << "unoconv");
    if (checkProcess.waitForFinished(5000) && checkProcess.exitCode() == 0) {
        qDebug() << "Using unoconv for XLSX:" << filePath;

        QString tempCsv = QDir::tempPath() + "/temp_" + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".csv";

        QProcess *process = new QProcess(this);
        process->setProcessChannelMode(QProcess::MergedChannels);

        // Увеличиваем таймаут для больших файлов
        int timeout = fileSize > 5 * 1024 * 1024 ? 60000 : 30000;  // 60 сек для файлов > 5MB

        process->start("unoconv", QStringList() << "-f" << "csv" << "-o" << tempCsv << filePath);

        if (process->waitForFinished(timeout)) {
            if (process->exitCode() == 0) {
                QFile tempFile(tempCsv);
                if (tempFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    QString content = QString::fromLocal8Bit(tempFile.readAll());
                    tempFile.close();
                    QFile::remove(tempCsv);
                    delete process;
                    return content;
                } else {
                    QFile::remove(tempCsv);
                    delete process;
                    return QString("Не удалось прочитать временный CSV файл");
                }
            } else {
                QFile::remove(tempCsv);
                QString errorOutput = QString::fromLocal8Bit(process->readAllStandardError());
                delete process;
                return QString("Ошибка unoconv: %1").arg(errorOutput);
            }
        } else {
            process->kill();
            QFile::remove(tempCsv);
            delete process;
            return QString("Таймаут unoconv (более %1 секунд)").arg(timeout / 1000);
        }
    }

    return QString("Не удалось извлечь текст из XLSX файла. Установите unoconv.");
}

// Исправляем все остальные методы аналогично
QString MainWindow::extractTextFromDocx(const QString &filePath)
{
    // Проверяем существование файла
    if (!QFile::exists(filePath)) {
        return QString("Файл не существует: %1").arg(filePath);
    }

    // Пропускаем временные файлы Office
    QFileInfo fileInfo(filePath);
    if (fileInfo.fileName().startsWith("~$")) {
        return QString("Временный файл Office, пропущен: %1").arg(filePath);
    }

    // Проверяем размер файла (слишком большие файлы могут вызывать таймаут)
    qint64 fileSize = fileInfo.size();
    if (fileSize > 50 * 1024 * 1024) {  // 50 MB
        return QString("Файл слишком большой для обработки (%1 MB)").arg(fileSize / (1024 * 1024));
    }

    // Проверяем наличие docx2txt
    QProcess checkProcess;
    checkProcess.start("which", QStringList() << "docx2txt");
    if (checkProcess.waitForFinished(5000) && checkProcess.exitCode() == 0) {
        qDebug() << "Using docx2txt for:" << filePath;

        QProcess *process = new QProcess(this);
        process->setProcessChannelMode(QProcess::MergedChannels);

        // Создаем временный файл для вывода
        QString tempOutput = QDir::tempPath() + "/docx_output_" + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".txt";

        process->start("docx2txt", QStringList() << filePath << tempOutput);

        if (process->waitForFinished(20000)) {  // 20 секунд таймаут
            if (process->exitCode() == 0) {
                QFile tempFile(tempOutput);
                if (tempFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    QString content = QString::fromLocal8Bit(tempFile.readAll());
                    tempFile.close();
                    QFile::remove(tempOutput);
                    delete process;
                    return content;
                } else {
                    QFile::remove(tempOutput);
                    delete process;
                    return QString("Не удалось прочитать временный файл docx2txt");
                }
            } else {
                QFile::remove(tempOutput);
                QString errorOutput = QString::fromLocal8Bit(process->readAll());
                delete process;
                return QString("Ошибка docx2txt: %1").arg(errorOutput);
            }
        } else {
            process->kill();
            QFile::remove(tempOutput);
            delete process;
            return QString("Таймаут docx2txt (более 20 секунд)");
        }
    }

    // Проверяем наличие unoconv как альтернативу
    checkProcess.start("which", QStringList() << "unoconv");
    if (checkProcess.waitForFinished(5000) && checkProcess.exitCode() == 0) {
        qDebug() << "Using unoconv for:" << filePath;

        QString tempTxt = QDir::tempPath() + "/temp_" + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".txt";

        QProcess *process = new QProcess(this);
        process->setProcessChannelMode(QProcess::MergedChannels);

        // Увеличиваем таймаут для больших файлов
        int timeout = fileSize > 10 * 1024 * 1024 ? 60000 : 30000;  // 60 сек для файлов > 10MB

        process->start("unoconv", QStringList() << "-f" << "txt" << "-o" << tempTxt << filePath);

        if (process->waitForFinished(timeout)) {
            if (process->exitCode() == 0) {
                QFile tempFile(tempTxt);
                if (tempFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    QString content = QString::fromLocal8Bit(tempFile.readAll());
                    tempFile.close();
                    QFile::remove(tempTxt);
                    delete process;
                    return content;
                } else {
                    QFile::remove(tempTxt);
                    delete process;
                    return QString("Не удалось прочитать временный файл unoconv");
                }
            } else {
                QFile::remove(tempTxt);
                QString errorOutput = QString::fromLocal8Bit(process->readAllStandardError());
                delete process;
                return QString("Ошибка unoconv: %1").arg(errorOutput);
            }
        } else {
            process->kill();
            QFile::remove(tempTxt);
            delete process;
            return QString("Таймаут unoconv (более %1 секунд)").arg(timeout / 1000);
        }
    }

    return QString("Не удалось извлечь текст из DOCX файла. Установите docx2txt или unoconv.");
}

QString MainWindow::extractTextFromOdt(const QString &filePath)
{
    // Проверяем наличие odt2txt
    QProcess checkProcess;
    checkProcess.start("which", QStringList() << "odt2txt");
    if (checkProcess.waitForFinished(3000) && checkProcess.exitCode() == 0) {
        QProcess process;
        process.start("odt2txt", QStringList() << filePath);
        if (process.waitForFinished(10000) && process.exitCode() == 0) {
            return QString::fromLocal8Bit(process.readAllStandardOutput());
        }
    }

    // Проверяем наличие unoconv
    checkProcess.start("which", QStringList() << "unoconv");
    if (checkProcess.waitForFinished(3000) && checkProcess.exitCode() == 0) {
        QString tempTxt = QDir::tempPath() + "/temp_" + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".txt";
        QProcess process;
        process.start("unoconv", QStringList() << "-f" << "txt" << "-o" << tempTxt << filePath);
        if (process.waitForFinished(15000) && process.exitCode() == 0) {
            QFile tempFile(tempTxt);
            if (tempFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                QString content = QString::fromLocal8Bit(tempFile.readAll());
                tempFile.close();
                QFile::remove(tempTxt);
                return content;
            }
            QFile::remove(tempTxt);
        }
    }

    return QString("Не удалось извлечь текст из ODT файла. Установите odt2txt или unoconv.");
}

QString MainWindow::extractTextFromOds(const QString &filePath)
{
    // Проверяем наличие unoconv
    QProcess checkProcess;
    checkProcess.start("which", QStringList() << "unoconv");
    if (checkProcess.waitForFinished(3000) && checkProcess.exitCode() == 0) {
        QString tempCsv = QDir::tempPath() + "/temp_" + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".csv";
        QProcess process;
        process.start("unoconv", QStringList() << "-f" << "csv" << "-o" << tempCsv << filePath);
        if (process.waitForFinished(15000) && process.exitCode() == 0) {
            QFile tempFile(tempCsv);
            if (tempFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                QString content = QString::fromLocal8Bit(tempFile.readAll());
                tempFile.close();
                QFile::remove(tempCsv);
                return content;
            }
            QFile::remove(tempCsv);
        }
    }

    return QString("Не удалось извлечь текст из ODS файла. Установите unoconv.");
}

void MainWindow::search()
{
    QString searchText = ui->searchInput->text().trimmed();
    if (searchText.isEmpty()) {
        QMessageBox::warning(this, "Предупреждение", "Введите текст для поиска.");
        return;
    }

    // Сохраняем последний поисковый запрос
    lastSearchText = searchText;

    statusBar()->showMessage("Поиск...");
    QApplication::processEvents();

    ui->searchResults->clear();
    QList<SearchResult> results = database->searchText(searchText);

    for (const SearchResult &result : results) {
        QString itemText = QFileInfo(result.filePath).fileName();
        QString typeInfo = result.fileType.isEmpty() ? "" : QString(" [%1]").arg(result.fileType.toUpper());

        QListWidgetItem *item = new QListWidgetItem;
        item->setText(QString("%1%2 (найдено)").arg(itemText).arg(typeInfo));
        item->setData(Qt::UserRole, result.filePath);
        ui->searchResults->addItem(item);
    }

    statusBar()->showMessage(QString("Найдено %1 результатов для '%2'").arg(results.size()).arg(searchText));

    if (results.isEmpty()) {
        QMessageBox::information(this, "Результаты поиска",
            QString("Совпадений для '%1' не найдено.").arg(searchText));
    } else {
        // Автоматически показываем первый результат с подсветкой
        if (ui->searchResults->count() > 0) {
            ui->searchResults->setCurrentRow(0);
            QListWidgetItem *firstItem = ui->searchResults->item(0);
            if (firstItem) {
                QString filePath = firstItem->data(Qt::UserRole).toString();
                QFileInfo fileInfo(filePath);
                QString suffix = fileInfo.suffix().toLower();
                if (suffix == "pdf") {
                    showPdfPreview(filePath);
                } else {
                    showTextPreview(filePath);
                }
            }
        }
    }
}

void MainWindow::showFileContent(QTreeWidgetItem *item, int column)
{
    QString filePath = item->data(0, Qt::UserRole).toString();
    QFileInfo fileInfo(filePath);
    QString suffix = fileInfo.suffix().toLower();

    if (suffix == "pdf") {
        showPdfPreview(filePath);
    } else {
        // Для других форматов показываем только текстовый предпросмотр
        // и очищаем PDF просмотрщик
        showTextPreview(filePath);
    }
}

void MainWindow::showPdfPreview(const QString &filePath)
{
    currentPdfFile = filePath;

    if (filePath.isEmpty() || !filePath.endsWith(".pdf", Qt::CaseInsensitive)) {
        return;
    }

    statusBar()->showMessage(QString("Загрузка PDF: %1").arg(filePath));
    QApplication::processEvents();

    if (!QFile::exists(filePath)) {
        webView->setHtml(
            QString("<html><body><h3>Ошибка</h3><p>Файл не найден:<br>%1</p></body></html>")
            .arg(filePath));
        ui->textPreview->setPlainText(QString("Ошибка: Файл не найден\n%1").arg(filePath));
        statusBar()->showMessage(QString("Файл не найден: %1").arg(filePath), 3000);
        return;
    }

    // Загружаем PDF в WebEngine
    QUrl fileUrl = QUrl::fromLocalFile(filePath);
    webView->load(fileUrl);

    // Показываем текстовый предпросмотр
    showTextPreview(filePath);

    // Если есть последний поисковый запрос, подсвечиваем его
    if (!lastSearchText.isEmpty()) {
        QTimer::singleShot(1000, [this]() {
            highlightTextInPreview(lastSearchText);
        });
    }

    statusBar()->showMessage(QString("Показан PDF: %1").arg(filePath), 3000);
}

void MainWindow::showTextPreview(const QString &filePath)
{
    if (filePath.isEmpty()) {
        return;
    }

    // Очищаем PDF просмотрщик при выборе не-PDF файлов
    QFileInfo fileInfo(filePath);
    QString suffix = fileInfo.suffix().toLower();
    if (suffix != "pdf") {
        webView->setHtml(
            "<html>"
            "<head><style>"
            "body { font-family: Arial, sans-serif; text-align: center; margin-top: 50px; background-color: #f0f0f0; }"
            "h3 { color: #333; }"
            "p { color: #666; }"
            "</style></head>"
            "<body>"
            "<h3>PDF Просмотрщик</h3>"
            "<p>Выберите PDF файл для просмотра</p>"
            "</body>"
            "</html>"
        );
    }

    QString text = extractTextFromFile(filePath);
    if (!text.isEmpty()) {
        ui->textPreview->setPlainText(QString("=== %1 ===\n\n%2")
                                    .arg(QFileInfo(filePath).fileName())
                                    .arg(text));

        // Если есть активный поисковый запрос, подсвечиваем найденный текст
        if (!lastSearchText.isEmpty() && text.contains(lastSearchText, Qt::CaseInsensitive)) {
            QTimer::singleShot(50, [this]() {
                highlightTextInPreview(lastSearchText);
            });
        }
    } else {
        ui->textPreview->setPlainText(QString("Не удалось извлечь текст из файла:\n%1")
                                    .arg(filePath));
    }
}

void MainWindow::highlightTextInPreview(const QString &searchText)
{
    if (searchText.isEmpty()) return;

    // Получаем текущий текст
    QString text = ui->textPreview->toPlainText();
    if (text.isEmpty()) return;

    // Используем QTextEdit для подсветки
    QTextDocument *document = ui->textPreview->document();

    QTextCharFormat highlightFormat;
    highlightFormat.setBackground(QBrush(Qt::yellow));
    highlightFormat.setForeground(QBrush(Qt::black));

    // Очищаем предыдущие форматирования
    QTextCursor clearCursor(document);
    clearCursor.select(QTextCursor::Document);
    QTextCharFormat normalFormat;
    normalFormat.setBackground(QBrush());
    normalFormat.setForeground(QBrush());
    clearCursor.setCharFormat(normalFormat);

    int highlightCount = 0;
    int firstMatchPos = -1;

    // Подсвечиваем все совпадения
    QTextCursor highlightCursor(document);

    while (!highlightCursor.isNull() && !highlightCursor.atEnd()) {
        highlightCursor = document->find(searchText, highlightCursor);

        if (!highlightCursor.isNull()) {
            if (firstMatchPos == -1) {
                firstMatchPos = highlightCursor.position();
            }
            highlightCursor.mergeCharFormat(highlightFormat);
            highlightCount++;
        }
    }

    // Прокручиваем к первому совпадению
    if (firstMatchPos != -1) {
        QTextCursor cursor(document);
        cursor.setPosition(firstMatchPos);
        ui->textPreview->setTextCursor(cursor);
        ui->textPreview->ensureCursorVisible();
    }

    statusBar()->showMessage(QString("Найдено %1 совпадений для '%2'").arg(highlightCount).arg(searchText), 3000);
}

void MainWindow::clearDatabase()
{
    QMessageBox::StandardButton reply = QMessageBox::question(this, "Подтверждение",
        "Вы уверены, что хотите очистить базу данных?\nЭто удалит все проиндексированные файлы и данные поиска.",
        QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::Yes) {
        database->clearDatabase();
        updateStatus();
        ui->searchResults->clear();
        webView->setHtml(
            "<html>"
            "<head><style>"
            "body { font-family: Arial, sans-serif; text-align: center; margin-top: 50px; background-color: #f0f0f0; }"
            "h3 { color: #333; }"
            "p { color: #666; }"
            "</style></head>"
            "<body>"
            "<h3>Просмотрщик документов</h3>"
            "<p>База данных очищена<br>Выберите файл для просмотра</p>"
            "</body>"
            "</html>"
        );
        ui->textPreview->setPlainText("База данных очищена. Выберите файл для предпросмотра.");
        currentPdfFile.clear();
        statusBar()->showMessage("База данных очищена");
        QMessageBox::information(this, "Готово", "База данных успешно очищена!");
    }
}

void MainWindow::openFileExternally()
{
    QListWidgetItem *currentItem = ui->searchResults->currentItem();
    if (currentItem) {
        QString filePath = currentItem->data(Qt::UserRole).toString();
        if (!filePath.isEmpty()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
        }
    }
}

void MainWindow::showSearchResultContextMenu(const QPoint &pos)
{
    QListWidgetItem *item = ui->searchResults->itemAt(pos);
    if (item) {
        QMenu contextMenu;

        QAction *openFileAction = contextMenu.addAction("Открыть файл");
        QAction *openFolderAction = contextMenu.addAction("Открыть путь к файлу");

        // OCR только для PDF файлов
        QString filePath = item->data(Qt::UserRole).toString();
        QFileInfo fileInfo(filePath);
        QString suffix = fileInfo.suffix().toLower();

        QAction *compressAction = nullptr;
        QAction *ocrAction = nullptr;
        if (suffix == "pdf") {
            compressAction = contextMenu.addAction("Сжать PDF файл");
            if (tesseractAvailable) {
                ocrAction = contextMenu.addAction("OCR распознавание");
            }
        }

        QAction *showContentAction = contextMenu.addAction("Показать содержимое");
        QAction *copyPathAction = contextMenu.addAction("Копировать путь к файлу");

        QAction *selectedAction = contextMenu.exec(ui->searchResults->mapToGlobal(pos));

        if (selectedAction == openFileAction) {
            if (!filePath.isEmpty()) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
            }
        } else if (selectedAction == openFolderAction) {
            if (!filePath.isEmpty()) {
                QString folderPath = fileInfo.absolutePath();
                QDesktopServices::openUrl(QUrl::fromLocalFile(folderPath));
            }
        } else if (selectedAction == compressAction && compressAction) {
            compressPdf();
        } else if (selectedAction == ocrAction && ocrAction) {
            ocrPdf();
        } else if (selectedAction == showContentAction) {
            if (!filePath.isEmpty()) {
                QFileInfo fileInfo(filePath);
                QString suffix = fileInfo.suffix().toLower();
                if (suffix == "pdf") {
                    showPdfPreview(filePath);
                } else {
                    showTextPreview(filePath);
                }
            }
        } else if (selectedAction == copyPathAction) {
            if (!filePath.isEmpty()) {
                QClipboard *clipboard = QApplication::clipboard();
                clipboard->setText(filePath);
                statusBar()->showMessage("Путь к файлу скопирован в буфер обмена");
            }
        }
    }
}

void MainWindow::compressPdf()
{
    QListWidgetItem *currentItem = ui->searchResults->currentItem();
    if (!currentItem) {
        QMessageBox::warning(this, "Предупреждение", "Выберите файл для сжатия.");
        return;
    }

    QString filePath = currentItem->data(Qt::UserRole).toString();
    if (filePath.isEmpty() || !filePath.endsWith(".pdf", Qt::CaseInsensitive)) {
        QMessageBox::warning(this, "Предупреждение", "Выбранный файл не является PDF.");
        return;
    }

    // Создаем диалог сжатия
    CompressDialog dialog(filePath, this);
    if (dialog.exec() == QDialog::Accepted) {
        QString outputPath = dialog.getOutputPath();
        int dpi = dialog.getDpi();
        bool grayscale = dialog.getGrayscale();

        if (outputPath.isEmpty()) {
            QMessageBox::warning(this, "Предупреждение", "Укажите путь для сохранения сжатого файла.");
            return;
        }

        // Выполняем сжатие
        statusBar()->showMessage("Сжатие PDF файла...");
        QApplication::processEvents();

        if (compressPdfFile(filePath, outputPath, dpi, grayscale)) {
            // Обновляем информацию после сжатия
            QFileInfo compressedInfo(outputPath);
            if (compressedInfo.exists()) {
                QFileInfo originalInfo(filePath);
                qint64 originalSize = originalInfo.size();
                qint64 compressedSize = compressedInfo.size();
                qint64 savedSize = originalSize - compressedSize;
                double compressionRatio = originalSize > 0 ? (double)savedSize / originalSize * 100 : 0;

                statusBar()->showMessage("Файл успешно сжат и сохранен: " + outputPath, 3000);
                QMessageBox::information(this, "Готово",
                    QString("PDF файл успешно сжат и сохранен:\n%1\n\n"
                            "Исходный размер: %2\n"
                            "Сжатый размер: %3\n"
                            "Экономия: %4 (%5%)")
                    .arg(outputPath)
                    .arg(formatFileSize(originalSize))
                    .arg(formatFileSize(compressedSize))
                    .arg(formatFileSize(savedSize))
                    .arg(compressionRatio, 0, 'f', 1));
            }
        } else {
            statusBar()->showMessage("Ошибка при сжатии файла", 3000);
            QMessageBox::warning(this, "Ошибка",
                "Не удалось сжать PDF файл. Убедитесь, что установлен Ghostscript.");
        }
    }
}

bool MainWindow::compressPdfFile(const QString &inputPath, const QString &outputPath,
                                int dpi, bool grayscale)
{
    statusBar()->showMessage("Сжатие PDF файла...");
    QApplication::processEvents();

    // Проверяем наличие Ghostscript
    QProcess gsProcess;
    gsProcess.start("gs", QStringList() << "--version");
    if (!gsProcess.waitForFinished(3000)) {
        statusBar()->showMessage("Ghostscript не найден", 3000);
        return false;
    }

    // Показываем прогресс бар
    ui->progressBar->setVisible(true);
    ui->progressBar->setRange(0, 0);  // Неопределенный прогресс
    QApplication::processEvents();

    // Формируем команду Ghostscript для сжатия
    QStringList arguments;
    arguments << "-sDEVICE=pdfwrite"
              << "-dCompatibilityLevel=1.4"
              << "-dPDFSETTINGS=/screen"  // Базовое сжатие
              << QString("-r%1").arg(dpi)
              << "-dNOPAUSE"
              << "-dQUIET"
              << "-dBATCH"
              << QString("-sOutputFile=%1").arg(outputPath)
              << inputPath;

    if (grayscale) {
        arguments << "-sProcessColorModel=DeviceGray";
    }

    QProcess process;
    process.start("gs", arguments);

    bool finished = process.waitForFinished(60000);  // 60 секунд таймаут

    // Скрываем прогресс бар
    ui->progressBar->setVisible(false);
    QApplication::processEvents();

    if (!finished) {
        statusBar()->showMessage("Таймаут при сжатии PDF", 3000);
        return false;
    }

    bool success = process.exitCode() == 0 && QFile::exists(outputPath);

    if (success) {
        statusBar()->showMessage("PDF файл успешно сжат", 3000);
    } else {
        statusBar()->showMessage("Ошибка при сжатии PDF файла", 3000);
    }

    return success;
}

// Добавьте этот метод в mainwindow.cpp если его еще нет
QString MainWindow::formatFileSize(qint64 size) const
{
    if (size < 1024) {
        return QString("%1 байт").arg(size);
    } else if (size < 1024 * 1024) {
        return QString("%1 КБ").arg(size / 1024.0, 0, 'f', 1);
    } else if (size < 1024 * 1024 * 1024) {
        return QString("%1 МБ").arg(size / (1024.0 * 1024.0), 0, 'f', 1);
    } else {
        return QString("%1 ГБ").arg(size / (1024.0 * 1024.0 * 1024.0), 0, 'f', 1);
    }
}


void MainWindow::ocrPdf()
{
    QListWidgetItem *currentItem = ui->searchResults->currentItem();
    if (!currentItem) {
        QMessageBox::warning(this, "Предупреждение", "Выберите PDF файл для OCR распознавания.");
        return;
    }

    QString filePath = currentItem->data(Qt::UserRole).toString();
    if (filePath.isEmpty() || !filePath.endsWith(".pdf", Qt::CaseInsensitive)) {
        QMessageBox::warning(this, "Предупреждение", "Выбранный файл не является PDF.");
        return;
    }

    if (!tesseractAvailable) {
        QMessageBox::warning(this, "OCR недоступен",
            "Tesseract OCR не установлен в системе.\n"
            "Для использования OCR установите пакет tesseract и языковые данные.");
        return;
    }

    QMessageBox::StandardButton reply = QMessageBox::question(this, "Подтверждение OCR",
        QString("Выполнить OCR распознавание для файла:\n%1\n\nЭто может занять несколько минут.").arg(filePath),
        QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::Yes) {
        ui->progressBar->setVisible(true);
        ui->progressBar->setRange(0, 0);
        statusBar()->showMessage("Выполнение OCR распознавания...");

        QTimer::singleShot(100, [this, filePath]() {
            QString ocrText = ocrPdfFile(filePath);

            ui->progressBar->setVisible(false);

            if (ocrText.startsWith("Ошибка OCR:") || ocrText.startsWith("OCR недоступен:")) {
                QMessageBox::warning(this, "Ошибка OCR", ocrText);
                statusBar()->showMessage("OCR завершен с ошибкой", 3000);
            } else {
                ui->textPreview->setPlainText(QString("=== OCR Результат ===\n%1\n\n%2")
                                           .arg(QFileInfo(filePath).fileName())
                                           .arg(ocrText));

                database->addFile(filePath + "_ocr", ocrText, "pdf_ocr");

                QMessageBox::information(this, "OCR завершен",
                    "OCR распознавание успешно завершено!\nРезультаты добавлены в базу данных.");
                statusBar()->showMessage("OCR завершен успешно", 3000);
            }
        });
    }
}

void MainWindow::checkAndSetupOcr()
{
    tesseractAvailable = isTesseractAvailable();

    if (tesseractAvailable) {
        statusBar()->showMessage("Tesseract OCR доступен", 3000);
    } else {
        statusBar()->showMessage("Tesseract OCR не найден (функция OCR недоступна)", 3000);
    }
}

bool MainWindow::isTesseractAvailable()
{
    QProcess process;
    process.start("tesseract", QStringList() << "--version");
    if (!process.waitForFinished(3000)) {
        return false;
    }

    return process.exitCode() == 0;
}

QString MainWindow::ocrPdfFile(const QString &pdfPath)
{
    if (!tesseractAvailable) {
        return QString("OCR недоступен: Tesseract не установлен");
    }

    statusBar()->showMessage("Выполнение OCR распознавания...");
    QApplication::processEvents();

    QString tempDir = QDir::tempPath() + "/pdfcatalog_ocr_" + QString::number(QDateTime::currentMSecsSinceEpoch());
    QDir().mkpath(tempDir);

    try {
        QProcess convertProcess;
        QStringList convertArgs;
        convertArgs << "-png" << "-r" << "300" << pdfPath << (tempDir + "/page");

        convertProcess.start("pdftoppm", convertArgs);
        if (!convertProcess.waitForFinished(30000)) {
            throw QString("Не удалось конвертировать PDF в изображения");
        }

        if (convertProcess.exitCode() != 0) {
            throw QString("Ошибка конвертации PDF: ") + convertProcess.readAllStandardError();
        }

        QString fullText;
        QDir dir(tempDir);
        QStringList imageFiles = dir.entryList(QStringList() << "page-*.png", QDir::Files);

        for (int i = 0; i < imageFiles.size(); ++i) {
            QString imagePath = tempDir + "/" + imageFiles[i];

            QProcess ocrProcess;
            QStringList ocrArgs;
            ocrArgs << imagePath << (tempDir + "/output_" + QString::number(i)) << "-l" << "rus+eng";

            ocrProcess.start("tesseract", ocrArgs);
            if (!ocrProcess.waitForFinished(30000)) {
                continue;
            }

            if (ocrProcess.exitCode() == 0) {
                QFile textFile(tempDir + "/output_" + QString::number(i) + ".txt");
                if (textFile.open(QIODevice::ReadOnly)) {
                    fullText += QString("=== Страница %1 ===\n").arg(i + 1);
                    fullText += QString::fromUtf8(textFile.readAll()) + "\n\n";
                    textFile.close();
                }
            }
        }

        QDir(tempDir).removeRecursively();

        if (fullText.isEmpty()) {
            return QString("OCR не дал результатов для файла: ") + pdfPath;
        }

        return fullText;

    } catch (const QString &error) {
        QDir(tempDir).removeRecursively();
        return QString("Ошибка OCR: ") + error;
    }
}

void MainWindow::about()
{
    QMessageBox::about(this, "О программе",
                      "<h3>Каталог документов v1.0</h3>"
                      "<p>Приложение для каталогизации и поиска в документах</p>"
                      "<p><b>Поддерживаемые форматы:</b><br>"
                      "• PDF, TXT, DOC, DOCX<br>"
                      "• XLS, XLSX, ODT, ODS</p>"
                      "<p><b>Возможности:</b><br>"
                      "• Индексирование документов<br>"
                      "• Полноценный поиск по тексту<br>"
                      "• Просмотр PDF файлов<br>"
                      "• Открытие файлов внешними программами<br>"
                      "• Сжатие PDF файлов<br>"
                      "• OCR распознавание (если доступно)<br>"
                      "• Контекстное меню для результатов поиска</p>"
                      "<p><b>Автор:</b><br>"
                      "• LostDragon (ldragon24@gmail.com)</b></p");
}

void MainWindow::aboutQt()
{
    QMessageBox::aboutQt(this, "О Qt");
}

void MainWindow::updateStatus()
{
    int count = database->getFileCount();
    statusBar()->showMessage(QString("Готов - Проиндексировано файлов: %1").arg(count));
}

void MainWindow::saveSettings()
{
    QSettings settings;
    settings.setValue("geometry", saveGeometry());
    settings.setValue("windowState", saveState());
    settings.setValue("lastDirectory", currentDirectory);
}

void MainWindow::loadSettings()
{
    QSettings settings;
    restoreGeometry(settings.value("geometry").toByteArray());
    restoreState(settings.value("windowState").toByteArray());
    currentDirectory = settings.value("lastDirectory").toString();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveSettings();
    event->accept();
}
