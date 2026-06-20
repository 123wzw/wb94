#include "historydialog.h"
#include "ui_historydialog.h"

#include <QHeaderView>
#include <QMessageBox>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDebug>

HistoryDialog::HistoryDialog(HistoryDatabase* db, QWidget* parent)
    : QDialog(parent)
    , ui(new Ui::HistoryDialog)
    , m_db(db)
{
    ui->setupUi(this);

    ui->historyTable->horizontalHeader()->setStretchLastSection(true);
    ui->historyTable->setColumnWidth(0, 60);
    ui->historyTable->setColumnWidth(1, 250);
    ui->historyTable->setColumnWidth(2, 140);
    ui->historyTable->setColumnWidth(3, 180);

    connect(ui->searchLineEdit, &QLineEdit::textChanged,
            this, &HistoryDialog::onSearchTextChanged);
    connect(ui->historyTable->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &HistoryDialog::onSelectionChanged);
    connect(ui->historyTable, &QTableWidget::itemDoubleClicked,
            this, [this]() { onOpenClicked(); });

    connect(ui->refreshButton, &QPushButton::clicked,
            this, &HistoryDialog::onRefreshClicked);
    connect(ui->openButton, &QPushButton::clicked,
            this, &HistoryDialog::onOpenClicked);
    connect(ui->copyTextButton, &QPushButton::clicked,
            this, &HistoryDialog::onCopyTextClicked);
    connect(ui->exportTxtButton, &QPushButton::clicked,
            this, &HistoryDialog::onExportTxtClicked);
    connect(ui->exportDocxButton, &QPushButton::clicked,
            this, &HistoryDialog::onExportDocxClicked);
    connect(ui->deleteButton, &QPushButton::clicked,
            this, &HistoryDialog::onDeleteClicked);
    connect(ui->clearAllButton, &QPushButton::clicked,
            this, &HistoryDialog::onClearAllClicked);

    if (m_db) {
        connect(m_db, &HistoryDatabase::recordAdded,
                this, &HistoryDialog::onRecordAddedDB);
        connect(m_db, &HistoryDatabase::recordDeleted,
                this, &HistoryDialog::onRecordDeletedDB);
        connect(m_db, &HistoryDatabase::databaseCleared,
                this, &HistoryDialog::onDatabaseClearedDB);
    }

    onRefreshClicked();
}

HistoryDialog::~HistoryDialog()
{
    delete ui;
}

QString HistoryDialog::formatDateTime(const QDateTime& dt) const
{
    if (!dt.isValid()) return "-";
    return dt.toString("yyyy-MM-dd HH:mm:ss");
}

QString HistoryDialog::languageDisplayName(const QString& langCode) const
{
    static const QMap<QString, QString> langMap = {
        {"chi_sim+eng", "简体中文 + 英文"},
        {"eng", "英文"},
        {"chi_sim", "简体中文"},
        {"chi_tra+eng", "繁体中文 + 英文"},
        {"chi_tra", "繁体中文"},
    };
    return langMap.value(langCode, langCode);
}

void HistoryDialog::populateTable(const QList<OcrHistoryRecord>& records)
{
    m_currentRecords = records;
    ui->historyTable->setSortingEnabled(false);
    ui->historyTable->setRowCount(records.size());

    for (int row = 0; row < records.size(); ++row) {
        const OcrHistoryRecord& r = records[row];

        auto* itemId = new QTableWidgetItem(QString::number(r.id));
        itemId->setData(Qt::UserRole, QVariant::fromValue(r.id));
        ui->historyTable->setItem(row, 0, itemId);

        ui->historyTable->setItem(row, 1, new QTableWidgetItem(r.fileName));
        ui->historyTable->setItem(row, 2, new QTableWidgetItem(languageDisplayName(r.language)));
        ui->historyTable->setItem(row, 3, new QTableWidgetItem(formatDateTime(r.createdAt)));
        ui->historyTable->setItem(row, 4, new QTableWidgetItem(r.filePath));
    }

    ui->historyTable->setSortingEnabled(true);
    ui->countLabel->setText(QString("共 %1 条记录").arg(records.size()));

    if (m_db) {
        ui->clearAllButton->setEnabled(m_db->count() > 0);
    }
    updateButtonsState();
}

OcrHistoryRecord HistoryDialog::currentSelectedRecord() const
{
    QList<QTableWidgetItem*> selected = ui->historyTable->selectedItems();
    if (selected.isEmpty()) return OcrHistoryRecord();

    int row = selected.first()->row();
    QTableWidgetItem* idItem = ui->historyTable->item(row, 0);
    if (!idItem) return OcrHistoryRecord();

    qint64 id = idItem->data(Qt::UserRole).toLongLong();
    for (const auto& r : m_currentRecords) {
        if (r.id == id) return r;
    }
    return OcrHistoryRecord();
}

void HistoryDialog::updateButtonsState()
{
    OcrHistoryRecord rec = currentSelectedRecord();
    bool hasSelection = rec.id > 0;

    ui->openButton->setEnabled(hasSelection);
    ui->copyTextButton->setEnabled(hasSelection && !rec.ocrText.isEmpty());
    ui->exportTxtButton->setEnabled(hasSelection && !rec.ocrText.isEmpty());
    ui->exportDocxButton->setEnabled(hasSelection && !rec.ocrText.isEmpty());
    ui->deleteButton->setEnabled(hasSelection);
}

void HistoryDialog::onSearchTextChanged(const QString& text)
{
    if (!m_db) return;

    QList<OcrHistoryRecord> records;
    if (text.trimmed().isEmpty()) {
        records = m_db->getAllRecords();
    } else {
        records = m_db->searchRecords(text.trimmed());
    }
    populateTable(records);
}

void HistoryDialog::onSelectionChanged()
{
    OcrHistoryRecord rec = currentSelectedRecord();
    if (rec.id > 0) {
        ui->previewTextEdit->setPlainText(rec.ocrText);
    } else {
        ui->previewTextEdit->clear();
    }
    updateButtonsState();
}

void HistoryDialog::onRefreshClicked()
{
    if (!m_db) return;
    QString keyword = ui->searchLineEdit->text().trimmed();
    QList<OcrHistoryRecord> records = keyword.isEmpty()
                                           ? m_db->getAllRecords()
                                           : m_db->searchRecords(keyword);
    populateTable(records);
    ui->previewTextEdit->clear();
}

void HistoryDialog::onOpenClicked()
{
    OcrHistoryRecord rec = currentSelectedRecord();
    if (rec.id <= 0) return;
    emit openRecordRequested(rec);
    accept();
}

void HistoryDialog::onCopyTextClicked()
{
    OcrHistoryRecord rec = currentSelectedRecord();
    if (rec.ocrText.isEmpty()) return;

    QApplication::clipboard()->setText(rec.ocrText);
    statusBar();
    QMessageBox::information(this, "复制成功", "识别文字已复制到剪贴板");
}

void HistoryDialog::onExportTxtClicked()
{
    OcrHistoryRecord rec = currentSelectedRecord();
    if (rec.id <= 0 || rec.ocrText.isEmpty()) return;

    QString defaultName = QString("%1_%2.txt")
                              .arg(rec.fileName.left(rec.fileName.lastIndexOf('.')))
                              .arg(rec.createdAt.toString("yyyyMMdd_HHmmss"));

    QString fileName = QFileDialog::getSaveFileName(
        this, "导出为 TXT",
        QDir::homePath() + "/" + defaultName,
        "文本文件 (*.txt)");

    if (fileName.isEmpty()) return;

    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        QMessageBox::critical(this, "错误", "无法打开文件写入");
        return;
    }
    QTextStream out(&file);
    out.setCodec("UTF-8");
    out << rec.ocrText;
    file.close();

    QMessageBox::information(this, "成功", "已导出为 TXT 文件");
    emit exportRecordRequested(rec, "txt");
}

void HistoryDialog::onExportDocxClicked()
{
    OcrHistoryRecord rec = currentSelectedRecord();
    if (rec.id <= 0 || rec.ocrText.isEmpty()) return;

    QString defaultName = QString("%1_%2.docx")
                              .arg(rec.fileName.left(rec.fileName.lastIndexOf('.')))
                              .arg(rec.createdAt.toString("yyyyMMdd_HHmmss"));

    QString fileName = QFileDialog::getSaveFileName(
        this, "导出为 DOCX",
        QDir::homePath() + "/" + defaultName,
        "Word 文档 (*.docx)");

    if (fileName.isEmpty()) return;

    emit exportRecordRequested(rec, "docx");
}

void HistoryDialog::onDeleteClicked()
{
    OcrHistoryRecord rec = currentSelectedRecord();
    if (rec.id <= 0) return;

    auto ret = QMessageBox::question(
        this, "删除记录",
        QString("确定要删除这条记录吗？\n文件名：%1\n识别时间：%2")
            .arg(rec.fileName)
            .arg(formatDateTime(rec.createdAt)),
        QMessageBox::Yes | QMessageBox::No);

    if (ret != QMessageBox::Yes) return;

    if (m_db && m_db->deleteRecord(rec.id)) {
        onRefreshClicked();
    } else {
        QMessageBox::critical(this, "错误", "删除失败：" + (m_db ? m_db->lastError() : "数据库未初始化"));
    }
}

void HistoryDialog::onClearAllClicked()
{
    int count = m_db ? m_db->count() : 0;
    if (count <= 0) return;

    auto ret = QMessageBox::warning(
        this, "清空全部",
        QString("确定要删除全部 %1 条历史记录吗？此操作无法撤销！").arg(count),
        QMessageBox::Yes | QMessageBox::No);

    if (ret != QMessageBox::Yes) return;

    if (m_db && m_db->clearAll()) {
        onRefreshClicked();
    } else {
        QMessageBox::critical(this, "错误", "清空失败");
    }
}

void HistoryDialog::onRecordAddedDB(qint64 id)
{
    Q_UNUSED(id);
    onRefreshClicked();
}

void HistoryDialog::onRecordDeletedDB(qint64 id)
{
    Q_UNUSED(id);
    onRefreshClicked();
}

void HistoryDialog::onDatabaseClearedDB()
{
    onRefreshClicked();
}
