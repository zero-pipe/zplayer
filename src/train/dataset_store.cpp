#include "train/dataset_store.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTextStream>
#include <QVariant>

#include <algorithm>

namespace zp {

namespace {

const char *kConn = "zp_dataset";
const char *kLangKey = "ai/uiLang";

QSqlDatabase db()
{
    return QSqlDatabase::database(QString::fromLatin1(kConn), false);
}

// Built-in classes keep their COCO ids so samples captured before the class
// table existed (0=人, 2=车, 16=狗) keep their meaning.
QVector<ClassDef> defaultClasses()
{
    return {
        {0, QStringLiteral("person"), QString::fromUtf8("人")},
        {2, QStringLiteral("car"), QString::fromUtf8("车")},
        {16, QStringLiteral("dog"), QString::fromUtf8("狗")},
    };
}

QJsonObject boxToJson(const AnalysisBox &b)
{
    QJsonObject o;
    o.insert(QStringLiteral("cls"), b.classId);
    o.insert(QStringLiteral("label"), b.label);
    o.insert(QStringLiteral("score"), double(b.score));
    o.insert(QStringLiteral("x"), b.rect.x());
    o.insert(QStringLiteral("y"), b.rect.y());
    o.insert(QStringLiteral("w"), b.rect.width());
    o.insert(QStringLiteral("h"), b.rect.height());
    if (b.boxId >= 0) {
        o.insert(QStringLiteral("boxId"), b.boxId);
    }
    if (b.aiClassId != -2) {
        o.insert(QStringLiteral("aiCls"), b.aiClassId);
        o.insert(QStringLiteral("aiScore"), double(b.aiScore));
    }
    return o;
}

AnalysisBox boxFromJson(const QJsonObject &o)
{
    AnalysisBox b;
    b.classId = o.value(QStringLiteral("cls")).toInt(-1);
    b.label = o.value(QStringLiteral("label")).toString();
    b.score = float(o.value(QStringLiteral("score")).toDouble());
    b.rect = QRectF(o.value(QStringLiteral("x")).toDouble(),
                    o.value(QStringLiteral("y")).toDouble(),
                    o.value(QStringLiteral("w")).toDouble(),
                    o.value(QStringLiteral("h")).toDouble());
    b.boxId = o.value(QStringLiteral("boxId")).toInt(-1);
    b.aiClassId = o.value(QStringLiteral("aiCls")).toInt(-2);
    b.aiScore = float(o.value(QStringLiteral("aiScore")).toDouble(-1.0));
    return b;
}

QString nowIso()
{
    return QDateTime::currentDateTime().toString(Qt::ISODate);
}

} // namespace

DatasetStore &DatasetStore::instance()
{
    static DatasetStore s;
    return s;
}

DatasetStore::DatasetStore()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    m_root = QDir(base).filePath(QStringLiteral("dataset"));
    // Dev/CI hook: point the dataset at a throwaway directory for screenshots
    // and smoke tests without touching the user's real samples.
    const QString envRoot = qEnvironmentVariable("ZP_DATASET_DIR");
    if (!envRoot.trimmed().isEmpty()) {
        m_root = envRoot;
    } else {
        const QString saved = QSettings().value(QStringLiteral("ai/datasetRoot")).toString();
        if (!saved.trimmed().isEmpty()) {
            m_root = saved;
        }
    }
    ensureDirs();
    if (openDb()) {
        ensureSchema();
        migrateFromJsonl();
    }
    refreshCount();
}

void DatasetStore::setRoot(const QString &root)
{
    if (root.trimmed().isEmpty()) {
        return;
    }
    m_root = root;
    QSettings().setValue(QStringLiteral("ai/datasetRoot"), root);
    ensureDirs();
    if (openDb()) {
        ensureSchema();
        migrateFromJsonl();
    }
    refreshCount();
}

QString DatasetStore::framesDir() const { return QDir(m_root).filePath(QStringLiteral("frames")); }
QString DatasetStore::labelsDir() const { return QDir(m_root).filePath(QStringLiteral("labels")); }
QString DatasetStore::dbPath() const { return QDir(m_root).filePath(QStringLiteral("dataset.db")); }
QString DatasetStore::manifestPath_legacy() const { return QDir(m_root).filePath(QStringLiteral("manifest.jsonl")); }

DisplayLang DatasetStore::uiLang()
{
    const QString v = QSettings().value(QString::fromLatin1(kLangKey), QStringLiteral("zh")).toString();
    return v.compare(QLatin1String("en"), Qt::CaseInsensitive) == 0 ? DisplayLang::En
                                                                     : DisplayLang::Zh;
}

void DatasetStore::setUiLang(DisplayLang lang)
{
    QSettings().setValue(QString::fromLatin1(kLangKey),
                         lang == DisplayLang::En ? QStringLiteral("en") : QStringLiteral("zh"));
}

QString DatasetStore::displayName(const ClassDef &c) const
{
    if (uiLang() == DisplayLang::En) {
        return c.name.isEmpty() ? c.zh : c.name;
    }
    return c.zh.isEmpty() ? c.name : c.zh;
}

bool DatasetStore::openDb() const
{
    if (QSqlDatabase::contains(QString::fromLatin1(kConn))) {
        QSqlDatabase old = QSqlDatabase::database(QString::fromLatin1(kConn), false);
        if (old.isOpen()) {
            const QString name = old.databaseName();
            old.close();
            if (QFileInfo(name).absoluteFilePath() == QFileInfo(dbPath()).absoluteFilePath()) {
                old.open();
                return old.isOpen();
            }
        }
        QSqlDatabase::removeDatabase(QString::fromLatin1(kConn));
    }
    QSqlDatabase d = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                               QString::fromLatin1(kConn));
    d.setDatabaseName(dbPath());
    if (!d.open()) {
        qWarning().noquote() << "[dataset] 无法打开数据库:" << d.lastError().text();
        return false;
    }
    return true;
}

void DatasetStore::ensureSchema() const
{
    QSqlDatabase d = db();
    if (!d.isOpen()) {
        return;
    }
    QSqlQuery q(d);
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS samples("
        "  id TEXT PRIMARY KEY,"
        "  ord INTEGER NOT NULL DEFAULT 0,"
        "  frame TEXT NOT NULL,"
        "  channel TEXT NOT NULL DEFAULT '',"
        "  reason TEXT NOT NULL DEFAULT '',"
        "  pts REAL NOT NULL DEFAULT -1,"
        "  done INTEGER NOT NULL DEFAULT 0,"
        "  reviewed_at TEXT NOT NULL DEFAULT '',"
        "  review_ms INTEGER NOT NULL DEFAULT -1)"));
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS boxes("
        "  rid INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  sample_id TEXT NOT NULL,"
        "  box_id INTEGER NOT NULL DEFAULT -1,"
        "  cls INTEGER NOT NULL DEFAULT -1,"
        "  ai_cls INTEGER NOT NULL DEFAULT -2,"
        "  ai_score REAL NOT NULL DEFAULT -1,"
        "  score REAL NOT NULL DEFAULT 0,"
        "  label TEXT NOT NULL DEFAULT '',"
        "  x REAL NOT NULL, y REAL NOT NULL, w REAL NOT NULL, h REAL NOT NULL,"
        "  deleted INTEGER NOT NULL DEFAULT 0)"));
    q.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_boxes_sample ON boxes(sample_id)"));
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS classes("
        "  id INTEGER PRIMARY KEY, name TEXT NOT NULL DEFAULT '', zh TEXT NOT NULL DEFAULT '')"));

    QSqlQuery n(d);
    n.exec(QStringLiteral("SELECT COUNT(*) FROM classes"));
    if (n.next() && n.value(0).toInt() == 0) {
        // 优先迁移旧的 classes.json，否则写内置类别。
        QFile f(QDir(m_root).filePath(QStringLiteral("classes.json")));
        bool migrated = false;
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QJsonArray arr = QJsonDocument::fromJson(f.readAll()).array();
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                QSqlQuery ins(d);
                ins.prepare(QStringLiteral(
                    "INSERT OR IGNORE INTO classes(id,name,zh) VALUES(?,?,?)"));
                ins.addBindValue(o.value(QStringLiteral("id")).toInt(-1));
                ins.addBindValue(o.value(QStringLiteral("name")).toString());
                ins.addBindValue(o.value(QStringLiteral("zh")).toString());
                ins.exec();
                migrated = true;
            }
        }
        if (!migrated) {
            for (const ClassDef &c : defaultClasses()) {
                QSqlQuery ins(d);
                ins.prepare(QStringLiteral(
                    "INSERT OR IGNORE INTO classes(id,name,zh) VALUES(?,?,?)"));
                ins.addBindValue(c.id);
                ins.addBindValue(c.name);
                ins.addBindValue(c.zh);
                ins.exec();
            }
        }
    }
}

void DatasetStore::migrateFromJsonl() const
{
    QSqlDatabase d = db();
    if (!d.isOpen()) {
        return;
    }
    QSqlQuery n(d);
    n.exec(QStringLiteral("SELECT COUNT(*) FROM samples"));
    if (n.next() && n.value(0).toInt() > 0) {
        return;   // 已有数据，不重复迁移
    }
    QFile f(manifestPath_legacy());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }
    d.transaction();
    int ord = 0;
    QTextStream ts(&f);
    ts.setCodec("UTF-8");
    while (!ts.atEnd()) {
        const QString line = ts.readLine().trimmed();
        if (line.isEmpty()) {
            continue;
        }
        const QJsonObject o = QJsonDocument::fromJson(line.toUtf8()).object();
        SampleRecord rec;
        rec.id = o.value(QStringLiteral("id")).toString();
        rec.framePath = o.value(QStringLiteral("frame")).toString();
        rec.channel = o.value(QStringLiteral("channel")).toString();
        rec.reason = o.value(QStringLiteral("reason")).toString();
        rec.pts = o.value(QStringLiteral("pts")).toDouble();
        rec.done = o.value(QStringLiteral("done")).toBool();
        const QJsonArray arr = o.value(QStringLiteral("boxes")).toArray();
        for (const QJsonValue &v : arr) {
            rec.boxes.append(boxFromJson(v.toObject()));
        }
        QSqlQuery s(d);
        s.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO samples(id,ord,frame,channel,reason,pts,done)"
            " VALUES(?,?,?,?,?,?,?)"));
        s.addBindValue(rec.id);
        s.addBindValue(ord++);
        s.addBindValue(rec.framePath);
        s.addBindValue(rec.channel);
        s.addBindValue(rec.reason);
        s.addBindValue(rec.pts);
        s.addBindValue(rec.done ? 1 : 0);
        s.exec();
        for (const AnalysisBox &b : rec.boxes) {
            QSqlQuery bi(d);
            bi.prepare(QStringLiteral(
                "INSERT INTO boxes(sample_id,box_id,cls,ai_cls,ai_score,score,label,"
                "x,y,w,h,deleted) VALUES(?,?,?,?,?,?,?,?,?,?,?,0)"));
            bi.addBindValue(rec.id);
            bi.addBindValue(b.boxId);
            bi.addBindValue(b.classId);
            bi.addBindValue(b.aiClassId);
            bi.addBindValue(double(b.aiScore));
            bi.addBindValue(double(b.score));
            bi.addBindValue(b.label);
            bi.addBindValue(b.rect.x());
            bi.addBindValue(b.rect.y());
            bi.addBindValue(b.rect.width());
            bi.addBindValue(b.rect.height());
            bi.exec();
        }
    }
    d.commit();
    qInfo().noquote() << "[dataset] 已从 manifest.jsonl 迁移样本到 dataset.db";
}

int DatasetStore::count() const { return m_count; }

void DatasetStore::refreshCount()
{
    m_count = 0;
    QSqlDatabase d = db();
    if (!d.isOpen()) {
        return;
    }
    QSqlQuery q(d);
    q.exec(QStringLiteral("SELECT COUNT(*) FROM samples"));
    if (q.next()) {
        m_count = q.value(0).toInt();
    }
}

QString DatasetStore::sanitize(const QString &s) const
{
    QString out = s.isEmpty() ? QStringLiteral("cam") : s;
    for (int i = 0; i < out.size(); ++i) {
        const QChar c = out.at(i);
        if (!c.isLetterOrNumber() && c != QLatin1Char('-') && c != QLatin1Char('_')) {
            out[i] = QLatin1Char('_');
        }
    }
    return out;
}

QString DatasetStore::newFramePath(const QString &channel) const
{
    ensureDirs();
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    const QString q = QStringLiteral("%1_%2.jpg").arg(sanitize(channel), stamp);
    return QDir(framesDir()).filePath(q);
}

void DatasetStore::ensureDirs() const
{
    QDir().mkpath(framesDir());
    QDir().mkpath(labelsDir());
}

bool DatasetStore::isCorrected(const AnalysisBox &b)
{
    return b.aiClassId >= 0 && b.classId != b.aiClassId;
}

SampleRecord DatasetStore::add(const QString &framePath, const QString &channel, double pts,
                               const QString &reason, const QVector<AnalysisBox> &boxes)
{
    ensureDirs();
    SampleRecord rec;
    rec.id = QFileInfo(framePath).completeBaseName();
    rec.framePath = framePath;
    rec.labelPath = QDir(labelsDir()).filePath(rec.id + QStringLiteral(".txt"));
    rec.channel = channel;
    rec.reason = reason;
    rec.pts = pts;
    rec.done = false;
    rec.boxes = boxes;

    QSqlDatabase d = db();
    if (!d.isOpen()) {
        return rec;
    }
    QSqlQuery maxOrd(d);
    maxOrd.exec(QStringLiteral("SELECT COALESCE(MAX(ord)+1, 0) FROM samples"));
    const int ord = maxOrd.next() ? maxOrd.value(0).toInt() : 0;
    QSqlQuery s(d);
    s.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO samples(id,ord,frame,channel,reason,pts,done)"
        " VALUES(?,?,?,?,?,?,0)"));
    s.addBindValue(rec.id);
    s.addBindValue(ord);
    s.addBindValue(rec.framePath);
    s.addBindValue(rec.channel);
    s.addBindValue(rec.reason);
    s.addBindValue(rec.pts);
    s.exec();
    for (const AnalysisBox &b : boxes) {
        QSqlQuery bi(d);
        bi.prepare(QStringLiteral(
            "INSERT INTO boxes(sample_id,box_id,cls,ai_cls,ai_score,score,label,"
            "x,y,w,h,deleted) VALUES(?,?,?,?,?,?,?,?,?,?,?,0)"));
        bi.addBindValue(rec.id);
        bi.addBindValue(b.boxId);
        bi.addBindValue(b.classId);
        bi.addBindValue(b.aiClassId);
        bi.addBindValue(double(b.aiScore));
        bi.addBindValue(double(b.score));
        bi.addBindValue(b.label);
        bi.addBindValue(b.rect.x());
        bi.addBindValue(b.rect.y());
        bi.addBindValue(b.rect.width());
        bi.addBindValue(b.rect.height());
        bi.exec();
    }
    ++m_count;
    return rec;
}

namespace {
void insertBoxes(const QSqlDatabase &d, const QString &sampleId,
                 const QVector<AnalysisBox> &boxes, bool deleted)
{
    for (const AnalysisBox &b : boxes) {
        QSqlQuery bi(d);
        bi.prepare(QStringLiteral(
            "INSERT INTO boxes(sample_id,box_id,cls,ai_cls,ai_score,score,label,"
            "x,y,w,h,deleted) VALUES(?,?,?,?,?,?,?,?,?,?,?,?)"));
        bi.addBindValue(sampleId);
        bi.addBindValue(b.boxId);
        bi.addBindValue(b.classId);
        bi.addBindValue(b.aiClassId);
        bi.addBindValue(double(b.aiScore));
        bi.addBindValue(double(b.score));
        bi.addBindValue(b.label);
        bi.addBindValue(b.rect.x());
        bi.addBindValue(b.rect.y());
        bi.addBindValue(b.rect.width());
        bi.addBindValue(b.rect.height());
        bi.addBindValue(deleted ? 1 : 0);
        bi.exec();
    }
}

void loadBoxes(const QSqlDatabase &d, SampleRecord &rec)
{
    QSqlQuery q(d);
    q.prepare(QStringLiteral(
        "SELECT box_id,cls,ai_cls,ai_score,score,label,x,y,w,h,deleted"
        " FROM boxes WHERE sample_id=? ORDER BY rid"));
    q.addBindValue(rec.id);
    q.exec();
    while (q.next()) {
        AnalysisBox b;
        b.boxId = q.value(0).toInt();
        b.classId = q.value(1).toInt();
        b.aiClassId = q.value(2).toInt();
        b.aiScore = float(q.value(3).toDouble());
        b.score = float(q.value(4).toDouble());
        b.label = q.value(5).toString();
        b.rect = QRectF(q.value(6).toDouble(), q.value(7).toDouble(),
                        q.value(8).toDouble(), q.value(9).toDouble());
        if (q.value(10).toInt() != 0) {
            rec.deletedBoxes.append(b);
        } else {
            rec.boxes.append(b);
        }
    }
}
} // namespace

QVector<SampleRecord> DatasetStore::load() const
{
    QVector<SampleRecord> out;
    QSqlDatabase d = db();
    if (!d.isOpen()) {
        return out;
    }
    QSqlQuery q(d);
    q.exec(QStringLiteral(
        "SELECT id,frame,channel,reason,pts,done,reviewed_at,review_ms"
        " FROM samples ORDER BY ord"));
    while (q.next()) {
        SampleRecord rec;
        rec.id = q.value(0).toString();
        rec.framePath = q.value(1).toString();
        rec.channel = q.value(2).toString();
        rec.reason = q.value(3).toString();
        rec.pts = q.value(4).toDouble();
        rec.done = q.value(5).toInt() != 0;
        rec.reviewedAt = q.value(6).toString();
        rec.reviewMs = q.value(7).toInt();
        rec.labelPath = QDir(labelsDir()).filePath(rec.id + QStringLiteral(".txt"));
        loadBoxes(d, rec);
        out.append(rec);
    }
    return out;
}

bool DatasetStore::updateRecord(const SampleRecord &rec) const
{
    QSqlDatabase d = db();
    if (!d.isOpen()) {
        return false;
    }
    d.transaction();
    QSqlQuery up(d);
    up.prepare(QStringLiteral(
        "UPDATE samples SET frame=?,channel=?,reason=?,pts=?,done=?,reviewed_at=?,review_ms=?"
        " WHERE id=?"));
    up.addBindValue(rec.framePath);
    up.addBindValue(rec.channel);
    up.addBindValue(rec.reason);
    up.addBindValue(rec.pts);
    up.addBindValue(rec.done ? 1 : 0);
    up.addBindValue(rec.reviewedAt);
    up.addBindValue(rec.reviewMs);
    up.addBindValue(rec.id);
    up.exec();
    if (up.numRowsAffected() == 0) {
        QSqlQuery maxOrd(d);
        maxOrd.exec(QStringLiteral("SELECT COALESCE(MAX(ord)+1, 0) FROM samples"));
        const int ord = maxOrd.next() ? maxOrd.value(0).toInt() : 0;
        QSqlQuery ins(d);
        ins.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO samples(id,ord,frame,channel,reason,pts,done,"
            "reviewed_at,review_ms) VALUES(?,?,?,?,?,?,?,?,?)"));
        ins.addBindValue(rec.id);
        ins.addBindValue(ord);
        ins.addBindValue(rec.framePath);
        ins.addBindValue(rec.channel);
        ins.addBindValue(rec.reason);
        ins.addBindValue(rec.pts);
        ins.addBindValue(rec.done ? 1 : 0);
        ins.addBindValue(rec.reviewedAt);
        ins.addBindValue(rec.reviewMs);
        ins.exec();
    }
    QSqlQuery del(d);
    del.prepare(QStringLiteral("DELETE FROM boxes WHERE sample_id=?"));
    del.addBindValue(rec.id);
    del.exec();
    insertBoxes(d, rec.id, rec.boxes, false);
    insertBoxes(d, rec.id, rec.deletedBoxes, true);
    return d.commit();
}

void DatasetStore::rewrite(const QVector<SampleRecord> &records) const
{
    QSqlDatabase d = db();
    if (!d.isOpen()) {
        return;
    }
    d.transaction();
    QSqlQuery(d).exec(QStringLiteral("DELETE FROM boxes"));
    QSqlQuery(d).exec(QStringLiteral("DELETE FROM samples"));
    int ord = 0;
    for (const SampleRecord &rec : records) {
        QSqlQuery ins(d);
        ins.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO samples(id,ord,frame,channel,reason,pts,done,"
            "reviewed_at,review_ms) VALUES(?,?,?,?,?,?,?,?,?)"));
        ins.addBindValue(rec.id);
        ins.addBindValue(ord++);
        ins.addBindValue(rec.framePath);
        ins.addBindValue(rec.channel);
        ins.addBindValue(rec.reason);
        ins.addBindValue(rec.pts);
        ins.addBindValue(rec.done ? 1 : 0);
        ins.addBindValue(rec.reviewedAt);
        ins.addBindValue(rec.reviewMs);
        ins.exec();
        insertBoxes(d, rec.id, rec.boxes, false);
        insertBoxes(d, rec.id, rec.deletedBoxes, true);
    }
    d.commit();
    m_count = records.size();
}

QVector<ClassDef> DatasetStore::classes() const
{
    QVector<ClassDef> out;
    QSqlDatabase d = db();
    if (!d.isOpen()) {
        return defaultClasses();
    }
    QSqlQuery q(d);
    q.exec(QStringLiteral("SELECT id,name,zh FROM classes ORDER BY id"));
    while (q.next()) {
        ClassDef c;
        c.id = q.value(0).toInt();
        c.name = q.value(1).toString();
        c.zh = q.value(2).toString();
        if (c.id >= 0 && (!c.name.isEmpty() || !c.zh.isEmpty())) {
            out.append(c);
        }
    }
    return out.isEmpty() ? defaultClasses() : out;
}

void DatasetStore::setClasses(const QVector<ClassDef> &classes)
{
    QSqlDatabase d = db();
    if (!d.isOpen()) {
        return;
    }
    d.transaction();
    QSqlQuery(d).exec(QStringLiteral("DELETE FROM classes"));
    for (const ClassDef &c : classes) {
        QSqlQuery ins(d);
        ins.prepare(QStringLiteral("INSERT INTO classes(id,name,zh) VALUES(?,?,?)"));
        ins.addBindValue(c.id);
        ins.addBindValue(c.name);
        ins.addBindValue(c.zh);
        ins.exec();
    }
    d.commit();
}

QString DatasetStore::className(int id) const
{
    for (const ClassDef &c : classes()) {
        if (c.id == id) {
            return displayName(c);
        }
    }
    return id >= 0 ? QString::number(id) : QString();
}

int DatasetStore::classIndex(int id) const
{
    const QVector<ClassDef> cls = classes();
    for (int i = 0; i < cls.size(); ++i) {
        if (cls[i].id == id) {
            return i;
        }
    }
    return -1;
}

int DatasetStore::addClass(const QString &name, const QString &zh, QString *error)
{
    const QString ascii = name.trimmed();
    const QString display = zh.trimmed();
    if (ascii.isEmpty() && display.isEmpty()) {
        if (error) {
            *error = QStringLiteral("类别名不能为空");
        }
        return -1;
    }
    QVector<ClassDef> cls = classes();
    for (const ClassDef &c : cls) {
        if (!display.isEmpty() && c.zh.compare(display, Qt::CaseInsensitive) == 0) {
            if (error) {
                *error = QStringLiteral("类别已存在");
            }
            return -1;
        }
        if (!ascii.isEmpty() && c.name.compare(ascii, Qt::CaseInsensitive) == 0) {
            if (error) {
                *error = QStringLiteral("类别已存在");
            }
            return -1;
        }
    }
    int nextId = 80;   // stay clear of the COCO id range
    for (const ClassDef &c : cls) {
        nextId = qMax(nextId, c.id + 1);
    }
    ClassDef c;
    c.id = nextId;
    c.name = ascii.isEmpty() ? QStringLiteral("class_%1").arg(nextId) : ascii;
    c.zh = display;
    cls.append(c);
    setClasses(cls);
    return c.id;
}

bool DatasetStore::saveLabels(const SampleRecord &rec, const QVector<AnalysisBox> &boxes) const
{
    ensureDirs();
    QFile f(rec.labelPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    QTextStream ts(&f);
    for (const AnalysisBox &b : boxes) {
        const int idx = classIndex(b.classId);
        if (idx < 0) {
            continue;   // not in the project class table -> not a valid label
        }
        const double cx = b.rect.x() + b.rect.width() / 2.0;
        const double cy = b.rect.y() + b.rect.height() / 2.0;
        ts << idx << ' ' << QString::number(cx, 'f', 6) << ' '
           << QString::number(cy, 'f', 6) << ' '
           << QString::number(b.rect.width(), 'f', 6) << ' '
           << QString::number(b.rect.height(), 'f', 6) << '\n';
    }
    return true;
}

bool DatasetStore::exportYolo(const QString &outDir, double valRatio, QString *error) const
{
    const QVector<SampleRecord> recs = load();
    if (recs.isEmpty()) {
        if (error) {
            *error = QStringLiteral("没有可导出的样本");
        }
        return false;
    }

    // Group records by channel; assign whole channels to val to avoid leakage.
    QStringList channels;
    for (const SampleRecord &r : recs) {
        if (!channels.contains(r.channel)) {
            channels.append(r.channel);
        }
    }
    channels.sort();
    QSet<QString> valChannels;
    const int valCount = qMax(1, int(channels.size() * qBound(0.0, valRatio, 0.5) + 0.5));
    for (int i = 0; i < valCount && i < channels.size(); ++i) {
        valChannels.insert(channels.at(i));
    }

    const QDir rootDir(outDir);
    if (!QDir().mkpath(outDir)) {
        if (error) {
            *error = QStringLiteral("无法创建导出目录");
        }
        return false;
    }
    QDir().mkpath(rootDir.filePath(QStringLiteral("images/train")));
    QDir().mkpath(rootDir.filePath(QStringLiteral("images/val")));
    QDir().mkpath(rootDir.filePath(QStringLiteral("labels/train")));
    QDir().mkpath(rootDir.filePath(QStringLiteral("labels/val")));

    // Project classes -> contiguous YOLO indices (0..N-1). Custom classes
    // (安全帽 etc.) ride along the same mapping, so retraining needs no extra
    // COCO assumptions.
    const QVector<ClassDef> cls = classes();
    QHash<int, int> idxOf;
    for (int i = 0; i < cls.size(); ++i) {
        idxOf.insert(cls[i].id, i);
    }

    int nTrain = 0;
    int nVal = 0;
    int skippedBoxes = 0;
    for (const SampleRecord &r : recs) {
        if (r.boxes.isEmpty() || !QFileInfo::exists(r.framePath)) {
            continue;
        }
        const bool isVal = valChannels.contains(r.channel);
        const QString imgDir = isVal ? QStringLiteral("images/val") : QStringLiteral("images/train");
        const QString lblDir = isVal ? QStringLiteral("labels/val") : QStringLiteral("labels/train");
        const QString imgName = QFileInfo(r.framePath).fileName();
        const QString imgDst = rootDir.filePath(imgDir + QLatin1Char('/') + imgName);
        if (!QFileInfo::exists(imgDst)) {
            QFile::copy(r.framePath, imgDst);
        }
        QFile lf(rootDir.filePath(lblDir + QLatin1Char('/') + QFileInfo(imgName).completeBaseName()
                                  + QStringLiteral(".txt")));
        if (lf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            QTextStream ts(&lf);
            for (const AnalysisBox &b : r.boxes) {
                const int idx = idxOf.value(b.classId, -1);
                if (idx < 0) {
                    ++skippedBoxes;
                    continue;
                }
                const double cx = b.rect.x() + b.rect.width() / 2.0;
                const double cy = b.rect.y() + b.rect.height() / 2.0;
                ts << idx << ' ' << QString::number(cx, 'f', 6) << ' '
                   << QString::number(cy, 'f', 6) << ' '
                   << QString::number(b.rect.width(), 'f', 6) << ' '
                   << QString::number(b.rect.height(), 'f', 6) << '\n';
            }
        }
        if (isVal) {
            ++nVal;
        } else {
            ++nTrain;
        }
    }

    if (nTrain == 0) {
        if (error) {
            *error = QStringLiteral("训练集为空");
        }
        return false;
    }

    // data.yaml uses ASCII names (stable for ultralytics); classes.txt carries
    // the display names (Chinese for custom classes) for the detector UI.
    const int nc = cls.size();
    QFile yaml(rootDir.filePath(QStringLiteral("data.yaml")));
    if (!yaml.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (error) {
            *error = QStringLiteral("无法写 data.yaml");
        }
        return false;
    }
    {
        QTextStream ts(&yaml);
        ts.setCodec("UTF-8");
        ts << "path: " << QDir(outDir).absolutePath().replace('\\', '/') << '\n';
        ts << "train: images/train\nval: images/val\n";
        ts << "nc: " << nc << '\n';
        ts << "names:\n";
        for (int i = 0; i < nc; ++i) {
            QString name = cls[i].name;
            if (name.isEmpty()) {
                name = QStringLiteral("class_%1").arg(i);
            }
            ts << "  " << i << ": " << name << '\n';
        }
    }
    yaml.close();

    QFile clsFile(rootDir.filePath(QStringLiteral("classes.txt")));
    if (clsFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QTextStream ts(&clsFile);
        ts.setCodec("UTF-8");
        for (int i = 0; i < nc; ++i) {
            ts << (cls[i].zh.isEmpty() ? cls[i].name : cls[i].zh) << '\n';
        }
    }
    clsFile.close();

    if (skippedBoxes > 0) {
        qWarning().noquote()
            << QStringLiteral("[dataset] %1 个标注框的类别不在类别表中，已跳过").arg(skippedBoxes);
    }
    return true;
}

void DatasetStore::clear()
{
    QDir fd(framesDir());
    for (const QString &file : fd.entryList(QDir::Files)) {
        fd.remove(file);
    }
    QDir ld(labelsDir());
    for (const QString &file : ld.entryList(QDir::Files)) {
        ld.remove(file);
    }
    QSqlDatabase d = db();
    if (d.isOpen()) {
        d.transaction();
        QSqlQuery(d).exec(QStringLiteral("DELETE FROM boxes"));
        QSqlQuery(d).exec(QStringLiteral("DELETE FROM samples"));
        d.commit();
    }
    m_count = 0;
}

} // namespace zp
