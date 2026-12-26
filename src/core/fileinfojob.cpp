#include "fileinfojob.h"
#include "fileinfo_p.h"

namespace Fm {

FileInfoJob::FileInfoJob(FilePathList paths):
    Job(),
    paths_{std::move(paths)} {
}

void FileInfoJob::exec() {
    for(const auto& path: paths_) {
        if(isCancelled()) {
            break;
        }
        currentPath_ = path;

        bool retry;
        do {
            retry = false;
            GErrorPtr err;
            GFileInfoPtr inf{
                g_file_query_info(path.gfile().get(), defaultGFileInfoQueryAttribs,
                                  G_FILE_QUERY_INFO_NONE, cancellable().get(), &err),
                false
            };
            if(inf) {
                // as in DirListJob, skip custom folder icons if the parent folder is remote
                if(g_file_info_get_file_type(inf.get()) == G_FILE_TYPE_DIRECTORY
                   && path.hasParent() && isRemoteMount(path.parent())) {
                    g_file_info_set_attribute_boolean(inf.get(), G_FILE_ATTRIBUTE_FILESYSTEM_REMOTE, TRUE);
                }
                auto fileInfoPtr = std::make_shared<FileInfo>(inf, path);
                results_.push_back(fileInfoPtr);
                Q_EMIT gotInfo(path, results_.back());
            }
            else {
                auto act = emitError(err);
                if(act == Job::ErrorAction::RETRY) {
                    retry = true;
                }
            }
        } while(retry && !isCancelled());
    }
}

} // namespace Fm
