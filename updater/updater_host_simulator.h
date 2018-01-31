
#include <list>
#include <string>
#include <unordered_map>

#include <android-base/test_utils.h>
#include <ziparchive/zip_archive.h>

bool simg_to_img(const std::string& simg_path, const std::string& img_path);

bool parse_build_prop(const std::string& prop_content,
                      std::unordered_map<std::string, std::string>* props_map);

bool unzip_source_images(ZipArchiveHandle src_tf_handle, const std::string& work_dir);

bool parse_fstab(const std::string& fstab, const std::string& work_dir,
                 std::unordered_map<std::string, std::string>* file_map,
                 std::list<TemporaryFile>* temp_files);

bool read_entry_to_string(ZipArchiveHandle za, const std::string& arcname, std::string* content);

bool set_up_source_target_files(ZipArchiveHandle src_tf_handle, const std::string& work_dir,
                                std::unordered_map<std::string, std::string>* build_prop,
                                std::unordered_map<std::string, std::string>* file_map,
                                std::list<TemporaryFile>* temp_files);

bool simulate_update(const std::string& src_tf_name, const std::string& ota_package_name,
                     const std::string& work_dir);
