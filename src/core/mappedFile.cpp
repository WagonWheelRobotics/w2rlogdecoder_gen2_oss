#include "mappedFile.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

mappedFile::mappedFile()
    : data_(nullptr),
      size_(0)
#ifdef _WIN32
      , fileHandle_(INVALID_HANDLE_VALUE),
      mappingHandle_(nullptr)
#else
      , fd_(-1)
#endif
{
}

mappedFile::~mappedFile()
{
    close();
}

bool mappedFile::open(const std::string& path)
{
    close();
    path_ = path;

#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring wpath;
    if (wlen > 0)
    {
        wpath.resize(static_cast<size_t>(wlen - 1));
        MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wpath[0], wlen);
    }
    fileHandle_ = CreateFileW(wpath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fileHandle_ == INVALID_HANDLE_VALUE)
    {
        return false;
    }

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(fileHandle_, &fileSize) || fileSize.QuadPart <= 0)
    {
        close();
        return false;
    }
    size_ = static_cast<size_t>(fileSize.QuadPart);

    mappingHandle_ = CreateFileMappingW(fileHandle_, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mappingHandle_)
    {
        close();
        return false;
    }

    void* view = MapViewOfFile(mappingHandle_, FILE_MAP_READ, 0, 0, 0);
    if (!view)
    {
        close();
        return false;
    }
    data_ = static_cast<const uint8_t*>(view);
    return true;
#else
    fd_ = ::open(path.c_str(), O_RDONLY);
    if (fd_ < 0)
    {
        return false;
    }
    struct stat st{};
    if (fstat(fd_, &st) != 0 || st.st_size <= 0)
    {
        close();
        return false;
    }
    size_ = static_cast<size_t>(st.st_size);
    void* view = mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd_, 0);
    if (view == MAP_FAILED)
    {
        close();
        return false;
    }
    data_ = static_cast<const uint8_t*>(view);
    return true;
#endif
}

void mappedFile::close()
{
#ifdef _WIN32
    if (data_)
    {
        UnmapViewOfFile(data_);
        data_ = nullptr;
    }
    if (mappingHandle_)
    {
        CloseHandle(mappingHandle_);
        mappingHandle_ = nullptr;
    }
    if (fileHandle_ != INVALID_HANDLE_VALUE)
    {
        CloseHandle(fileHandle_);
        fileHandle_ = INVALID_HANDLE_VALUE;
    }
#else
    if (data_)
    {
        munmap(const_cast<uint8_t*>(data_), size_);
        data_ = nullptr;
    }
    if (fd_ >= 0)
    {
        ::close(fd_);
        fd_ = -1;
    }
#endif
    size_ = 0;
}
