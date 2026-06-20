#ifndef OCREXPORTER_H
#define OCREXPORTER_H

#include <QString>
#include <QProcess>
#include <QObject>
#include <QJsonObject>
#include <QJsonDocument>
#include <QTimer>
#include <QMutex>
#include <QQueue>
#include <QPair>

class OcrExporter : public QObject
{
    Q_OBJECT

public:
    explicit OcrExporter(QObject* parent = nullptr);
    ~OcrExporter();

    void setPythonPath(const QString& path);
    void setScriptPath(const QString& path);
    void setLanguage(const QString& lang);

    void setIdleTimeoutMs(int ms);

    QString performOcr(const QString& imagePath);
    bool exportToTxt(const QString& text, const QString& outputPath);
    bool exportToDocx(const QString& text, const QString& outputPath);

    bool isServiceRunning() const;
    void shutdownService();

signals:
    void ocrFinished(const QString& text);
    void ocrError(const QString& error);
    void exportFinished(bool success);

    void serviceStarted();
    void serviceStopped();

private slots:
    void onProcessReadyReadStandardOutput();
    void onProcessReadyReadStandardError();
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onProcessErrorOccurred(QProcess::ProcessError error);
    void onIdleTimeout();

private:
    QString m_pythonPath;
    QString m_serviceScriptPath;
    QString m_legacyScriptPath;
    QString m_language;

    QProcess* m_process;
    QTimer* m_idleTimer;
    int m_idleTimeoutMs;
    bool m_serviceReady;
    int m_nextRequestId;

    QMutex m_mutex;
    QQueue<QPair<int, QByteArray>> m_responseQueue;
    QByteArray m_receiveBuffer;

    bool ensureServiceRunning();
    QJsonObject sendRequest(const QJsonObject& request, int timeoutMs);
    QJsonObject readResponseForId(int id, int timeoutMs);

    void appendLineToStdoutBuffer(const QByteArray& data);
    void resetReceiveBuffer();

    QString legacyPerformOcr(const QString& imagePath);
    bool legacyExportToDocx(const QString& text, const QString& outputPath);
};

#endif
