#ifndef HISTORYDIALOG_H
#define HISTORYDIALOG_H

#include <QDialog>
#include "historydatabase.h"

QT_BEGIN_NAMESPACE
namespace Ui { class HistoryDialog; }
QT_END_NAMESPACE

class HistoryDialog : public QDialog
{
    Q_OBJECT

public:
    explicit HistoryDialog(HistoryDatabase* db, QWidget* parent = nullptr);
    ~HistoryDialog();

signals:
    void openRecordRequested(const OcrHistoryRecord& record);
    void exportRecordRequested(const OcrHistoryRecord& record, const QString& format);

private slots:
    void onSearchTextChanged(const QString& text);
    void onSelectionChanged();
    void onDeleteClicked();
    void onClearAllClicked();
    void onOpenClicked();
    void onExportTxtClicked();
    void onExportDocxClicked();
    void onRefreshClicked();
    void onCopyTextClicked();

    void onRecordAddedDB(qint64 id);
    void onRecordDeletedDB(qint64 id);
    void onDatabaseClearedDB();

private:
    Ui::HistoryDialog* ui;
    HistoryDatabase* m_db;

    QList<OcrHistoryRecord> m_currentRecords;

    void populateTable(const QList<OcrHistoryRecord>& records);
    OcrHistoryRecord currentSelectedRecord() const;
    void updateButtonsState();
    QString formatDateTime(const QDateTime& dt) const;
    QString languageDisplayName(const QString& langCode) const;
};

#endif
