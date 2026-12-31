#ifndef USER_STORAGE_H__
#define USER_STORAGE_H__

#include <string>

class userStorage
{
public:
    static std::string baseDir();
    static std::string definitionsDir();
    static std::string tileCacheDir();
    static std::string mapTrackProfilesPath();
    static void ensureDirectories();
};

#endif // USER_STORAGE_H__
