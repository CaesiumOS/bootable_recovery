#include <unistd.h>
#include <utime.h>

#include <string>

#include <selinux/label.h>
#include <selinux/selinux.h>
#include <ziparchive/zip_archive.h>

bool ExtractPackageRecursive(ZipArchiveHandle zip, const std::string& zip_path,
                            const std::string& dest_path, const struct utimbuf* timestamp,
                            struct selabel_handle* sehnd);
