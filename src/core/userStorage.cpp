#include "userStorage.h"

#include <filesystem>
#include <wx/stdpaths.h>

namespace fs = std::filesystem;

std::string userStorage::baseDir()
{
    wxString docs = wxStandardPaths::Get().GetDocumentsDir();
    fs::path p(docs.ToStdString());
    if (p.empty())
    {
        p = fs::path(".");
    }
    return (p / "w2rlogdecoder").string();
}

std::string userStorage::definitionsDir()
{
    return (fs::path(baseDir()) / "definitions").string();
}

std::string userStorage::tileCacheDir()
{
    return (fs::path(baseDir()) / "tile_cache").string();
}

std::string userStorage::mapTrackProfilesPath()
{
    return (fs::path(baseDir()) / "map_track_profiles.json").string();
}

void userStorage::ensureDirectories()
{
    std::error_code ec;
    fs::create_directories(baseDir(), ec);
    fs::create_directories(definitionsDir(), ec);
    fs::create_directories(tileCacheDir(), ec);
}
