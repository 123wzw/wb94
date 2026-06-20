#include "historydatabase.h"
#include <QDir>
#include <QStandardPaths>
#include <QSqlError>
#include <QSqlRecord>
#include <QVariant>
#include <QDebug>

HistoryDatabase::HistoryDatabase(QObject* parent)
    : QObject(parent)
{}

HistoryDatabase::~HistoryDatabase()
{
    if (m_db.isOpen()) {
        m_db.close();
    }
}

bool HistoryDatabase::initialize(const QString& dbPath)
{
    QString path = dbPath;
    if (path.isEmpty()) {
        QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (dataDir.isEmpty()) {
            dataDir = QDir::homePath() + "/DocumentScanner";
        }
        QDir().mkpath(dataDir);
        path = dataDir + "/ocr_history.sqlite";
    }

    if (m_db.isOpen()) {
        if (m_db.databaseName() == path) {
            return true;
        }
        m_db.close();
    }

    QString connName = QStringLiteral("ocr_history_%1").arg(reinterpret_cast<quintptr>(this));
    m_db = QSqlDatabase::addDatabase("QSQLITE", connName);
    m_db.setDatabaseName(path);

    if (!m_db.open()) {
        m_lastError = m_db.lastError().text();
        qWarning() << "[HistoryDatabase] Failed to open database:" << m_lastError;
        emit errorOccurred(m_lastError);
        return false;
    }

    if (!createTables()) {
        return false;
    }

    qDebug() << "[HistoryDatabase] Database opened at:" << path;
    return true;
}

bool HistoryDatabase::createTables()
{
    if (!m_db.isOpen()) return false;

    QSqlQuery q(m_db);

    QString createSql = R"(
        CREATE TABLE IF NOT EXISTS ocr_history (
            id              INTEGER PRIMARY KEY AUTOINCREMENT,
            file_name       TEXT NOT NULL,
            file_path       TEXT NOT NULL,
            processed_path  TEXT,
            language        TEXT,
            ocr_text        TEXT,
            created_at      TEXT NOT NULL
        )
    )";

    if (!q.exec(createSql)) {
        m_lastError = "Create table failed: " + q.lastError().text();
        qWarning() << "[HistoryDatabase]" << m_lastError;
        emit errorOccurred(m_lastError);
        return false;
    }

    QString idx1 = "CREATE INDEX IF NOT EXISTS idx_ocr_history_created ON ocr_history(created_at DESC)";
    if (!q.exec(idx1)) {
        qWarning() << "[HistoryDatabase] Create index warning:" << q.lastError().text();
    }

    QString idx2 = "CREATE INDEX IF NOT EXISTS idx_ocr_history_file ON ocr_history(file_name)";
    if (!q.exec(idx2)) {
        qWarning() << "[HistoryDatabase] Create index warning:" << q.lastError().text();
    }

    return true;
}

bool HistoryDatabase::isOpen() const
{
    return m_db.isOpen();
}

QString HistoryDatabase::lastError() const
{
    return m_lastError;
}

qint64 HistoryDatabase::addRecord(const OcrHistoryRecord& record)
{
    if (!m_db.isOpen()) {
        m_lastError = "Database not open";
        return -1;
    }

    QSqlQuery q(m_db);
    QString sql = R"(
        INSERT INTO ocr_history (file_name, file_path, processed_path, language, ocr_text, created_at)
        VALUES (?, ?, ?, ?, ?, ?)
    )";

    q.prepare(sql);
    q.addBindValue(record.fileName);
    q.addBindValue(record.filePath);
    q.addBindValue(record.processedImagePath);
    q.addBindValue(record.language);
    q.addBindValue(record.ocrText);

    QString ts = record.createdAt.isValid()
                     ? record.createdAt.toString(Qt::ISODate)
                     : QDateTime::currentDateTime().toString(Qt::ISODate);
    q.addBindValue(ts);

    if (!q.exec()) {
        m_lastError = "Insert failed: " + q.lastError().text();
        qWarning() << "[HistoryDatabase]" << m_lastError;
        emit errorOccurred(m_lastError);
        return -1;
    }

    QVariant lastId = q.lastInsertId();
    qint64 id = lastId.isValid() ? lastId.toLongLong() : -1;

    if (id > 0) {
        qDebug() << "[HistoryDatabase] Record added:" << id << record.fileName;
        emit recordAdded(id);
    }
    return id;
}

qint64 HistoryDatabase::addHistory(const QString& fileName,
                                   const QString& filePath,
                                   const QString& processedImagePath,
                                   const QString& language,
                                   const QString& ocrText)
{
    OcrHistoryRecord rec;
    rec.fileName = fileName;
    rec.filePath = filePath;
    rec.processedImagePath = processedImagePath;
    rec.language = language;
    rec.ocrText = ocrText;
    rec.createdAt = QDateTime::currentDateTime();
    return addRecord(rec);
}

bool HistoryDatabase::updateRecord(const OcrHistoryRecord& record)
{
    if (!m_db.isOpen() || record.id <= 0) return false;

    QSqlQuery q(m_db);
    QString sql = R"(
        UPDATE ocr_history
           SET file_name = ?, file_path = ?, processed_path = ?, language = ?, ocr_text = ?
         WHERE id = ?
    )";

    q.prepare(sql);
    q.addBindValue(record.fileName);
    q.addBindValue(record.filePath);
    q.addBindValue(record.processedImagePath);
    q.addBindValue(record.language);
    q.addBindValue(record.ocrText);
    q.addBindValue(record.id);

    if (!q.exec()) {
        m_lastError = "Update failed: " + q.lastError().text();
        emit errorOccurred(m_lastError);
        return false;
    }
    return true;
}

bool HistoryDatabase::deleteRecord(qint64 id)
{
    if (!m_db.isOpen() || id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("DELETE FROM ocr_history WHERE id = ?");
    q.addBindValue(id);

    if (!q.exec()) {
        m_lastError = "Delete failed: " + q.lastError().text();
        emit errorOccurred(m_lastError);
        return false;
    }

    emit recordDeleted(id);
    return true;
}

bool HistoryDatabase::clearAll()
{
    if (!m_db.isOpen()) return false;

    QSqlQuery q(m_db);
    if (!q.exec("DELETE FROM ocr_history")) {
        m_lastError = "Clear failed: " + q.lastError().text();
        emit errorOccurred(m_lastError);
        return false;
    }

    q.exec("DELETE FROM sqlite_sequence WHERE name = 'ocr_history'");
    emit databaseCleared();
    return true;
}

static OcrHistoryRecord recordFromQuery(const QSqlQuery& q)
{
    OcrHistoryRecord r;
    r.id = q.value("id").toLongLong();
    r.fileName = q.value("file_name").toString();
    r.filePath = q.value("file_path").toString();
    r.processedImagePath = q.value("processed_path").toString();
    r.language = q.value("language").toString();
    r.ocrText = q.value("ocr_text").toString();
    r.createdAt = QDateTime::fromString(q.value("created_at").toString(), Qt::ISODate);
    return r;
}

OcrHistoryRecord HistoryDatabase::getRecord(qint64 id) const
{
    OcrHistoryRecord r;
    if (!m_db.isOpen() || id <= 0) return r;

    QSqlQuery q(m_db);
    q.prepare("SELECT * FROM ocr_history WHERE id = ?");
    q.addBindValue(id);

    if (q.exec() && q.next()) {
        r = recordFromQuery(q);
    }
    return r;
}

QList<OcrHistoryRecord> HistoryDatabase::getAllRecords(int limit, int offset) const
{
    QList<OcrHistoryRecord> list;
    if (!m_db.isOpen()) return list;

    QSqlQuery q(m_db);
    QString sql = "SELECT * FROM ocr_history ORDER BY created_at DESC";
    if (limit > 0) sql += QString(" LIMIT %1").arg(limit);
    if (offset > 0) sql += QString(" OFFSET %1").arg(offset);

    if (q.exec(sql)) {
        while (q.next()) {
            list.append(recordFromQuery(q));
        }
    }
    return list;
}

QList<OcrHistoryRecord> HistoryDatabase::searchRecords(const QString& keyword, int limit) const
{
    QList<OcrHistoryRecord> list;
    if (!m_db.isOpen() || keyword.isEmpty()) return list;

    QSqlQuery q(m_db);
    QString sql = R"(
        SELECT * FROM ocr_history
         WHERE file_name LIKE ? OR ocr_text LIKE ?
         ORDER BY created_at DESC
    )";
    if (limit > 0) sql += QString(" LIMIT %1").arg(limit);

    q.prepare(sql);
    QString kw = "%" + keyword + "%";
    q.addBindValue(kw);
    q.addBindValue(kw);

    if (q.exec()) {
        while (q.next()) {
            list.append(recordFromQuery(q));
        }
    }
    return list;
}

int HistoryDatabase::count() const
{
    if (!m_db.isOpen()) return 0;

    QSqlQuery q(m_db);
    if (q.exec("SELECT COUNT(*) FROM ocr_history") && q.next()) {
        return q.value(0).toInt();
    }
    return 0;
}
