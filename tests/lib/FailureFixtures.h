#ifndef SWORDFISH_FAILURE_FIXTURES_H
#define SWORDFISH_FAILURE_FIXTURES_H

#include <cassert>
#include <csignal>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

namespace FailureFixtures
{
// Use in an isolated test process. A write past the limit must return EFBIG,
// not terminate the process before the caller can check the original file.
class FileSizeLimit
{
    struct rlimit previous;
    struct sigaction handler;

public:
    explicit FileSizeLimit(rlim_t bytes)
    {
        assert(getrlimit(RLIMIT_FSIZE, &previous) == 0);
        struct sigaction ignore = {};
        ignore.sa_handler = SIG_IGN;
        assert(sigemptyset(&ignore.sa_mask) == 0);
        assert(sigaction(SIGXFSZ, &ignore, &handler) == 0);
        struct rlimit limit = {bytes, previous.rlim_max};
        assert(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    }

    ~FileSizeLimit()
    {
        assert(setrlimit(RLIMIT_FSIZE, &previous) == 0);
        assert(sigaction(SIGXFSZ, &handler, NULL) == 0);
    }

    FileSizeLimit(const FileSizeLimit&) = delete;
    FileSizeLimit& operator=(const FileSizeLimit&) = delete;
};

enum class Obstacle { Full, Directory, ReadOnly, Unsearchable, Fifo, Loop };

inline void create(const char* path, Obstacle type)
{
    assert(path && *path == '/');
    switch (type)
    {
        case Obstacle::Full:
            assert(access("/dev/full", W_OK) == 0 && symlink("/dev/full", path) == 0);
            break;
        case Obstacle::Directory: assert(mkdir(path, 0700) == 0); break;
        case Obstacle::ReadOnly: assert(mkdir(path, 0500) == 0); break;
        case Obstacle::Unsearchable: assert(mkdir(path, 0000) == 0); break;
        case Obstacle::Fifo: assert(mkfifo(path, 0600) == 0); break;
        case Obstacle::Loop: assert(symlink(path, path) == 0); break;
    }
}
}

#endif
