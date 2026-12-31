#ifndef MAPPED_FILE_H__
#define MAPPED_FILE_H__

#include <cstddef>
#include <cstdint>
#include <string>

class mappedFile
{
public:
    mappedFile();
    ~mappedFile();

    mappedFile(const mappedFile&) = delete;
    mappedFile& operator=(const mappedFile&) = delete;

    bool open(const std::string& path);
    void close();

    bool isOpen() const { return data_ != nullptr; }
    const uint8_t* data() const { return data_; }
    size_t size() const { return size_; }
    const std::string& path() const { return path_; }

private:
    std::string path_;
    const uint8_t* data_;
    size_t size_;
#ifdef _WIN32
    void* fileHandle_;
    void* mappingHandle_;
#else
    int fd_;
#endif
};

#endif // MAPPED_FILE_H__
