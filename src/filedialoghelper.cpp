#include "filedialoghelper.h"

#include "libfmqt.h"
#include "filedialog.h"

#include <QCoreApplication>
#include <QWindow>
#include <QDebug>
#include <QtGlobal>

#include <memory>

using namespace Qt::Literals::StringLiterals;

namespace Fm {

inline static const QString viewModeToString(Fm::FolderView::ViewMode value);
inline static Fm::FolderView::ViewMode viewModeFromString(const QString& str);

inline static const QString sortColumnToString(FolderModel::ColumnId value);
inline static FolderModel::ColumnId sortColumnFromString(const QString str);

inline static const QString sortOrderToString(Qt::SortOrder order);
inline static Qt::SortOrder sortOrderFromString(const QString str);

FileDialogHelper::FileDialogHelper() :
    settings_{QSettings::UserScope, "lxqt"_L1, "filedialog"_L1} {
    // Since checking for custom folder icons depends on showing of thumbnails, first
    // check the latter; otherwise, it will be too late for not searching for the dot
    // files inside sub-folders, especially when the folder is remote and native but
    // not recognized as a remote directory (like Google drive).
    settings_.beginGroup ("View"_L1);
    bool showThumbnails = settings_.value("ShowThumbnails"_L1, true).toBool();
    settings_.endGroup();

    // can only be used after libfm-qt initialization
    dlg_ = std::unique_ptr<Fm::FileDialog>(new Fm::FileDialog(nullptr, FilePath::homeDir(), showThumbnails));
    connect(dlg_.get(), &Fm::FileDialog::accepted, [this]() {
        saveSettings();
        accept();
    });
    connect(dlg_.get(), &Fm::FileDialog::rejected, [this]() {
        saveSettings();
        reject();
    });

    connect(dlg_.get(), &Fm::FileDialog::fileSelected, this, &FileDialogHelper::fileSelected);
    connect(dlg_.get(), &Fm::FileDialog::filesSelected, this, &FileDialogHelper::filesSelected);
    connect(dlg_.get(), &Fm::FileDialog::currentChanged, this, &FileDialogHelper::currentChanged);
    connect(dlg_.get(), &Fm::FileDialog::directoryEntered, this, &FileDialogHelper::directoryEntered);
    connect(dlg_.get(), &Fm::FileDialog::filterSelected, this, &FileDialogHelper::filterSelected);
}

FileDialogHelper::~FileDialogHelper() {
}

void FileDialogHelper::exec() {
    dlg_->exec();
}

bool FileDialogHelper::show(Qt::WindowFlags windowFlags, Qt::WindowModality windowModality, QWindow* parent) {
    dlg_->winId(); // without this, sometimes windowHandle() will return nullptr

    dlg_->setWindowFlags(windowFlags);
    dlg_->setWindowModality(windowModality);

    // Reference: KDE implementation in kdeplatformfiledialoghelper.cpp
    dlg_->windowHandle()->setTransientParent(parent);

    applyOptions();

    loadSettings();
    // central positioning with respect to the parent window
    if(parent && parent->isVisible()) {
        dlg_->move(parent->x() + (parent->width() - dlg_->width()) / 2,
                   parent->y() + (parent->height() - dlg_->height()) / 2);
    }

    dlg_->show(); // see styleHint()
    dlg_->setFocus();
    return true;
}

void FileDialogHelper::hide() {
    dlg_->hide();
}

bool FileDialogHelper::defaultNameFilterDisables() const {
    return false;
}

void FileDialogHelper::setDirectory(const QUrl& directory) {
    dlg_->setDirectory(directory);
}

QUrl FileDialogHelper::directory() const {
    return dlg_->directory();
}

void FileDialogHelper::selectFile(const QUrl& filename) {
    dlg_->selectFile(filename);
}

QList<QUrl> FileDialogHelper::selectedFiles() const {
    return dlg_->selectedFiles();
}

void FileDialogHelper::setFilter() {
    // FIXME: what's this?
    // The gtk+ 3 file dialog helper in Qt5 update options in this method.
    applyOptions();
}

void FileDialogHelper::selectNameFilter(const QString& filter) {
    dlg_->selectNameFilter(filter);
}

QString FileDialogHelper::selectedMimeTypeFilter() const {
    return dlg_->selectedMimeTypeFilter();
}

void FileDialogHelper::selectMimeTypeFilter(const QString& filter) {
    dlg_->selectMimeTypeFilter(filter);
}

QString FileDialogHelper::selectedNameFilter() const {
    return dlg_->selectedNameFilter();
}

bool FileDialogHelper::isSupportedUrl(const QUrl& url) const {
    return dlg_->isSupportedUrl(url);
}

QVariant FileDialogHelper::styleHint(StyleHint hint) const {
    // NOTE: This is required for preventing the dialog UI from being blocked when shown.
    // Previously it was shown by using QTimer::singleShot as a workaround.
    return hint == DialogIsQtWindow ? true : QPlatformFileDialogHelper::styleHint(hint);
}

void FileDialogHelper::applyOptions() {
    auto& opt = options();

    // set title
    if(opt->windowTitle().isEmpty()) {
        dlg_->setWindowTitle(opt->acceptMode() == QFileDialogOptions::AcceptOpen ? tr("Open File")
                                                                                 : tr("Save File"));
    }
    else {
        dlg_->setWindowTitle(opt->windowTitle());
    }

    dlg_->setFilter(opt->filter());
    dlg_->setFileMode(QFileDialog::FileMode(opt->fileMode()));
    dlg_->setAcceptMode(QFileDialog::AcceptMode(opt->acceptMode())); // also sets a default label for accept button
    // bool useDefaultNameFilters() const;
    dlg_->setNameFilters(opt->nameFilters());
    if(!opt->mimeTypeFilters().empty()) {
        dlg_->setMimeTypeFilters(opt->mimeTypeFilters());
    }

    dlg_->setDefaultSuffix(opt->defaultSuffix());
    // QStringList history() const;

    // explicitly set labels
    for(int i = 0; i < QFileDialogOptions::DialogLabelCount; ++i) {
        auto label = static_cast<QFileDialogOptions::DialogLabel>(i);
        if(opt->isLabelExplicitlySet(label)) {
            dlg_->setLabelText(static_cast<QFileDialog::DialogLabel>(label), opt->labelText(label));
        }
    }

    auto url = opt->initialDirectory();
    if(url.isValid()) {
        dlg_->setDirectory(url);
    }


    auto filter = opt->initiallySelectedMimeTypeFilter();
    if(!filter.isEmpty()) {
        selectMimeTypeFilter(filter);
    }
    else {
        filter = opt->initiallySelectedNameFilter();
        if(!filter.isEmpty()) {
            selectNameFilter(opt->initiallySelectedNameFilter());
        }
    }

    const auto selectedFiles = opt->initiallySelectedFiles();
    for(const auto& selectedFile: selectedFiles) {
        selectFile(selectedFile);
    }
    // QStringList supportedSchemes() const;
}

static const QString viewModeToString(Fm::FolderView::ViewMode value) {
    QString ret;
    switch(value) {
    case Fm::FolderView::DetailedListMode:
    default:
        ret = "Detailed"_L1;
        break;
    case Fm::FolderView::CompactMode:
        ret = "Compact"_L1;
        break;
    case Fm::FolderView::IconMode:
        ret = "Icon"_L1;
        break;
    case Fm::FolderView::ThumbnailMode:
        ret = "Thumbnail"_L1;
        break;
    }
    return ret;
}

Fm::FolderView::ViewMode viewModeFromString(const QString& str) {
    Fm::FolderView::ViewMode ret;
    if(str == "Detailed"_L1) {
        ret = Fm::FolderView::DetailedListMode;
    }
    else if(str == "Compact"_L1) {
        ret = Fm::FolderView::CompactMode;
    }
    else if(str == "Icon"_L1) {
        ret = Fm::FolderView::IconMode;
    }
    else if(str == "Thumbnail"_L1) {
        ret = Fm::FolderView::ThumbnailMode;
    }
    else {
        ret = Fm::FolderView::DetailedListMode;
    }
    return ret;
}

static Fm::FolderModel::ColumnId sortColumnFromString(const QString str) {
    Fm::FolderModel::ColumnId ret;
    if(str == "name"_L1) {
        ret = Fm::FolderModel::ColumnFileName;
    }
    else if(str == "type"_L1) {
        ret = Fm::FolderModel::ColumnFileType;
    }
    else if(str == "size"_L1) {
        ret = Fm::FolderModel::ColumnFileSize;
    }
    else if(str == "mtime"_L1) {
        ret = Fm::FolderModel::ColumnFileMTime;
    }
    else if(str == "crtime"_L1) {
        ret = Fm::FolderModel::ColumnFileCrTime;
    }
    else if(str == "dtime"_L1) {
        ret = Fm::FolderModel::ColumnFileDTime;
    }
    else if(str == "owner"_L1) {
        ret = Fm::FolderModel::ColumnFileOwner;
    }
    else if(str == "group"_L1) {
        ret = Fm::FolderModel::ColumnFileGroup;
    }
    else {
        ret = Fm::FolderModel::ColumnFileName;
    }
    return ret;
}

static const QString sortColumnToString(Fm::FolderModel::ColumnId value) {
    QString ret;
    switch(value) {
    case Fm::FolderModel::ColumnFileName:
    default:
        ret = "name"_L1;
        break;
    case Fm::FolderModel::ColumnFileType:
        ret = "type"_L1;
        break;
    case Fm::FolderModel::ColumnFileSize:
        ret = "size"_L1;
        break;
    case Fm::FolderModel::ColumnFileMTime:
        ret = "mtime"_L1;
        break;
    case Fm::FolderModel::ColumnFileCrTime:
        ret = "crtime"_L1;
        break;
    case Fm::FolderModel::ColumnFileDTime:
        ret = "dtime"_L1;
        break;
    case Fm::FolderModel::ColumnFileOwner:
        ret = "owner"_L1;
        break;
    case Fm::FolderModel::ColumnFileGroup:
        ret = "group"_L1;
        break;
    }
    return ret;
}

static const QString sortOrderToString(Qt::SortOrder order) {
    return (order == Qt::DescendingOrder ? "descending"_L1 : "ascending"_L1);
}

static Qt::SortOrder sortOrderFromString(const QString str) {
    return (str == "descending"_L1 ? Qt::DescendingOrder : Qt::AscendingOrder);
}

void FileDialogHelper::loadSettings() {
    settings_.beginGroup ("Sizes"_L1);
    dlg_->resize(settings_.value("WindowSize"_L1, QSize(700, 500)).toSize());
    dlg_->setSplitterPos(settings_.value("SplitterPos"_L1, 200).toInt());
    settings_.endGroup();

    settings_.beginGroup ("View"_L1);
    dlg_->setViewMode(viewModeFromString(settings_.value("Mode"_L1, "Detailed"_L1).toString()));
    dlg_->sort(sortColumnFromString(settings_.value("SortColumn"_L1).toString()), sortOrderFromString(settings_.value("SortOrder"_L1).toString()));
    dlg_->setSortFolderFirst(settings_.value("SortFolderFirst"_L1, true).toBool());
    dlg_->setSortHiddenLast(settings_.value("SortHiddenLast"_L1, false).toBool());
    dlg_->setSortCaseSensitive(settings_.value("SortCaseSensitive"_L1, false).toBool());
    dlg_->setShowHidden(settings_.value("ShowHidden"_L1, false).toBool());

    dlg_->setShowThumbnails(settings_.value("ShowThumbnails"_L1, true).toBool());
    dlg_->setNoItemTooltip(settings_.value("NoItemTooltip"_L1, false).toBool());
    dlg_->setScrollPerPixel(settings_.value("ScrollPerPixel"_L1, true).toBool());

    dlg_->setBigIconSize(settings_.value("BigIconSize"_L1, 48).toInt());
    dlg_->setSmallIconSize(settings_.value("SmallIconSize"_L1, 24).toInt());
    dlg_->setThumbnailIconSize(settings_.value("ThumbnailIconSize"_L1, 128).toInt());

    const QList<QVariant> hiddenColumns = settings_.value("HiddenColumns"_L1).toList();
    QList<int> l;
    for(auto width : hiddenColumns) {
        l << width.toInt();
    }
    dlg_->setHiddenColumns(l);
    settings_.endGroup();

    settings_.beginGroup("Places"_L1);
    QStringList hiddenPlacesList = settings_.value("HiddenPlaces"_L1).toStringList();
    QSet<QString> hiddenPlacesSet = QSet<QString>(hiddenPlacesList.begin(), hiddenPlacesList.end());
    dlg_->setHiddenPlaces(hiddenPlacesSet);
    settings_.endGroup();
}

// This also prevents redundant writings whenever a file dialog is closed without a change in its settings_.
void FileDialogHelper::saveSettings() {
    settings_.beginGroup ("Sizes"_L1);
    QSize windowSize = dlg_->size();
    if(settings_.value("WindowSize"_L1) != windowSize) { // no redundant write
        settings_.setValue("WindowSize"_L1, windowSize);
    }
    int splitterPos = dlg_->splitterPos();
    if(settings_.value("SplitterPos"_L1) != splitterPos) {
        settings_.setValue("SplitterPos"_L1, splitterPos);
    }
    settings_.endGroup();

    settings_.beginGroup ("View"_L1);
    QString mode = viewModeToString(dlg_->viewMode());
    if(settings_.value("Mode"_L1) != mode) {
        settings_.setValue("Mode"_L1, mode);
    }
    QString sortColumn = sortColumnToString(static_cast<Fm::FolderModel::ColumnId>(dlg_->sortColumn()));
    if(settings_.value("SortColumn"_L1) != sortColumn) {
        settings_.setValue("SortColumn"_L1, sortColumn);
    }
    QString sortOrder = sortOrderToString(dlg_->sortOrder());
    if(settings_.value("SortOrder"_L1) != sortOrder) {
        settings_.setValue("SortOrder"_L1, sortOrder);
    }
    bool sortFolderFirst = dlg_->sortFolderFirst();
    if(settings_.value("SortFolderFirst"_L1).toBool() != sortFolderFirst) {
        settings_.setValue("SortFolderFirst"_L1, sortFolderFirst);
    }
    bool sortHiddenLast = dlg_->sortHiddenLast();
    if(settings_.value("SortHiddenLast"_L1).toBool() != sortHiddenLast) {
        settings_.setValue("SortHiddenLast"_L1, sortHiddenLast);
    }
    bool sortCaseSensitive = dlg_->sortCaseSensitive();
    if(settings_.value("SortCaseSensitive"_L1).toBool() != sortCaseSensitive) {
        settings_.setValue("SortCaseSensitive"_L1, sortCaseSensitive);
    }
    bool showHidden = dlg_->showHidden();
    if(settings_.value("ShowHidden"_L1).toBool() != showHidden) {
        settings_.setValue("ShowHidden"_L1, showHidden);
    }

    bool showThumbnails = dlg_->showThumbnails();
    if(settings_.value("ShowThumbnails"_L1).toBool() != showThumbnails) {
        settings_.setValue("ShowThumbnails"_L1, showThumbnails);
    }
    bool noItemTooltip = dlg_->noItemTooltip();
    if(settings_.value("NoItemTooltip"_L1).toBool() != noItemTooltip) {
        settings_.setValue("NoItemTooltip"_L1, noItemTooltip);
    }
    bool scrollPerPixel = dlg_->scrollPerPixel();
    if(settings_.value("ScrollPerPixel"_L1).toBool() != scrollPerPixel) {
        settings_.setValue("ScrollPerPixel"_L1, scrollPerPixel);
    }

    int size = dlg_->bigIconSize();
    if(settings_.value("BigIconSize"_L1).toInt() != size) {
        settings_.setValue("BigIconSize"_L1, size);
    }
    size = dlg_->smallIconSize();
    if(settings_.value("SmallIconSize"_L1).toInt() != size) {
        settings_.setValue("SmallIconSize"_L1, size);
    }
    size = dlg_->thumbnailIconSize();
    if(settings_.value("ThumbnailIconSize"_L1).toInt() != size) {
        settings_.setValue("ThumbnailIconSize"_L1, size);
    }

    QList<int> columns = dlg_->getHiddenColumns();
    std::sort(columns.begin(), columns.end());
    QList<QVariant> hiddenColumns;
    for(int i = 0; i < columns.size(); ++i) {
        hiddenColumns << QVariant(columns.at(i));
    }
    if(settings_.value("HiddenColumns"_L1).toList() != hiddenColumns) {
        settings_.setValue("HiddenColumns"_L1, hiddenColumns);
    }
    settings_.endGroup();

    settings_.beginGroup("Places"_L1);
    QSet<QString> hiddenPlaces = dlg_->getHiddenPlaces();
    if(hiddenPlaces.isEmpty()) { // don't save "@Invalid()"
        settings_.remove("HiddenPlaces"_L1);
    }
    else {
        QStringList hiddenPlacesList = settings_.value("HiddenPlaces"_L1).toStringList();
        QSet<QString> hiddenPlacesSet = QSet<QString>(hiddenPlacesList.begin(), hiddenPlacesList.end());
        if (hiddenPlaces != hiddenPlacesSet) {
            QStringList sl(hiddenPlaces.begin(), hiddenPlaces.end());
            settings_.setValue("HiddenPlaces"_L1, sl);
        }
    }
    settings_.endGroup();
}

/*
FileDialogPlugin::FileDialogPlugin() {

}

QPlatformFileDialogHelper *FileDialogPlugin::createHelper() {
    return new FileDialogHelper();
}
*/

} // namespace Fm


QPlatformFileDialogHelper *createFileDialogHelper() {
    // When a process has this environment set, that means glib event loop integration is disabled.
    // In this case, libfm just won't work. So let's disable the file dialog helper and return nullptr.
    if(qgetenv("QT_NO_GLIB") == "1") {
        return nullptr;
    }

    static std::unique_ptr<Fm::LibFmQt> libfmQtContext_;
    if(!libfmQtContext_) {
        // initialize libfm-qt only once
        libfmQtContext_ = std::unique_ptr<Fm::LibFmQt>{new Fm::LibFmQt()};
        // add translations
        QCoreApplication::installTranslator(libfmQtContext_.get()->translator());
    }
    return new Fm::FileDialogHelper{};
}
