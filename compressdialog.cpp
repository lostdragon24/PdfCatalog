#include "compressdialog.h"
#include "ui_compressdialog.h"
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QTimer>

CompressDialog::CompressDialog(const QString &sourceFile, QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::CompressDialog)
    , sourceFilePath(sourceFile)
{
    ui->setupUi(this);

    // Получаем размер исходного файла
    QFileInfo sourceInfo(sourceFile);
    sourceFileSize = sourceInfo.size();

    // Отображаем путь к исходному файлу
    ui->sourceFileLabel->setText(sourceFile);
    ui->sourceFileSizeLabel->setText(QString("Размер: %1").arg(formatFileSize(sourceFileSize)));

    // Устанавливаем имя выходного файла по умолчанию
    QString defaultOutput = sourceInfo.absolutePath() + "/" +
                           sourceInfo.completeBaseName() + "_compressed.pdf";
    ui->outputFileLineEdit->setText(defaultOutput);

    // Подключаем сигналы
    connect(ui->browseButton, &QPushButton::clicked, this, &CompressDialog::selectOutputFile);
    connect(ui->dpiSpinBox, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &CompressDialog::updateFileInfo);
    connect(ui->grayscaleCheckBox, &QCheckBox::toggled,
            this, &CompressDialog::updateFileInfo);
    connect(ui->outputFileLineEdit, &QLineEdit::textChanged,
            this, &CompressDialog::updateCompressionInfo);

    // Обновляем информацию
    updateFileInfo();

    // Центрируем диалог
    setFixedSize(sizeHint());
}

CompressDialog::~CompressDialog()
{
    delete ui;
}

QString CompressDialog::getOutputPath() const
{
    return ui->outputFileLineEdit->text();
}

int CompressDialog::getDpi() const
{
    return ui->dpiSpinBox->value();
}

bool CompressDialog::getGrayscale() const
{
    return ui->grayscaleCheckBox->isChecked();
}

void CompressDialog::selectOutputFile()
{
    QString fileName = QFileDialog::getSaveFileName(this,
        "Сохранить сжатый PDF",
        ui->outputFileLineEdit->text(),
        "PDF Files (*.pdf)");

    if (!fileName.isEmpty()) {
        if (!fileName.endsWith(".pdf", Qt::CaseInsensitive)) {
            fileName += ".pdf";
        }
        ui->outputFileLineEdit->setText(fileName);
    }
}

void CompressDialog::updateFileInfo()
{
    // Обновляем информацию о параметрах сжатия
    QString info = QString("DPI: %1").arg(ui->dpiSpinBox->value());
    if (ui->grayscaleCheckBox->isChecked()) {
        info += ", Черно-белое";
    } else {
        info += ", Цветное";
    }

    // Можно добавить предварительную оценку размера
    double estimatedRatio = 1.0;
    if (ui->dpiSpinBox->value() < 150) {
        estimatedRatio = 0.5;  // Примерная оценка
    } else if (ui->dpiSpinBox->value() < 300) {
        estimatedRatio = 0.7;
    }

    if (ui->grayscaleCheckBox->isChecked()) {
        estimatedRatio *= 0.8;
    }

    QString estimatedSize = formatFileSize(sourceFileSize * estimatedRatio);
}

void CompressDialog::updateCompressionInfo()
{
    QString outputPath = ui->outputFileLineEdit->text();
    if (!outputPath.isEmpty() && QFile::exists(outputPath)) {
        QFileInfo compressedInfo(outputPath);
        qint64 compressedSize = compressedInfo.size();

        ui->compressedFileSizeLabel->setText(QString("Размер сжатого файла: %1")
                                            .arg(formatFileSize(compressedSize)));

        if (sourceFileSize > 0) {
            double ratio = (double)(sourceFileSize - compressedSize) / sourceFileSize * 100;
            ui->compressionRatioLabel->setText(QString("Степень сжатия: %1% (%2 экономлено)")
                                             .arg(ratio, 0, 'f', 1)
                                             .arg(formatFileSize(sourceFileSize - compressedSize)));
        }
    } else {
        ui->compressedFileSizeLabel->setText("Размер сжатого файла: Не сжат");
        ui->compressionRatioLabel->setText("Степень сжатия: -");
    }
}

QString CompressDialog::formatFileSize(qint64 size) const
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


