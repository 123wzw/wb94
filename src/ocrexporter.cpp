#include "ocrexporter.h"
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QDebug>
#include <QFileInfo>
#include <QJsonArray>
#include <QElapsedTimer>
#include <QCoreApplication>
#include <QThread>
#include <QDateTime>

OcrExporter::OcrExporter(QObject* parent)
    : QObject(parent)
    , m_pythonPath("python")
    , m_language("chi_sim+eng")
    , m_process(nullptr)
    , m_idleTimer(nullptr)
    , m_idleTimeoutMs(5 * 60 * 1000)
    , m_serviceReady(false)
    , m_nextRequestId(1)
{
    QStringList candidates;
    candidates << QDir::currentPath() + "/../scripts/ocr_service.py"
               << QDir::currentPath() + "/scripts/ocr_service.py"
               << QCoreApplication::applicationDirPath() + "/scripts/ocr_service.py";

    for (const QString& p : candidates) {
        if (QFileInfo::exists(p)) {
            m_serviceScriptPath = p;
            break;
        }
    }

    QStringList legacy;
    legacy << QDir::currentPath() + "/../scripts/ocr_engine.py"
           << QDir::currentPath() + "/scripts/ocr_engine.py"
           << QCoreApplication::applicationDirPath() + "/scripts/ocr_engine.py";

    for (const QString& p : legacy) {
        if (QFileInfo::exists(p)) {
            m_legacyScriptPath = p;
            break;
        }
    }

    m_idleTimer = new QTimer(this);
    m_idleTimer->setSingleShot(true);
    m_idleTimer->setInterval(m_idleTimeoutMs);
    connect(m_idleTimer, &QTimer::timeout, this, &OcrExporter::onIdleTimeout);
}

OcrExporter::~OcrExporter()
{
    shutdownService();
}

void OcrExporter::setPythonPath(const QString& path)
{
    m_pythonPath = path;
}

void OcrExporter::setScriptPath(const QString& path)
{
    m_serviceScriptPath = path;
}

void OcrExporter::setLanguage(const QString& lang)
{
    m_language = lang;
}

void OcrExporter::setIdleTimeoutMs(int ms)
{
    m_idleTimeoutMs = ms;
    m_idleTimer->setInterval(ms);
}

bool OcrExporter::isServiceRunning() const
{
    return m_process && m_process->state() != QProcess::NotRunning && m_serviceReady;
}

void OcrExporter::shutdownService()
{
    if (m_idleTimer) {
        m_idleTimer->stop();
    }

    if (!m_process) {
        return;
    }

    if (m_serviceReady && m_process->state() == QProcess::Running) {
        QJsonObject exitReq;
        exitReq["id"] = 0;
        exitReq["action"] = "exit";
        QByteArray payload = QJsonDocument(exitReq).toJson(QJsonDocument::Compact) + "\n";

        m_process->write(payload);
        m_process->waitForBytesWritten(1000);

        if (!m_process->waitForFinished(3000)) {
            m_process->terminate();
            if (!m_process->waitForFinished(2000)) {
                m_process->kill();
            }
        }
    } else {
        if (m_process->state() != QProcess::NotRunning) {
            m_process->terminate();
            if (!m_process->waitForFinished(2000)) {
                m_process->kill();
            }
        }
    }

    {
        QMutexLocker lock(&m_mutex);
        m_responseQueue.clear();
        m_receiveBuffer.clear();
    }

    m_serviceReady = false;
    emit serviceStopped();
}

void OcrExporter::onIdleTimeout()
{
    if (isServiceRunning()) {
        qDebug() << "[OcrExporter] Idle timeout reached, shutting down OCR service.";
        shutdownService();
    }
}

bool OcrExporter::ensureServiceRunning()
{
    if (isServiceRunning()) {
        m_idleTimer->start();
        return true;
    }

    if (m_serviceScriptPath.isEmpty() || !QFileInfo::exists(m_serviceScriptPath)) {
        qWarning() << "[OcrExporter] Service script not found, will fallback to legacy mode.";
        return false;
    }

    if (!m_process) {
        m_process = new QProcess(this);
        m_process->setProcessChannelMode(QProcess::SeparateChannels);
        m_process->setReadChannelMode(QProcess::ProcessChannelMode::SeparateChannels);

        connect(m_process, &QProcess::readyReadStandardOutput,
                this, &OcrExporter::onProcessReadyReadStandardOutput);
        connect(m_process, &QProcess::readyReadStandardError,
                this, &OcrExporter::onProcessReadyReadStandardError);
        connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, &OcrExporter::onProcessFinished);
        connect(m_process, &QProcess::errorOccurred,
                this, &OcrExporter::onProcessErrorOccurred);
    }

    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(2000);
    }

    {
        QMutexLocker lock(&m_mutex);
        m_responseQueue.clear();
        m_receiveBuffer.clear();
    }

    QStringList args;
    args << m_serviceScriptPath;

    resetReceiveBuffer();
    m_serviceReady = false;

    m_process->start(m_pythonPath, args);

    if (!m_process->waitForStarted(5000)) {
        qWarning() << "[OcrExporter] Failed to start Python service:" << m_process->errorString();
        return false;
    }

    QJsonObject ping;
    ping["id"] = m_nextRequestId++;
    ping["action"] = "ping";
    QJsonObject pong = sendRequest(ping, 15000);

    if (pong.isEmpty() || !pong["ok"].toBool()) {
        qWarning() << "[OcrExporter] Ping failed, service not ready. Will fallback to legacy mode.";
        return false;
    }

    m_serviceReady = true;
    m_idleTimer->start();
    emit serviceStarted();

    qDebug() << "[OcrExporter] OCR service started successfully (PID"
             << m_process->processId() << ")";
    return true;
}

QJsonObject OcrExporter::sendRequest(const QJsonObject& request, int timeoutMs)
{
    int rid = request["id"].toInt(-1);
    QByteArray payload = QJsonDocument(request).toJson(QJsonDocument::Compact) + "\n";

    if (!m_process || m_process->state() != QProcess::Running) {
        qWarning() << "[OcrExporter] sendRequest: process not running";
        return QJsonObject();
    }

    m_process->write(payload);
    if (!m_process->waitForBytesWritten(3000)) {
        qWarning() << "[OcrExporter] sendRequest: bytes not written in time";
        return QJsonObject();
    }

    return readResponseForId(rid, timeoutMs);
}

QJsonObject OcrExporter::readResponseForId(int id, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();

    while (timer.elapsed() < timeoutMs) {
        {
            QMutexLocker lock(&m_mutex);
            for (auto it = m_responseQueue.begin(); it != m_responseQueue.end(); ++it) {
                if (it->first == id) {
                    QJsonDocument doc = QJsonDocument::fromJson(it->second);
                    m_responseQueue.erase(it);
                    return doc.object();
                }
            }
        }

        if (m_process) {
            m_process->waitForReadyRead(50);
        } else {
            QThread::msleep(50);
        }

        if (qApp) {
            qApp->processEvents();
        }
    }

    qWarning() << "[OcrExporter] readResponseForId timeout (id=" << id
               << ", elapsed=" << timer.elapsed() << "ms)";
    return QJsonObject();
}

void OcrExporter::appendLineToStdoutBuffer(const QByteArray& data)
{
    QMutexLocker lock(&m_mutex);
    m_receiveBuffer.append(data);

    int pos;
    while ((pos = m_receiveBuffer.indexOf('\n')) >= 0) {
        QByteArray line = m_receiveBuffer.left(pos).trimmed();
        m_receiveBuffer.remove(0, pos + 1);

        if (line.isEmpty()) continue;

        QJsonDocument doc = QJsonDocument::fromJson(line);
        if (!doc.isObject()) continue;

        QJsonObject obj = doc.object();
        int rid = obj["id"].toInt(-1);
        m_responseQueue.enqueue(qMakePair(rid, line));
    }
}

void OcrExporter::resetReceiveBuffer()
{
    QMutexLocker lock(&m_mutex);
    m_receiveBuffer.clear();
    m_responseQueue.clear();
}

void OcrExporter::onProcessReadyReadStandardOutput()
{
    if (!m_process) return;
    QByteArray data = m_process->readAllStandardOutput();
    appendLineToStdoutBuffer(data);
}

void OcrExporter::onProcessReadyReadStandardError()
{
    if (!m_process) return;
    QByteArray data = m_process->readAllStandardError();
    QTextStream(stderr) << "[Python stderr] " << data;
}

void OcrExporter::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    Q_UNUSED(exitCode);
    Q_UNUSED(exitStatus);

    if (m_process && m_process->bytesAvailable() > 0) {
        QByteArray remaining = m_process->readAllStandardOutput();
        appendLineToStdoutBuffer(remaining);
    }

    m_serviceReady = false;
    m_idleTimer->stop();
    qDebug() << "[OcrExporter] OCR service process finished (exitCode=" << exitCode << ")";
    emit serviceStopped();
}

void OcrExporter::onProcessErrorOccurred(QProcess::ProcessError error)
{
    QString errStr;
    switch (error) {
    case QProcess::FailedToStart: errStr = "FailedToStart"; break;
    case QProcess::Crashed:       errStr = "Crashed"; break;
    case QProcess::Timedout:      errStr = "Timedout"; break;
    case QProcess::WriteError:    errStr = "WriteError"; break;
    case QProcess::ReadError:     errStr = "ReadError"; break;
    default:                      errStr = "UnknownError"; break;
    }
    qWarning() << "[OcrExporter] OCR service process error:" << errStr;
}

QString OcrExporter::performOcr(const QString& imagePath)
{
    if (!QFile::exists(imagePath)) {
        emit ocrError("Image file does not exist: " + imagePath);
        return QString();
    }

    QString result;

    if (ensureServiceRunning()) {
        QJsonObject req;
        req["id"] = m_nextRequestId++;
        req["action"] = "ocr";
        req["image"] = imagePath;
        req["lang"] = m_language;

        QJsonObject resp = sendRequest(req, 120000);

        if (resp.isEmpty()) {
            qWarning() << "[OcrExporter] Service OCR failed, trying legacy mode...";
            shutdownService();
            result = legacyPerformOcr(imagePath);
        } else if (!resp["ok"].toBool()) {
            QString err = resp["error"].toString();
            emit ocrError("OCR Error: " + err);
            return QString();
        } else {
            result = resp["data"].toString();
        }

        if (m_idleTimer) {
            m_idleTimer->start();
        }
    } else {
        result = legacyPerformOcr(imagePath);
    }

    if (!result.isEmpty()) {
        emit ocrFinished(result);
    }
    return result;
}

QString OcrExporter::legacyPerformOcr(const QString& imagePath)
{
    if (m_legacyScriptPath.isEmpty() || !QFile::exists(m_legacyScriptPath)) {
        emit ocrError("OCR script not found: " + m_legacyScriptPath);
        return QString();
    }

    QProcess process;
    QStringList arguments;
    arguments << m_legacyScriptPath
              << "--image" << imagePath
              << "--lang" << m_language;

    process.start(m_pythonPath, arguments);
    process.waitForFinished(-1);

    QString output = process.readAllStandardOutput();
    QString error = process.readAllStandardError();

    if (process.exitCode() != 0) {
        emit ocrError("OCR Error: " + error);
        return QString();
    }

    return output;
}

bool OcrExporter::exportToTxt(const QString& text, const QString& outputPath)
{
    QFile file(outputPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        emit exportFinished(false);
        return false;
    }

    QTextStream out(&file);
    out.setCodec("UTF-8");
    out << text;
    file.close();

    emit exportFinished(true);
    return true;
}

bool OcrExporter::exportToDocx(const QString& text, const QString& outputPath)
{
    if (ensureServiceRunning()) {
        QJsonObject req;
        req["id"] = m_nextRequestId++;
        req["action"] = "export_docx";
        req["text"] = text;
        req["output"] = outputPath;

        QJsonObject resp = sendRequest(req, 60000);

        if (!resp.isEmpty()) {
            bool ok = resp["ok"].toBool();
            if (!ok) {
                qWarning() << "[OcrExporter] Service DOCX export failed:"
                           << resp["error"].toString();
                shutdownService();
                return legacyExportToDocx(text, outputPath);
            }
            emit exportFinished(true);
            if (m_idleTimer) m_idleTimer->start();
            return true;
        } else {
            qWarning() << "[OcrExporter] Service DOCX export got empty response, fallback to legacy.";
            shutdownService();
        }
    }

    return legacyExportToDocx(text, outputPath);
}

bool OcrExporter::legacyExportToDocx(const QString& text, const QString& outputPath)
{
    if (m_legacyScriptPath.isEmpty() || !QFile::exists(m_legacyScriptPath)) {
        emit exportFinished(false);
        return false;
    }

    QString tempTxtPath = QDir::tempPath() + "/temp_docx_text_" +
                          QString::number(QDateTime::currentMSecsSinceEpoch()) + ".txt";
    QFile tempFile(tempTxtPath);
    if (!tempFile.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        emit exportFinished(false);
        return false;
    }

    QTextStream out(&tempFile);
    out.setCodec("UTF-8");
    out << text;
    tempFile.close();

    QProcess process;
    QStringList arguments;
    arguments << m_legacyScriptPath
              << "--export-docx"
              << "--text" << tempTxtPath
              << "--output" << outputPath;

    process.start(m_pythonPath, arguments);
    process.waitForFinished(-1);

    QString error = process.readAllStandardError();
    QFile::remove(tempTxtPath);

    bool success = (process.exitCode() == 0);
    emit exportFinished(success);
    return success;
}
