#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QImage>
#include <QThread>
#include <opencv2/opencv.hpp>
#include "imagescanner.h"
#include "ocrexporter.h"
#include "historydatabase.h"

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class ProcessingWorker : public QObject
{
    Q_OBJECT

public:
    ProcessingWorker(const cv::Mat& image, const QString& tempPath,
                     bool removeTableLines, bool removeGridBackground);
    ~ProcessingWorker();

public slots:
    void process();

signals:
    void finished(const cv::Mat& result, const QString& processedImagePath);
    void error(const QString& error);

private:
    cv::Mat m_inputImage;
    QString m_tempPath;
    bool m_removeTableLines;
    bool m_removeGridBackground;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onUploadImage();
    void onProcessImage();
    void onPerformOcr();
    void onExportTxt();
    void onExportDocx();
    void onProcessingFinished(const cv::Mat& result, const QString& processedImagePath);
    void onProcessingError(const QString& error);
    void onOcrFinished(const QString& text);
    void onOcrError(const QString& error);
    void onExportFinished(bool success);
    void onLanguageChanged(int index);
    void onRemoveTableLinesToggled(bool checked);
    void onRemoveGridBackgroundToggled(bool checked);
    void onShowHistory();
    void onHistoryOpenRecord(const OcrHistoryRecord& record);
    void onHistoryExportRecord(const OcrHistoryRecord& record, const QString& format);

private:
    Ui::MainWindow *ui;
    cv::Mat m_originalImage;
    cv::Mat m_processedImage;
    QString m_originalImagePath;
    QString m_processedImagePath;
    QString m_ocrText;
    QString m_currentLanguage;
    ImageScanner m_imageScanner;
    OcrExporter* m_ocrExporter;
    QThread* m_processingThread;
    HistoryDatabase* m_historyDb;
    QPushButton* m_historyButton;

    void saveHistoryRecord();
    void loadRecordToUI(const OcrHistoryRecord& record);
    QString currentLanguageCode() const;

    void updateImagePreview(const cv::Mat& image, QLabel* label);
    void setProcessingEnabled(bool enabled);
    void clearAll();
};

#endif
