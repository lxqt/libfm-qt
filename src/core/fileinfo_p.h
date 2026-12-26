#ifndef FILEINFO_P_H
#define FILEINFO_P_H

#include "filepath.h"

namespace Fm {

    extern const char defaultGFileInfoQueryAttribs[];

    // checks the mount type of a folder without relying on "filesystem::remote"
    bool isRemoteMount(const FilePath& dirPath);

} // namespace Fm

#endif // FILEINFO_P_H
