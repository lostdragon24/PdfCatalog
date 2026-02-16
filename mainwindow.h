#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QDir>
#include "ui_mainwindow.h"

// Добавляем все необходимые заголовки
#include <QFileDialog>
#include <QWebEngineView>
#include <QWebEngineSettings>
#include <QWebEnginePage>

class PdfManager;
class Database;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void selectDirectory();
    void search();
    void indexFiles();
    void showFileContent(QTreeWidgetItem *item, int column);
    void clearDatabase();
    void openFileExternally();
    void showSearchResultContextMenu(const QPoint &pos);
    void about();
    void aboutQt();
    void compressPdf();
    void ocrPdf();

private:
    QString formatFileSize(qint64 size) const;
    void setupConnections();
    void updateStatus();
    void saveSettings();
    void loadSettings();
    void closeEvent(QCloseEvent *event) override;
    void addFilesToTree(const QDir &dir, QTreeWidgetItem *parentItem);
    int countFiles(const QDir &dir);
    bool compressPdfFile(const QString &inputPath, const QString &outputPath,
                        int dpi, bool grayscale);
    void showPdfPreview(const QString &filePath);
    void showTextPreview(const QString &filePath);
    void highlightTextInPreview(const QString &searchText);
    bool isTesseractAvailable();
    QString ocrPdfFile(const QString &pdfPath);
    void checkAndSetupOcr();

    // Новые методы для работы с разными форматами
    void indexDirectoryRecursively(const QString &directoryPath);  // Добавлено
    void processFile(const QString &filePath);                    // Добавлено
    QString extractTextFromFile(const QString &filePath);
    bool isSupportedFormat(const QString &fileName);
    QString extractTextFromTxt(const QString &filePath);
    QString extractTextFromDoc(const QString &filePath);
    QString extractTextFromDocx(const QString &filePath);
    QString extractTextFromXls(const QString &filePath);
    QString extractTextFromXlsx(const QString &filePath);
    QString extractTextFromOdt(const QString &filePath);
    QString extractTextFromOds(const QString &filePath);

    Ui::MainWindow *ui;
    PdfManager *pdfManager;
    Database *database;
    QString currentDirectory;
    QString lastSearchText;
    QString currentPdfFile;
    bool tesseractAvailable;

    // WebEngine компонент
    QWebEngineView *webView;
};

#endif // MAINWINDOW_H
