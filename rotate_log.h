#include <string>

#include <private/android_logger.h> /* private pmsg functions */

struct RotateParameters {
    std::string last_log_file;
    std::string last_kmsg_file;
    bool doRotate;

    RotateParameters(const std::string& last_log, const std::string& last_kmsg, bool doRotate) :
      last_log_file(last_log),
      last_kmsg_file(last_kmsg),
      doRotate(doRotate) {}
};

ssize_t logbasename(log_id_t /* logId */,
        char /* prio */,
        const char *filename,
        const char * /* buf */, size_t len,
        void *arg);

ssize_t logrotate(
        log_id_t logId,
        char prio,
        const char *filename,
        const char *buf, size_t len,
        void *arg);

void check_and_fclose(FILE *fp, const char *name);

void rotate_logs_internal(int max, const char* last_log_file, const char* last_kmsg_file);
