#ifndef HISTORYDATABASE_H
#define HISTORYDATABASE_H

#include <QObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QList>
#include <QString>
#include <QDateTime>

struct OcrHistoryRecord
{
    qint64 id;
    QString fileName;
    QString filePath;
    QString processedImagePath;
    QString language;
    QString ocrText;
    QDateTime createdAt;

    OcrHistoryRecord() : id(0) {}
};

Q_DECLARE_METATYPE(OcrHistoryRecord)

class HistoryDatabase : public QObject
{
    Q_OBJECT

public:
    explicit HistoryDatabase(QObject* parent = nullptr);
    ~HistoryDatabase();

    bool initialize(const QString& dbPath = QString());

    bool isOpen() const;
    QString lastError() const;

    qint64 addRecord(const OcrHistoryRecord& record);
    bool updateRecord(const OcrHistoryRecord& record);
    bool deleteRecord(qint64 id);
    bool clearAll();

    OcrHistoryRecord getRecord(qint64 id) const;
    QList<OcrHistoryRecord> getAllRecords(int limit = -1, int offset = 0) const;
    QList<OcrHistoryRecord> searchRecords(const QString& keyword, int limit = -1) const;
    int count() const;

    qint64 addHistory(const QString& fileName,
                      const QString& filePath,
                      const QString& processedImagePath,
                      const QString& language,
                      const QString& ocrText);

signals:
    void recordAdded(qint64 id);
    void recordDeleted(qint64 id);
    void databaseCleared();
    void errorOccurred(const QString& error);

private:
    bool createTables();

    mutable QSqlDatabase m_db;
    QString m_lastError;
};

#endif
