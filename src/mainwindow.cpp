#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "historydialog.h"

#include <QFileDialog>
#include <QMessageBox>
#include <QDir>
#include <QTime>
#include <QDebug>
#include <QImage>
#include <QPixmap>
#include <QFileInfo>
#include <QDateTime>

ProcessingWorker::ProcessingWorker(const cv::Mat& image, const QString& tempPath,
                                     bool removeTableLines, bool removeGridBackground)
    : m_inputImage(image.clone())
    , m_tempPath(tempPath)
    , m_removeTableLines(removeTableLines)
    , m_removeGridBackground(removeGridBackground)
{}

ProcessingWorker::~ProcessingWorker() {}

void ProcessingWorker::process()
{
    try {
        ImageScanner scanner;
        scanner.setRemoveTableLines(m_removeTableLines);
        scanner.setRemoveGridBackground(m_removeGridBackground);

        cv::Mat result = scanner.process(m_inputImage);

        if (result.empty()) {
            emit error("图像处理失败，结果为空");
            return;
        }

        QString processedPath = m_tempPath + "/processed_" +
                               QString::number(QTime::currentTime().msecsSinceStartOfDay()) +
                               ".png";
        bool saved = scanner.saveImage(result, processedPath.toStdString());

        if (!saved) {
            emit error("无法保存处理后的图片");
            return;
        }

        emit finished(result, processedPath);
    } catch (const cv::Exception& e) {
        emit error(QString("OpenCV 错误: %1").arg(e.what()));
    } catch (const std::exception& e) {
        emit error(QString("处理错误: %1").arg(e.what()));
    }
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , m_processingThread(nullptr)
    , m_historyDb(nullptr)
    , m_historyButton(nullptr)
{
    ui->setupUi(this);

    m_ocrExporter = new OcrExporter(this);

    m_historyDb = new HistoryDatabase(this);
    if (!m_historyDb->initialize()) {
        qWarning() << "[MainWindow] Failed to initialize history database:" << m_historyDb->lastError();
    }

    connect(ui->uploadButton, &QPushButton::clicked, this, &MainWindow::onUploadImage);
    connect(ui->processButton, &QPushButton::clicked, this, &MainWindow::onProcessImage);
    connect(ui->ocrButton, &QPushButton::clicked, this, &MainWindow::onPerformOcr);
    connect(ui->exportTxtButton, &QPushButton::clicked, this, &MainWindow::onExportTxt);
    connect(ui->exportDocxButton, &QPushButton::clicked, this, &MainWindow::onExportDocx);
    connect(ui->historyButton, &QPushButton::clicked, this, &MainWindow::onShowHistory);
    connect(ui->languageComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onLanguageChanged);
    connect(ui->removeTableLinesCheckBox, &QCheckBox::toggled,
            this, &MainWindow::onRemoveTableLinesToggled);
    connect(ui->removeGridBackgroundCheckBox, &QCheckBox::toggled,
            this, &MainWindow::onRemoveGridBackgroundToggled);

    connect(m_ocrExporter, &OcrExporter::ocrFinished, this, &MainWindow::onOcrFinished);
    connect(m_ocrExporter, &OcrExporter::ocrError, this, &MainWindow::onOcrError);
    connect(m_ocrExporter, &OcrExporter::exportFinished, this, &MainWindow::onExportFinished);

    m_currentLanguage = "chi_sim+eng";

    QString tempPath = QDir::tempPath() + "/DocumentScanner";
    QDir().mkpath(tempPath);
}

MainWindow::~MainWindow()
{
    if (m_processingThread) {
        m_processingThread->quit();
        m_processingThread->wait();
        delete m_processingThread;
    }
    delete ui;
}

void MainWindow::onUploadImage()
{
    QString fileName = QFileDialog::getOpenFileName(
        this,
        "选择图片",
        QDir::homePath(),
        "图片文件 (*.png *.jpg *.jpeg *.bmp *.tif *.tiff)"
    );

    if (fileName.isEmpty()) {
        return;
    }

    clearAll();
    m_originalImagePath = fileName;

    m_originalImage = m_imageScanner.loadImage(fileName.toStdString());

    if (m_originalImage.empty()) {
        QMessageBox::critical(this, "错误", "无法加载图片，请检查文件格式");
        return;
    }

    updateImagePreview(m_originalImage, ui->originalImageLabel);
    ui->processButton->setEnabled(true);
    ui->statusLabel->setText("图片已加载，点击'图像处理'开始预处理");
}

void MainWindow::onProcessImage()
{
    if (m_originalImage.empty()) {
        QMessageBox::warning(this, "警告", "请先上传图片");
        return;
    }

    setProcessingEnabled(false);
    ui->statusLabel->setText("正在处理图片，请稍候...");

    QString tempPath = QDir::tempPath() + "/DocumentScanner";
    QDir().mkpath(tempPath);

    if (m_processingThread) {
        m_processingThread->quit();
        m_processingThread->wait();
        delete m_processingThread;
    }

    bool removeTableLines = ui->removeTableLinesCheckBox->isChecked();
    bool removeGridBackground = ui->removeGridBackgroundCheckBox->isChecked();

    m_processingThread = new QThread();
    ProcessingWorker* worker = new ProcessingWorker(m_originalImage, tempPath,
                                                    removeTableLines, removeGridBackground);

    worker->moveToThread(m_processingThread);

    connect(m_processingThread, &QThread::started, worker, &ProcessingWorker::process);
    connect(worker, &ProcessingWorker::finished, this, &MainWindow::onProcessingFinished);
    connect(worker, &ProcessingWorker::error, this, &MainWindow::onProcessingError);
    connect(worker, &ProcessingWorker::finished, m_processingThread, &QThread::quit);
    connect(worker, &ProcessingWorker::finished, worker, &ProcessingWorker::deleteLater);
    connect(m_processingThread, &QThread::finished, m_processingThread, &QThread::deleteLater);

    m_processingThread->start();
}

void MainWindow::onProcessingFinished(const cv::Mat& result, const QString& processedImagePath)
{
    m_processedImage = result.clone();
    m_processedImagePath = processedImagePath;

    updateImagePreview(m_processedImage, ui->processedImageLabel);
    ui->ocrButton->setEnabled(true);
    setProcessingEnabled(true);
    ui->statusLabel->setText("图像处理完成，点击'文字识别'进行 OCR");
}

void MainWindow::onProcessingError(const QString& error)
{
    setProcessingEnabled(true);
    ui->statusLabel->setText("处理失败");
    QMessageBox::critical(this, "处理错误", error);
}

void MainWindow::onPerformOcr()
{
    if (m_processedImagePath.isEmpty()) {
        QMessageBox::warning(this, "警告", "请先处理图片");
        return;
    }

    setProcessingEnabled(false);
    ui->statusLabel->setText("正在进行文字识别，请稍候...");

    QApplication::setOverrideCursor(Qt::WaitCursor);

    QString text = m_ocrExporter->performOcr(m_processedImagePath);

    QApplication::restoreOverrideCursor();

    if (!text.isEmpty()) {
        onOcrFinished(text);
    }
}

void MainWindow::onOcrFinished(const QString& text)
{
    m_ocrText = text;
    ui->resultTextEdit->setPlainText(text);
    ui->exportTxtButton->setEnabled(true);
    ui->exportDocxButton->setEnabled(true);
    setProcessingEnabled(true);
    ui->statusLabel->setText("文字识别完成，可以导出结果");

    saveHistoryRecord();
}

void MainWindow::onOcrError(const QString& error)
{
    setProcessingEnabled(true);
    ui->statusLabel->setText("识别失败");
    QMessageBox::critical(this, "OCR 错误", error);
}

void MainWindow::onExportTxt()
{
    if (m_ocrText.isEmpty()) {
        QMessageBox::warning(this, "警告", "没有可导出的文本");
        return;
    }

    QString defaultName = QFileInfo(m_originalImagePath).completeBaseName() + ".txt";
    QString fileName = QFileDialog::getSaveFileName(
        this,
        "导出为 TXT",
        QDir::homePath() + "/" + defaultName,
        "文本文件 (*.txt)"
    );

    if (fileName.isEmpty()) {
        return;
    }

    bool success = m_ocrExporter->exportToTxt(m_ocrText, fileName);
    if (success) {
        QMessageBox::information(this, "成功", "文件已成功导出为 TXT 格式");
    } else {
        QMessageBox::critical(this, "错误", "导出失败");
    }
}

void MainWindow::onExportDocx()
{
    if (m_ocrText.isEmpty()) {
        QMessageBox::warning(this, "警告", "没有可导出的文本");
        return;
    }

    QString defaultName = QFileInfo(m_originalImagePath).completeBaseName() + ".docx";
    QString fileName = QFileDialog::getSaveFileName(
        this,
        "导出为 DOCX",
        QDir::homePath() + "/" + defaultName,
        "Word 文档 (*.docx)"
    );

    if (fileName.isEmpty()) {
        return;
    }

    ui->statusLabel->setText("正在导出 DOCX 文件...");
    QApplication::setOverrideCursor(Qt::WaitCursor);

    bool success = m_ocrExporter->exportToDocx(m_ocrText, fileName);

    QApplication::restoreOverrideCursor();

    if (success) {
        ui->statusLabel->setText("导出完成");
        QMessageBox::information(this, "成功", "文件已成功导出为 DOCX 格式");
    } else {
        ui->statusLabel->setText("导出失败");
        QMessageBox::critical(this, "错误", "导出失败，请确保已安装 python-docx 库");
    }
}

void MainWindow::onExportFinished(bool success)
{
    if (!success) {
        QMessageBox::warning(this, "导出", "导出操作未完成");
    }
}

void MainWindow::onLanguageChanged(int index)
{
    QString lang;
    switch (index) {
    case 0: lang = "chi_sim+eng"; break;
    case 1: lang = "eng"; break;
    case 2: lang = "chi_sim"; break;
    case 3: lang = "chi_tra+eng"; break;
    default: lang = "chi_sim+eng"; break;
    }
    m_currentLanguage = lang;
    m_ocrExporter->setLanguage(lang);
}

QString MainWindow::currentLanguageCode() const
{
    return m_currentLanguage;
}

void MainWindow::saveHistoryRecord()
{
    if (!m_historyDb || !m_historyDb->isOpen()) return;
    if (m_ocrText.isEmpty()) return;
    if (m_originalImagePath.isEmpty()) return;

    QFileInfo fi(m_originalImagePath);
    qint64 id = m_historyDb->addHistory(
        fi.fileName(),
        m_originalImagePath,
        m_processedImagePath,
        currentLanguageCode(),
        m_ocrText
    );

    if (id > 0) {
        qDebug() << "[MainWindow] History record saved: id=" << id;
    }
}

void MainWindow::loadRecordToUI(const OcrHistoryRecord& record)
{
    clearAll();

    m_originalImagePath = record.filePath;
    m_processedImagePath = record.processedImagePath;
    m_ocrText = record.ocrText;
    m_currentLanguage = record.language;

    for (int i = 0; i < ui->languageComboBox->count(); ++i) {
        ui->languageComboBox->setCurrentIndex(i);
        if (currentLanguageCode() == record.language) break;
    }

    if (!record.filePath.isEmpty() && QFileInfo::exists(record.filePath)) {
        m_originalImage = m_imageScanner.loadImage(record.filePath.toStdString());
        if (!m_originalImage.empty()) {
            updateImagePreview(m_originalImage, ui->originalImageLabel);
            ui->processButton->setEnabled(true);
        }
    }

    if (!record.processedImagePath.isEmpty() && QFileInfo::exists(record.processedImagePath)) {
        m_processedImage = m_imageScanner.loadImage(record.processedImagePath.toStdString());
        if (!m_processedImage.empty()) {
            updateImagePreview(m_processedImage, ui->processedImageLabel);
            ui->ocrButton->setEnabled(true);
        }
    }

    if (!record.ocrText.isEmpty()) {
        ui->resultTextEdit->setPlainText(record.ocrText);
        ui->exportTxtButton->setEnabled(true);
        ui->exportDocxButton->setEnabled(true);
    }
}

void MainWindow::onShowHistory()
{
    HistoryDialog dialog(m_historyDb, this);

    connect(&dialog, &HistoryDialog::openRecordRequested,
            this, &MainWindow::onHistoryOpenRecord);
    connect(&dialog, &HistoryDialog::exportRecordRequested,
            this, &MainWindow::onHistoryExportRecord);

    dialog.exec();
}

void MainWindow::onHistoryOpenRecord(const OcrHistoryRecord& record)
{
    loadRecordToUI(record);
    ui->statusLabel->setText(QString("已加载历史记录 #%1 - %2").arg(record.id).arg(record.fileName));
}

void MainWindow::onHistoryExportRecord(const OcrHistoryRecord& record, const QString& format)
{
    if (record.ocrText.isEmpty()) return;

    if (format.compare("txt", Qt::CaseInsensitive) == 0) {
        QString defaultName = QString("%1_%2.txt")
                                  .arg(QFileInfo(record.fileName).completeBaseName())
                                  .arg(record.createdAt.toString("yyyyMMdd_HHmmss"));
        QString fileName = QFileDialog::getSaveFileName(
            this, "导出为 TXT",
            QDir::homePath() + "/" + defaultName,
            "文本文件 (*.txt)");
        if (!fileName.isEmpty()) {
            m_ocrExporter->exportToTxt(record.ocrText, fileName);
        }
    } else if (format.compare("docx", Qt::CaseInsensitive) == 0) {
        QString defaultName = QString("%1_%2.docx")
                                  .arg(QFileInfo(record.fileName).completeBaseName())
                                  .arg(record.createdAt.toString("yyyyMMdd_HHmmss"));
        QString fileName = QFileDialog::getSaveFileName(
            this, "导出为 DOCX",
            QDir::homePath() + "/" + defaultName,
            "Word 文档 (*.docx)");
        if (!fileName.isEmpty()) {
            QApplication::setOverrideCursor(Qt::WaitCursor);
            m_ocrExporter->exportToDocx(record.ocrText, fileName);
            QApplication::restoreOverrideCursor();
        }
    }
}

void MainWindow::onRemoveTableLinesToggled(bool checked)
{
    m_imageScanner.setRemoveTableLines(checked);
}

void MainWindow::onRemoveGridBackgroundToggled(bool checked)
{
    m_imageScanner.setRemoveGridBackground(checked);
}

void MainWindow::updateImagePreview(const cv::Mat& image, QLabel* label)
{
    if (image.empty()) {
        label->setText("无法显示图片");
        return;
    }

    cv::Mat rgb;
    if (image.channels() == 1) {
        cv::cvtColor(image, rgb, cv::COLOR_GRAY2RGB);
    } else {
        cv::cvtColor(image, rgb, cv::COLOR_BGR2RGB);
    }

    QImage qimg(rgb.data, rgb.cols, rgb.rows, rgb.step, QImage::Format_RGB888);
    QPixmap pixmap = QPixmap::fromImage(qimg);

    QSize labelSize = label->size();
    label->setPixmap(pixmap.scaled(labelSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void MainWindow::setProcessingEnabled(bool enabled)
{
    ui->uploadButton->setEnabled(enabled);
    ui->processButton->setEnabled(enabled && !m_originalImage.empty());
    ui->ocrButton->setEnabled(enabled && !m_processedImagePath.isEmpty());
    ui->exportTxtButton->setEnabled(enabled && !m_ocrText.isEmpty());
    ui->exportDocxButton->setEnabled(enabled && !m_ocrText.isEmpty());
    ui->languageComboBox->setEnabled(enabled);
    ui->removeTableLinesCheckBox->setEnabled(enabled);
    ui->removeGridBackgroundCheckBox->setEnabled(enabled);
}

void MainWindow::clearAll()
{
    m_originalImage.release();
    m_processedImage.release();
    m_originalImagePath.clear();
    m_processedImagePath.clear();
    m_ocrText.clear();

    ui->originalImageLabel->clear();
    ui->originalImageLabel->setText("请上传图片");
    ui->originalImageLabel->setStyleSheet("QLabel { border: 2px dashed #aaa; background-color: #f5f5f5; }");

    ui->processedImageLabel->clear();
    ui->processedImageLabel->setText("等待处理");
    ui->processedImageLabel->setStyleSheet("QLabel { border: 2px dashed #aaa; background-color: #f5f5f5; }");

    ui->resultTextEdit->clear();

    ui->processButton->setEnabled(false);
    ui->ocrButton->setEnabled(false);
    ui->exportTxtButton->setEnabled(false);
    ui->exportDocxButton->setEnabled(false);
}
