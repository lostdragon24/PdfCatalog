#ifndef COMPRESSDIALOG_H
#define COMPRESSDIALOG_H

#include <QDialog>
#include <QString>
#include <QFileInfo>

namespace Ui {
class CompressDialog;
}

class CompressDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CompressDialog(const QString &sourceFile, QWidget *parent = nullptr);
    ~CompressDialog();

    QString getOutputPath() const;
    int getDpi() const;
    bool getGrayscale() const;

    // Делаем метод публичным
    QString formatFileSize(qint64 size) const;

private slots:
    void selectOutputFile();
    void updateFileInfo();
    void updateCompressionInfo();

private:
    Ui::CompressDialog *ui;
    QString sourceFilePath;
    qint64 sourceFileSize;
    void setupUI();
};

#endif // COMPRESSDIALOG_H
