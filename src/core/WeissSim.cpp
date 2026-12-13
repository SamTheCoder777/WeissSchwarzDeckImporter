#include "../database/LocalCardStore.h"
#include "../deckbuilder/DeckBuilderImages.h"
#include "../network/NetGuard.h"
#include <QCoreApplication>
#include <QFrame>
#include <QImage>
#include <QPixmap>
#include <QScreen>
#include <QSignalBlocker>
#include <QHeaderView>
#include <QListView>
#include <QTableWidget>
#include <QSortFilterProxyModel>
#include <QStringListModel>
#include "WeissSim.h"
#include <QAction>
#include <QPointer>
#include <QScrollArea>
#include <QTimer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>
#include <QStandardPaths>
#include <QtConcurrentRun>
#include <algorithm>
#include <atomic>
#include <memory>

namespace WeissSim {
namespace {

QString cardsPath(const QString &root) { return root + "/CardContent/Cards"; }
QString marker(QString root)
{
    QFile f(root + "/CardContent/last_card_update.txt");
    if (!f.open(QIODevice::ReadOnly) || f.size() > 256) return {};
    auto s = QString::fromUtf8(f.readAll()).trimmed();
    return QDateTime::fromString(s, Qt::ISODate).isValid() ? s : QString();
}

struct Parts { QString family, spelling, rarity; };

Parts parse(const QString &code)
{
    static const QRegularExpression re(
        R"(^([A-Z0-9_+&.]+)/([A-Z0-9_]+)-([A-Z_]*)([0-9]+)([^/\s]*)$)");
    const auto m = re.match(code.toUpper());
    if (!m.hasMatch()) return {};

    const QString printedSet = m.captured(2);
    QString set = printedSet;
    static const QRegularExpression tagged(
        R"(^(?:[A-Z]{2,}_?|[A-Z]_)([SW][0-9]+)$|^([SW][0-9]+)_?[A-Z]{2,}$)");
    const auto tag = tagged.match(set);
    if (tag.hasMatch())
        set = tag.capturedStart(1) >= 0 ? tag.captured(1) : tag.captured(2);

    const QString prefix = m.captured(3);
    QString series;
    if (prefix.startsWith("PR")) series = "PR";
    else if (prefix.startsWith('T') || prefix.startsWith('P')) series = prefix.left(1);

    return {m.captured(1) + "/" + set + "-" + series + m.captured(4),
            printedSet + "-" + prefix, m.captured(5)};
}

struct Inventory {
    QHash<QString,QString> exact;
    QHash<QString,QStringList> families;
    QString error;
    void add(QString code) {
        auto key = code.toUpper();
        if (exact.contains(key)) return;
        exact.insert(key,code);
        auto p = parse(code);
        if (!p.family.isEmpty()) families[p.family].append(code);
    }
    QString resolve(const QString &code, QStringList *choices = nullptr) const
    {
        if (choices) choices->clear();
        const auto hit = exact.value(code.toUpper());
        if (!hit.isEmpty()) return hit;
        const auto requested = parse(code);
        if (requested.family.isEmpty()) return {};

        const auto candidates = families.value(requested.family);
        QStringList best;
        int bestScore = 100;
        for (const auto &candidate : candidates) {
            const auto other = parse(candidate);
            const int tier = requested.rarity == other.rarity ? 0
                           : other.rarity.isEmpty() ? 1 : 2;
            const int score = tier * 2 + (requested.spelling == other.spelling ? 0 : 1);
            if (score < bestScore) {
                best.clear();
                bestScore = score;
            }
            if (score == bestScore) best.append(candidate);
        }
        if (best.size() == 1) return best.first();
        if (choices && !best.isEmpty()) {
            best.sort();
            *choices = best;
        }
        return {};
    }
};
using Data = std::shared_ptr<Inventory>;
using Cancel = std::shared_ptr<std::atomic_bool>;
Data scan(QString root, Cancel stop)
{
    auto db = std::make_shared<Inventory>();
    auto fail = [&](QString msg){ db->error = msg; return db; };
    static const QRegularExpression header(
        R"(^(?:Character|Event|Climax)(?:\s*:{1,2}\s*|\s+)([A-Za-z0-9_+&.]+/[A-Za-z0-9_]+-[A-Za-z_]*[0-9]+[^/\s]*)$)",
        QRegularExpression::CaseInsensitiveOption);
    QStringList dirs{cardsPath(root)};
    while (!dirs.isEmpty()) {
        QDir dir(dirs.takeLast());
        if (!dir.exists() || !dir.isReadable()) return fail("Cannot read " + dir.path());
        const auto entries = dir.entryInfoList(QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot,
                                               QDir::NoSort);
        for (const auto &info : entries) {
            if (stop->load()) return fail("Cancelled");
            if (info.isSymLink() || info.isJunction()) continue;
            if (info.isDir()) { dirs.append(info.filePath()); continue; }
            if (info.fileName().compare("CardData.txt",Qt::CaseInsensitive)) continue;
            QFile file(info.filePath());
            if (!file.open(QIODevice::ReadOnly))
                return fail(file.fileName() + "\n" + file.errorString());

            QTextStream stream(&file);
            stream.setAutoDetectUnicode(true);
            QString pending, line;
            int count = 0;
            while (stream.readLineInto(&line)) {
                if (stop->load()) return fail("Cancelled");
                const auto text = QStringView(line).trimmed();
                if (text.isEmpty() || text.startsWith(u"//")) continue;
                const auto match = header.matchView(text);
                if (match.hasMatch()) {
                    if (!pending.isEmpty())
                        return fail("Missing card body after "+pending+" in "+file.fileName());
                    pending = match.captured(1);
                } else if (!pending.isEmpty()) {
                    if (!text.compare(u"EndCard", Qt::CaseInsensitive))
                        return fail("Empty card record for "+pending+" in "+file.fileName());
                    db->add(pending);
                    ++count;
                    pending.clear();
                }
            }
            if (file.error()!=QFileDevice::NoError || !count || !pending.isEmpty())
                return fail("Incomplete or unsupported CardData file\n"+file.fileName());
        }
    }
    if (db->exact.isEmpty()) return fail("No card records found under "+cardsPath(root));
    return db;
}

QString cachePath(QString root)
{
    auto base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty()) return {};
    auto hash = QCryptographicHash::hash(root.toUtf8(), QCryptographicHash::Sha256).toHex();
    return base + "/weiss-sim/v3-" + QString::fromLatin1(hash) + ".dat";
}
QHash<QString,QPair<QString,Data>> memory;
bool persist(QString path, QString stamp, const Inventory &db)
{
    if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QByteArray bytes = stamp.toUtf8() + '\n';
    for (auto &code : db.exact) bytes += code.toUtf8() + '\n';
    auto hash = QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();
    QSaveFile f(path);
    bytes.prepend(hash + '\n');
    return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size() && f.commit();
}
void restore(QString root)
{
    if (memory.contains(root)) return;
    QFile f(cachePath(root));
    if (f.fileName().isEmpty() || !f.open(QIODevice::ReadOnly) || f.size()>64*1024*1024) return;
    auto hash = f.readLine().trimmed();
    auto bytes = f.readAll();
    if (hash!=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()) return;
    auto lines = QString::fromUtf8(bytes).split('\n');
    auto stamp = lines.takeFirst();
    auto db = std::make_shared<Inventory>();
    for (auto &code : lines) if (!code.isEmpty()) db->add(code);
    if (!db->exact.isEmpty()) memory.insert(root,{stamp,db});
}

constexpr auto title = "Weiss Simulator";
void warn(QWidget *parent, QString text)
{
    QMessageBox box(QMessageBox::Warning,title,{},QMessageBox::Ok,parent);
    box.setTextFormat(Qt::PlainText);
    box.setText(text);
    box.exec();
}
Data inventory(QWidget *parent, QString root, bool force=false)
{
    if (!QDir(cardsPath(root)).exists()) {
        warn(parent,"Choose the simulator folder containing CardContent/Cards in Settings.");
        return {};
    }
    restore(root);
    const auto old = memory.value(root);
    const auto stamp = marker(root);
    if (!force && old.second && !stamp.isEmpty() && old.first==stamp) return old.second;
    if (!force && (old.second || stamp.isEmpty())) {
        QMessageBox box(QMessageBox::Question,title,
            stamp.isEmpty() ? "The card update date is unavailable. Rebuild the card list now?"
                            : "Simulator card content has changed. Update the cached card list?",
            QMessageBox::Cancel,parent);
        auto *refresh = box.addButton("Update now", QMessageBox::AcceptRole);
        box.setDefaultButton(refresh);
        box.exec();
        if (box.clickedButton()!=refresh) return {};
    }
    auto stop = std::make_shared<std::atomic_bool>(false);
    QProgressDialog progress("Reading simulator cards…","Cancel",0,0,parent);
    progress.setMinimumDuration(0);
    progress.setWindowModality(Qt::ApplicationModal);
    QFutureWatcher<Data> watcher;
    QObject::connect(&watcher,&QFutureWatcher<Data>::finished,&progress,&QDialog::accept);
    watcher.setFuture(QtConcurrent::run([root,stop]{return scan(root,stop);}));
    if (progress.exec()!=QDialog::Accepted || progress.wasCanceled()) {
        stop->store(true);
        return {};
    }
    auto db = watcher.result();
    if (!db->error.isEmpty()) { warn(parent,db->error+"\nThe previous cache was kept."); return {}; }
    if (marker(root)!=stamp) {
        warn(parent,"Card content changed during the scan. Finish updating the simulator and try again.");
        return {};
    }
    memory.insert(root,{stamp,db});
    if (!persist(cachePath(root),stamp,*db))
        warn(parent,"The card list is available for this session only. The cache could not be saved.");
    return db;
}

QString safeName(QString name)
{
    name = name.trimmed().left(110);
    name.replace(QRegularExpression(R"rx([<>:"/\\|?*\x00-\x1f])rx"),"_");
    if (!name.isEmpty() && name.back().isHighSurrogate()) name.chop(1);
    name.remove(QRegularExpression("[. ]+$"));
    if (name.isEmpty()) name="My Deck";
    if (QRegularExpression(R"(^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\.|$))",
                           QRegularExpression::CaseInsensitiveOption).match(name).hasMatch())
        name.prepend('_');
    return name;
}

QString writeDeck(QString root, QString name, const QStringList &codes, QString &error)
{
    auto decks = root + "/Decks";
    if (!QDir().mkpath(decks)) { error="Cannot create "+decks; return {}; }
    auto base = safeName(name);
    for (int n=1;n<=10000;++n) {
        auto label = n==1 ? base : base+" ("+QString::number(n)+")";
        QFile f(decks+"/"+label+".txt");
        if (!f.open(QIODevice::WriteOnly|QIODevice::NewOnly)) {
            if (QFileInfo::exists(f.fileName())) continue;
            error=f.fileName()+"\n"+f.errorString();
            return {};
        }
        auto bytes = ("# WeissSim Deck\nName: " + label
                      + "\nDate: " + QDateTime::currentDateTime().toString("HH:mm  MM/dd/yyyy")
                      + "\nSleeve: \n\nCards:\n" + codes.join('\n') + "\n")
                         .toUtf8();
        if (f.write(bytes)!=bytes.size() || !f.flush()) {
            error="Cannot finish writing "+f.fileName()+"\n"+f.errorString();
            f.close();
            if (!f.remove()) error+="\nRemove the incomplete file before importing.";
            return {};
        }
        f.close();
        return f.fileName();
    }
    error="Too many files with this name. Choose a different deck name.";
    return {};
}

class SimCardPreview final : public QFrame
{
public:
    explicit SimCardPreview(const QString &title)
    {
        setObjectName("simPreview");
        setMinimumWidth(158);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        auto *stack = new QVBoxLayout(this);
        stack->setContentsMargins(8, 8, 8, 8);
        stack->setSpacing(4);
        auto *heading = new QLabel(title);
        heading->setAlignment(Qt::AlignCenter);
        heading->setStyleSheet("font-weight:600; color:#9dbfee;");
        stack->addWidget(heading);

        art_ = new QLabel;
        art_->setObjectName("artwork");
        art_->setFixedSize(138, 192);
        art_->setAlignment(Qt::AlignCenter);
        art_->setTextFormat(Qt::PlainText);
        art_->setWordWrap(true);
        art_->setStyleSheet("background:#191e26; color:#97a7be; border-radius:5px;");
        stack->addWidget(art_, 0, Qt::AlignCenter);
        code_ = new QLabel;
        name_ = new QLabel;
        for (auto *label : {code_, name_}) {
            label->setTextFormat(Qt::PlainText);
            label->setAlignment(Qt::AlignCenter);
            label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            label->setFixedHeight(label->fontMetrics().height() + 3);
            stack->addWidget(label);
        }
        code_->setStyleSheet("font-weight:600; color:#f0f5ff;");
        name_->setStyleSheet("color:#acb9cc;");
        delay_.setSingleShot(true);
        connect(&delay_, &QTimer::timeout, this, [this] { load(); });
        selectCode({});
    }

    ~SimCardPreview() override
    {
        ++generation_;
        cancelRequest();
    }

    void selectCode(const QString &code)
    {
        if (generation_ && current_ == code)
            return;
        ++generation_;
        delay_.stop();
        cancelRequest();
        current_ = code;
        caption(code_, code);
        caption(name_, {});
        art_->setText(code.isEmpty() ? "No card selected" : "Loading…");
        if (!code.isEmpty())
            delay_.start(140);
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QFrame::resizeEvent(event);
        caption(code_, current_);
        caption(name_, name_->toolTip());
    }

private:
    void caption(QLabel *label, const QString &text)
    {
        label->setToolTip(text);
        label->setText(label->fontMetrics().elidedText(
            text, Qt::ElideRight, qMax(1, width() - 22)));
    }

    void cancelRequest()
    {
        const auto id = request_;
        request_ = 0;
        if (id)
            NetGuard::instance().cancel(id);
    }

    void load()
    {
        const QString path = QCoreApplication::applicationDirPath() + "/weiss-db.sqlite";
        QString error;
        const auto card = LocalCardStore::cardByCode(path, current_, QStringLiteral("EN"), &error);
        const auto picture = card.value("picture").toString().trimmed();
        if (card.value("cardCode").toString().compare(current_, Qt::CaseInsensitive) != 0) {
            art_->setText("No exact artwork in local database");
            return;
        }
        caption(name_, card.value("cardName").toString());
        if (picture.isEmpty()) {
            art_->setText("Artwork unavailable");
            return;
        }
        const auto generation = generation_;
        request_ = DeckBuilderImages::load(picture, this,
            [this, generation](const QImage &image, const QString &) {
                if (generation != generation_)
                    return;
                request_ = 0;
                if (image.isNull()) {
                    art_->setText("Artwork unavailable");
                    return;
                }
                const auto scale = art_->devicePixelRatioF();
                auto pixmap = QPixmap::fromImage(image.scaled(
                    art_->size() * scale, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                pixmap.setDevicePixelRatio(scale);
                art_->setPixmap(pixmap);
            });
    }

    QTimer delay_;
    QLabel *art_, *code_, *name_;
    QString current_;
    quint64 generation_ = 0, request_ = 0;
};

bool reviewCodes(QWidget *parent, const Inventory &db, const QStringList &copies,
                 QStringList &output)
{
    QStringList keys;
    QHash<QString, int> counts;
    QHash<QString, QString> initial, chosen;
    for (const auto &raw : copies) {
        const auto key = raw.trimmed();
        if (!counts.contains(key)) {
            keys.append(key);
            initial.insert(key, db.resolve(key));
        }
        ++counts[key];
    }
    chosen = initial;
    auto priority = [&](const QString &key) {
        const auto match = initial.value(key);
        return match.isEmpty() ? 0 : match != key ? 1 : 2;
    };
    std::stable_sort(keys.begin(), keys.end(), [&](const QString &a, const QString &b) {
        return priority(a) < priority(b);
    });

    QDialog dialog(parent);
    dialog.setWindowTitle("Review simulator cards");
    dialog.resize(QSize(1060, 740).boundedTo(
        dialog.screen()->availableGeometry().size() - QSize(32, 60)));
    dialog.setStyleSheet(R"(
        QDialog { background:#1e2127; color:#e8ecf3; }
        QLabel { color:#d2d9e4; }
        QFrame#simPreview { background:#252b35; border:1px solid #394554; border-radius:8px; }
        QListView::item:hover:!selected { background:#303b4b; }
        QPushButton#applySim:enabled { background:#324e72; color:#e7f2ff; }
        QPushButton#applySim:hover:enabled { background:#406596; }
        QTableWidget, QListView, QLineEdit {
            background:#252a32; color:#edf2fa; border:1px solid #404958;
            border-radius:6px; selection-background-color:#334f73; selection-color:white;
        }
        QHeaderView::section { background:#303642; color:#cdd9eb; border:0; padding:8px; }
        QListView::item { padding:6px; }
        QLineEdit { padding:7px; }
        QPushButton { background:#343e4e; color:#edf2fa; padding:8px 14px; border-radius:5px; }
        QPushButton:hover { background:#445570; }
        QPushButton#saveSim { background:#286acd; color:white; }
        QPushButton:disabled { background:#30343b; color:#8994a6; }
    )");
    QVBoxLayout layout(&dialog);
    layout.setContentsMargins(18,18,18,16);
    layout.setSpacing(10);
    auto *heading = new QLabel("Review simulator cards");
    heading->setStyleSheet("font-size:18px; font-weight:600");
    layout.addWidget(heading);
    layout.addWidget(new QLabel("Select a row to change all its copies. Your original deck stays unchanged."));
    auto *body = new QHBoxLayout;
    layout.addLayout(body,1);
    auto *table = new QTableWidget(int(keys.size()), 4);
    body->addWidget(table, 3);
    table->setHorizontalHeaderLabels({"Qty","Original","Simulator","Status"});
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(34);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    for (int col : {0,3})
        table->horizontalHeader()->setSectionResizeMode(col,QHeaderView::ResizeToContents);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setShowGrid(false);
    table->setWordWrap(false);
    for (int i=0; i<keys.size(); ++i) {
        const auto &key = keys.at(i);
        table->setItem(i,0,new QTableWidgetItem(QString::number(counts.value(key))));
        table->setItem(i,1,new QTableWidgetItem(key.isEmpty() ? "(empty)" : key));
        table->item(i,1)->setToolTip(key);
        table->setItem(i,2,new QTableWidgetItem);
        table->setItem(i,3,new QTableWidgetItem);
    }
    auto *side = new QVBoxLayout;
    body->addLayout(side,2);
    auto *comparison = new QHBoxLayout;
    auto *original = new SimCardPreview("Original");
    auto *candidate = new SimCardPreview("Simulator preview");
    comparison->addWidget(original);
    comparison->addWidget(candidate);
    side->addLayout(comparison);
    side->addWidget(new QLabel("Available in Weiss Simulator"));
    auto *search = new QLineEdit;
    search->setClearButtonEnabled(true);
    search->setPlaceholderText("Search by card code");
    side->addWidget(search);
    auto *list = new QListView;
    list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list->setUniformItemSizes(true);
    side->addWidget(list,1);
    auto codes = db.exact.values();
    codes.sort(Qt::CaseInsensitive);
    auto *source = new QStringListModel(codes,list);
    auto *filter = new QSortFilterProxyModel(list);
    filter->setSourceModel(source);
    filter->setFilterCaseSensitivity(Qt::CaseInsensitive);
    list->setModel(filter);
    auto *apply = new QPushButton("Use selected card");
    auto *reset = new QPushButton("Reset this row");
    apply->setObjectName("applySim");
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(apply, 1);
    buttons->addWidget(reset);
    side->addLayout(buttons);
    auto *footer = new QHBoxLayout;
    layout.addLayout(footer);
    auto *summary = new QLabel;
    footer->addWidget(summary,1);
    auto *cancel = new QPushButton("Cancel");
    auto *save = new QPushButton("Save deck");
    save->setObjectName("saveSim");
    for (auto *button : {cancel,save,apply,reset}) button->setAutoDefault(false);
    footer->addWidget(cancel);
    footer->addWidget(save);
    auto update = [&] {
        int missing=0, changed=0;
        for (int i=0;i<keys.size();++i) {
            const auto &key=keys.at(i);
            const auto mapped=chosen.value(key);
            const bool empty=mapped.isEmpty();
            if (empty) ++missing;
            else if (mapped!=key) ++changed;
            auto *cell=table->item(i,2);
            cell->setText(empty ? QStringLiteral("Choose a card") : mapped);
            cell->setToolTip(mapped);
            auto *status=table->item(i,3);
            status->setText(empty ? "Required" : mapped!=initial.value(key) ? "Edited"
                            : mapped==key ? "Exact" : "Suggested");
            status->setForeground(QColor(empty ? "#ff998c" : mapped==key ? "#89d3ac" : "#a2caff"));
        }
        summary->setText(QString("%1 cards   •   %2 codes changed   •   %3 unresolved")
                         .arg(copies.size()).arg(changed).arg(missing));
        save->setEnabled(missing==0);
    };
    QObject::connect(list->selectionModel(), &QItemSelectionModel::currentChanged,
                     candidate, [candidate](const QModelIndex &index, const QModelIndex &) {
        candidate->selectCode(index.data().toString());
    });
    auto narrow = [&] {
        filter->setFilterFixedString(search->text().trimmed());
        const auto idx=filter->index(0,0);
        list->setCurrentIndex(idx);
        candidate->selectCode(idx.data().toString());
        apply->setEnabled(idx.isValid());
        apply->setText(idx.isValid() ? "Use selected card" : "No matches");
    };
    QObject::connect(search,&QLineEdit::textChanged,&dialog,narrow);
    auto showRow = [&](int row) {
        if (row < 0 || row >= keys.size()) return;
        const auto key = keys.at(row);
        original->selectCode(key);
        const auto family = parse(key).family;
        const auto preferred = chosen.value(key);
        QString query = family.isEmpty() ? key : family.section('-',0,0);
        if (!preferred.isEmpty() && !preferred.contains(query, Qt::CaseInsensitive))
            query = preferred.section('-', 0, 0);
        const QSignalBlocker block(search);
        search->setText(query);
        narrow();
        if (!preferred.isEmpty()) {
            const auto idx = filter->mapFromSource(source->index(codes.indexOf(preferred),0));
            if (idx.isValid()) {
                list->setCurrentIndex(idx);
                list->scrollTo(idx);
                candidate->selectCode(preferred);
            }
        }
        search->selectAll();
    };
    QObject::connect(table, &QTableWidget::currentCellChanged, &dialog, showRow);
    auto replace = [&] {
        const auto i=table->currentRow();
        const auto idx=list->currentIndex();
        if (i<0 || !idx.isValid()) return;
        const auto value=idx.data().toString();
        if (value.isEmpty() || db.exact.value(value.toUpper())!=value) return;
        chosen[keys.at(i)]=value;
        update();
    };
    QObject::connect(apply,&QPushButton::clicked,&dialog,replace);
    QObject::connect(list,&QListView::activated,&dialog,replace);
    QObject::connect(reset,&QPushButton::clicked,&dialog,[&] {
        if (table->currentRow()<0) return;
        const auto key=keys.at(table->currentRow());
        chosen[key]=initial.value(key);
        showRow(table->currentRow());
        update();
    });
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(save,&QPushButton::clicked,&dialog,&QDialog::accept);
    table->setCurrentCell(0,1);
    update();
    if (dialog.exec()!=QDialog::Accepted) return false;
    for (const auto &raw : copies) {
        const auto code=chosen.value(raw.trimmed());
        if (code.isEmpty() || db.exact.value(code.toUpper())!=code) return false;
        output.append(code);
    }
    return true;
}

// The desktop app has one Settings page and one sidebar.
QPointer<QAction> settingsAction;
QPointer<QPushButton> browseButton;

void showSetup(QWidget *parent, const QString &root)
{
    QMessageBox box(QMessageBox::Warning, title, {}, QMessageBox::Cancel, parent);
    box.setTextFormat(Qt::PlainText);
    box.setText(root.trimmed().isEmpty()
        ? "Choose your Weiss Simulator folder before exporting."
        : "The saved Weiss Simulator folder is unavailable or incomplete.");
    box.setInformativeText(
        "In Settings, choose the simulator install folder containing CardContent/Cards."
        "\nThen return here and export again.");
    auto *open = box.addButton("Open Settings", QMessageBox::AcceptRole);
    box.setDefaultButton(open);
    box.setEscapeButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != open || !settingsAction) return;

    QTimer::singleShot(0, settingsAction.data(), [] {
        if (!settingsAction) return;
        settingsAction->trigger();
        if (!browseButton) return;
        QTimer::singleShot(0, browseButton.data(), [] {
            auto *button = browseButton.data();
            if (!button) return;
            for (auto *w = button->parentWidget(); w; w = w->parentWidget()) {
                if (auto *scroll = qobject_cast<QScrollArea *>(w)) {
                    scroll->ensureWidgetVisible(button, 24, 90);
                    break;
                }
            }
            button->setFocus(Qt::TabFocusReason);
        });
    });
}
} // namespace

void setSettingsAction(QAction *action)
{
    settingsAction = action;
}

QWidget *settingsRow(QWidget *parent, const QString &root, std::function<void(QString)> save)
{
    auto row = new QWidget(parent);
    auto layout = new QHBoxLayout(row);
    layout->addWidget(new QLabel("Weiss Simulator",row));
    auto field = new QLineEdit(root,row);
    field->setReadOnly(true);
    field->setPlaceholderText("choose the simulator install folder containing CardContent/Cards. "
                              "eg) C:\\Games\\Weiss-Sim-0.7.9.7");
    layout->addWidget(field,1);
    auto button = [&](QString label) {
        auto b = new QPushButton(label,row);
        b->setObjectName("actionGhost");
        layout->addWidget(b);
        return b;
    };
    auto browse=button("Browse…"), rebuild=button("Refresh cards"), clear=button("Clear");
    browseButton = browse;
    rebuild->setEnabled(!root.isEmpty());
    QObject::connect(browse,&QPushButton::clicked,row,[=] {
        auto path=QFileDialog::getExistingDirectory(row,"Select Weiss Simulator",field->text());
        if (path.isEmpty()) return;
        path=QFileInfo(path).canonicalFilePath();
        if (path.isEmpty() || !QDir(cardsPath(path)).exists()) {
            warn(row,
                 "In Settings, choose the simulator install folder containing CardContent/Cards.");
            return;
        }
        field->setText(path);
        save(path);
        rebuild->setEnabled(true);
    });
    QObject::connect(clear,&QPushButton::clicked,row,[=]{
        field->clear();
        rebuild->setEnabled(false);
        save({});
    });
    QObject::connect(rebuild,&QPushButton::clicked,row,[=]{
        if (auto db=inventory(row,field->text(),true))
            QMessageBox::information(row,title,QString("Cached %1 unique card codes.").arg(db->exact.size()));
    });
    return row;
}

bool exportDeck(QWidget *parent, const QString &root, QString name, const QStringList &copies)
{
    if (copies.isEmpty()) { warn(parent,"There are no cards to export."); return false; }
    const auto path = root.trimmed().isEmpty() ? QString() : QFileInfo(root).canonicalFilePath();
    const QFileInfo cards(cardsPath(path));
    if (path.isEmpty() || !cards.isDir() || !cards.isReadable()) {
        showSetup(parent, root);
        return false;
    }
    bool ok=false;
    name=QInputDialog::getText(parent,title,"Deck filename (without .txt)",QLineEdit::Normal,
                               name,&ok).trimmed();
    if (!ok || name.isEmpty()) return false;
    if (name.endsWith(".txt",Qt::CaseInsensitive)) name.chop(4);
    auto db=inventory(parent,path);
    if (!db) return false;
    const auto stamp = memory.value(path).first;
    QStringList output;
    if (!reviewCodes(parent,*db,copies,output)) return false;
    if (marker(path)!=stamp) {
        warn(parent,"Simulator cards changed during review. Refresh cards and export again.");
        return false;
    }
    QString error;
    if (!QDir(cardsPath(path)).exists()) {
        warn(parent,"The simulator folder is no longer available.");
        return false;
    }
    auto file=writeDeck(path,name,output,error);
    if (file.isEmpty()) { warn(parent,error); return false; }
    QMessageBox::information(parent,title,QString("Saved %1 cards to\n%2").arg(output.size()).arg(file));
    return true;
}
} // namespace WeissSim
