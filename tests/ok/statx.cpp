// statx is in glibc's and musl's <sys/stat.h>: a struct and a function of the one name, like stat.
#include <cstddef>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
static_assert(sizeof(struct statx) == 256 && sizeof(statx_timestamp) == 16 && offsetof(struct statx, stx_ino) == 32
              && offsetof(struct statx, stx_mtime) == 112 && offsetof(struct statx, stx_mnt_id) == 144);
template <int W> int same(const char* path) {
    struct statx x;
    struct stat s;
    std::memset(&x, 0, sizeof x);
    if (::statx(AT_FDCWD, path, AT_SYMLINK_NOFOLLOW | AT_STATX_SYNC_AS_STAT, STATX_BASIC_STATS, &x) || ::stat(path, &s)) return W;
    return !((x.stx_mask & STATX_INO) && x.stx_ino == s.st_ino && x.stx_mode == s.st_mode && x.stx_uid == s.st_uid
             && (long)x.stx_mtime.tv_sec == (long)s.st_mtime);
}
int main() {
    struct statx x;
    return same<2>("/") || ::statx(AT_FDCWD, "/no/such/file", 0, STATX_ALL, &x) != -1;
}
