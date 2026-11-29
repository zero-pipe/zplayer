#ifndef ZP_DATASET_STORE_H
#define ZP_DATASET_STORE_H

#include <QString>
#include <QVector>

#include "analysis/analyzer.h"

class QSqlDatabase;

namespace zp {

// UI 显示语言：数据层始终双语（name=模型用 ASCII，zh=中文），界面只按当前
// 语言取一种，避免同一屏中英混排。默认中文（面向普通用户）。
enum class DisplayLang { Zh, En };

// One captured hard sample (a frame + the boxes the model predicted on it).
struct SampleRecord {
    QString id;          // frame base name (no path)
    QString framePath;   // absolute path to the saved image
    QString labelPath;   // absolute path to the YOLO label file
    QString channel;     // human name of the source channel
    QString reason;      // "low_conf" | "manual"
    double pts = -1.0;   // media time
    bool done = false;   // already reviewed / labelled
    QVector<AnalysisBox> boxes;          // 当前（人工确认后）的框
    QVector<AnalysisBox> deletedBoxes;   // 被人工删除的 AI 框（审计用，不进训练）
    QString reviewedAt;  // ISO 时间，保存时的审核时间（空 = 未审核）
    int reviewMs = -1;   // 本张审核耗时（从打开到保存，-1 未知）
};

// A project class. `id` is stable inside the dataset (COCO ids for the built-in
// person/car/dog, unused ids for custom classes like 安全帽); `name` is the
// ASCII name written to data.yaml / the trained model, `zh` the UI label.
struct ClassDef {
    int id = -1;
    QString name;
    QString zh;
};

// Local, single-machine dataset of failed / suspicious frames.
// 元数据存 SQLite（<root>/dataset.db），图片与 YOLO 标签仍是文件
// （训练管线直接读文件最快）。旧的 manifest.jsonl 在首次打开时自动导入。
class DatasetStore {
public:
    static DatasetStore &instance();

    void setRoot(const QString &root);
    QString root() const { return m_root; }

    QString framesDir() const;
    QString labelsDir() const;
    QString dbPath() const;
    void ensureDirs() const;

    // ---- 显示语言（存 QSettings，全局一份）----
    static DisplayLang uiLang();
    static void setUiLang(DisplayLang lang);
    QString displayName(const ClassDef &c) const;   // 按当前语言取一个名字

    // Unique path for a new frame belonging to `channel`.
    QString newFramePath(const QString &channel) const;

    // Record an already-written frame image + its predicted boxes.
    SampleRecord add(const QString &framePath, const QString &channel, double pts,
                     const QString &reason, const QVector<AnalysisBox> &boxes);

    QVector<SampleRecord> load() const;
    // 整库重写（导入/清理等批量场景）。
    void rewrite(const QVector<SampleRecord> &records) const;
    // 保存单条样本（含人工修正、删除记录、审核时间）。
    bool updateRecord(const SampleRecord &rec) const;

    // Write the (edited) boxes as a YOLO txt next to the frame.
    bool saveLabels(const SampleRecord &rec, const QVector<AnalysisBox> &boxes) const;

    // ---- project class table ----
    QVector<ClassDef> classes() const;
    void setClasses(const QVector<ClassDef> &classes);
    QString className(int id) const;          // display label for an id
    int classIndex(int id) const;             // YOLO index in the current table (-1 unknown)
    // Append a class if the name is new. Returns its id, or -1 + error.
    int addClass(const QString &name, const QString &zh, QString *error = nullptr);

    // Export a train/val YOLO dataset (images + labels + data.yaml) to outDir.
    // Split is grouped by channel so frames from one camera do not leak across
    // the train/val boundary.
    bool exportYolo(const QString &outDir, double valRatio, QString *error) const;

    int count() const;          // cached count of samples
    void refreshCount();
    void clear();

    // ---- 审计辅助 ----
    // 该框是否被人工改过类别（AI 原判与当前类别不同）。
    static bool isCorrected(const AnalysisBox &b);

private:
    DatasetStore();
    QString sanitize(const QString &s) const;
    QString manifestPath_legacy() const;   // 旧版 manifest.jsonl（仅用于迁移）
    bool openDb() const;
    void ensureSchema() const;
    void migrateFromJsonl() const;

    QString m_root;
    mutable int m_count = 0;
};

} // namespace zp

#endif // ZP_DATASET_STORE_H
