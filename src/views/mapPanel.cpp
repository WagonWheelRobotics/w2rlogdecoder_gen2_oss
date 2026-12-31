#include "mapPanel.h"
#include "userStorage.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/image.h>
#include <wx/log.h>
#include <wx/menu.h>
#include <wx/mstream.h>
#include <wx/sizer.h>

#ifdef _WIN32
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <wx/msw/winundef.h>
#endif

namespace fs = std::filesystem;

namespace
{

#ifdef _WIN32
struct gdiplusGuard
{
    ULONG_PTR token = 0;
    gdiplusGuard()
    {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&token, &input, nullptr);
    }
    ~gdiplusGuard()
    {
        if (token)
        {
            Gdiplus::GdiplusShutdown(token);
        }
    }
};

bool decodeBytesViaGdiPlus(const uint8_t* data, size_t len, wxBitmap& outBmp)
{
    if (!data || len == 0) return false;
    static gdiplusGuard guard;

    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, len);
    if (!hMem) return false;
    void* ptr = GlobalLock(hMem);
    if (!ptr)
    {
        GlobalFree(hMem);
        return false;
    }
    std::memcpy(ptr, data, len);
    GlobalUnlock(hMem);

    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(hMem, TRUE, &stream)) || !stream)
    {
        GlobalFree(hMem);
        return false;
    }

    std::unique_ptr<Gdiplus::Bitmap> gdipBmp(Gdiplus::Bitmap::FromStream(stream));
    stream->Release();

    if (!gdipBmp || gdipBmp->GetLastStatus() != Gdiplus::Ok)
    {
        return false;
    }

    UINT w = gdipBmp->GetWidth();
    UINT h = gdipBmp->GetHeight();
    if (w == 0 || h == 0) return false;

    Gdiplus::Rect rect(0, 0, static_cast<INT>(w), static_cast<INT>(h));
    Gdiplus::BitmapData bdata{};
    if (gdipBmp->LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat24bppRGB, &bdata) != Gdiplus::Ok)
    {
        return false;
    }

    wxImage img(static_cast<int>(w), static_cast<int>(h), false);
    unsigned char* dst = img.GetData();
    const unsigned char* srcBase = static_cast<const unsigned char*>(bdata.Scan0);
    for (UINT y = 0; y < h; ++y)
    {
        const unsigned char* srcRow = srcBase + static_cast<ptrdiff_t>(y) * bdata.Stride;
        unsigned char* dstRow = dst + static_cast<size_t>(y) * w * 3;
        for (UINT x = 0; x < w; ++x)
        {
            // GDI+ 24bppRGB is stored in BGR byte order
            dstRow[x * 3 + 0] = srcRow[x * 3 + 2];
            dstRow[x * 3 + 1] = srcRow[x * 3 + 1];
            dstRow[x * 3 + 2] = srcRow[x * 3 + 0];
        }
    }
    gdipBmp->UnlockBits(&bdata);

    outBmp = wxBitmap(img);
    return outBmp.IsOk();
}
#endif

bool decodeImageBytes(const uint8_t* data, size_t len, wxBitmap& outBmp)
{
    if (!data || len < 4) return false;
#ifdef _WIN32
    if (decodeBytesViaGdiPlus(data, len, outBmp))
    {
        return true;
    }
#endif
    wxLogNull noLog;
    wxMemoryInputStream memIn(data, len);
    wxImage img(memIn, wxBITMAP_TYPE_ANY);
    if (img.IsOk())
    {
        outBmp = wxBitmap(img);
        return outBmp.IsOk();
    }
    return false;
}

bool loadTileFromDisk(const std::string& path, wxBitmap& outBmp)
{
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) return false;
    std::streamsize sz = ifs.tellg();
    if (sz <= 0 || sz > 16 * 1024 * 1024) return false;
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(bytes.data()), sz)) return false;
    return decodeImageBytes(bytes.data(), bytes.size(), outBmp);
}

} // namespace

mapPanel::mapPanel(wxWindow* parent, const timeMask* mask)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE),
      mask_(mask),
      currentProvider_(0),
      centerLat_(35.6812),
      centerLon_(139.7671),
      zoom_(12),
      dragging_(false),
      closing_(false),
      dragCenterPx_(0.0),
      dragCenterPy_(0.0),
      nextRequestId_(1)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);

    providers_ = {
        {"osm", "OpenStreetMap", "https://tile.openstreetmap.org/{z}/{x}/{y}.png", 0, 19},
        {"google_sat", "Google Satellite", "https://mt1.google.com/vt/lyrs=s&x={x}&y={y}&z={z}", 0, 21},
        {"google_hyb", "Google Hybrid (Sat + Labels)", "https://mt1.google.com/vt/lyrs=y&x={x}&y={y}&z={z}", 0, 21},
        {"google_road", "Google Maps (Road)", "https://mt1.google.com/vt/lyrs=m&x={x}&y={y}&z={z}", 0, 21},
        {"google_terr", "Google Terrain", "https://mt1.google.com/vt/lyrs=p&x={x}&y={y}&z={z}", 0, 20},
        {"esri_sat", "ESRI World Imagery (Satellite)", "https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}", 0, 19},
        {"esri_street", "ESRI World Street Map", "https://server.arcgisonline.com/ArcGIS/rest/services/World_Street_Map/MapServer/tile/{z}/{y}/{x}", 0, 19},
        {"esri_topo", "ESRI World Topo Map", "https://server.arcgisonline.com/ArcGIS/rest/services/World_Topo_Map/MapServer/tile/{z}/{y}/{x}", 0, 19},
        {"bing_aerial", "Bing Aerial (Satellite)", "https://ecn.t3.tiles.virtualearth.net/tiles/a{q}.jpeg?g=1", 1, 19},
        {"bing_hyb", "Bing Hybrid (Sat + Labels)", "https://ecn.t3.tiles.virtualearth.net/tiles/h{q}.jpeg?g=1", 1, 19},
        {"bing_road", "Bing Road", "https://ecn.t3.tiles.virtualearth.net/tiles/r{q}.png?g=1", 1, 19},
        {"gsi_std", "GSI Standard (Japan)", "https://cyberjapandata.gsi.go.jp/xyz/std/{z}/{x}/{y}.png", 2, 18},
        {"gsi_pale", "GSI Pale (Japan)", "https://cyberjapandata.gsi.go.jp/xyz/pale/{z}/{x}/{y}.png", 2, 18},
        {"gsi_photo", "GSI Seamless Photo (Japan)", "https://cyberjapandata.gsi.go.jp/xyz/seamlessphoto/{z}/{x}/{y}.jpg", 2, 18}
    };

    choiceProvider_ = new wxChoice(this, wxID_ANY, wxPoint(8, 8), wxSize(220, -1));
    for (const auto& p : providers_)
    {
        choiceProvider_->Append(p.name);
    }
    choiceProvider_->SetSelection(0);
    choiceProvider_->Bind(wxEVT_CHOICE, &mapPanel::onProviderChanged, this);

    Bind(wxEVT_PAINT, &mapPanel::onPaint, this);
    Bind(wxEVT_LEFT_DOWN, &mapPanel::onMouseDown, this);
    Bind(wxEVT_MOTION, &mapPanel::onMouseMove, this);
    Bind(wxEVT_LEFT_UP, &mapPanel::onMouseUp, this);
    Bind(wxEVT_MOUSEWHEEL, &mapPanel::onMouseWheel, this);
    Bind(wxEVT_RIGHT_UP, &mapPanel::onRightUp, this);
    Bind(wxEVT_WEBREQUEST_STATE, &mapPanel::onWebRequestState, this);
}

mapPanel::~mapPanel()
{
    cancelAllRequests();
}

void mapPanel::cancelAllRequests()
{
    closing_ = true;
    Unbind(wxEVT_WEBREQUEST_STATE, &mapPanel::onWebRequestState, this);
    for (auto& kv : activeRequests_)
    {
        if (kv.second.IsOk() &&
            (kv.second.GetState() == wxWebRequest::State_Active ||
             kv.second.GetState() == wxWebRequest::State_Idle))
        {
            kv.second.Cancel();
        }
    }
    activeRequests_.clear();
    requestIdToKey_.clear();
    pendingTiles_.clear();
}

void mapPanel::latLonToWorldPixel(double latDeg, double lonDeg, int zoom, double& outPx, double& outPy)
{
    double latClamped = std::max(-85.05112878, std::min(85.05112878, latDeg));
    double latRad = latClamped * M_PI / 180.0;
    double n = std::ldexp(256.0, zoom);
    outPx = (lonDeg + 180.0) / 360.0 * n;
    outPy = (1.0 - std::log(std::tan(latRad) + 1.0 / std::cos(latRad)) / M_PI) * 0.5 * n;
}

void mapPanel::worldPixelToLatLon(double px, double py, int zoom, double& outLatDeg, double& outLonDeg)
{
    double n = std::ldexp(256.0, zoom);
    outLonDeg = (px / n) * 360.0 - 180.0;
    double latRad = std::atan(std::sinh(M_PI * (1.0 - 2.0 * py / n)));
    outLatDeg = latRad * 180.0 / M_PI;
}

std::string mapPanel::tileToQuadKey(int z, int x, int y)
{
    std::string qk;
    qk.reserve(static_cast<size_t>(std::max(1, z)));
    for (int i = z; i > 0; --i)
    {
        char digit = '0';
        int mask = 1 << (i - 1);
        if ((x & mask) != 0) digit += 1;
        if ((y & mask) != 0) digit += 2;
        qk.push_back(digit);
    }
    return qk;
}

void mapPanel::ecefToLlh(double x, double y, double z, double& latDeg, double& lonDeg)
{
    constexpr double a = 6378137.0;
    constexpr double f = 1.0 / 298.257223563;
    constexpr double e2 = f * (2.0 - f);
    double p = std::sqrt(x * x + y * y);
    double lon = std::atan2(y, x);
    double lat = std::atan2(z, p * (1.0 - e2));
    for (int iter = 0; iter < 5; ++iter)
    {
        double sinLat = std::sin(lat);
        double N = a / std::sqrt(1.0 - e2 * sinLat * sinLat);
        lat = std::atan2(z + e2 * N * sinLat, p);
    }
    latDeg = lat * 180.0 / M_PI;
    lonDeg = lon * 180.0 / M_PI;
}

wxColour mapPanel::colormapValue(double normVal)
{
    double v = std::max(0.0, std::min(1.0, normVal));
    int r = 0, g = 0, b = 0;
    if (v < 0.25)
    {
        double t = v / 0.25;
        r = 0; g = static_cast<int>(255 * t); b = 255;
    }
    else if (v < 0.5)
    {
        double t = (v - 0.25) / 0.25;
        r = 0; g = 255; b = static_cast<int>(255 * (1.0 - t));
    }
    else if (v < 0.75)
    {
        double t = (v - 0.5) / 0.25;
        r = static_cast<int>(255 * t); g = 255; b = 0;
    }
    else
    {
        double t = (v - 0.75) / 0.25;
        r = 255; g = static_cast<int>(255 * (1.0 - t)); b = 0;
    }
    return wxColour(r, g, b);
}

bool mapPanel::addTrackFromStream(const std::shared_ptr<logFileData>& log,
                                  const std::shared_ptr<packetStream>& stream,
                                  const mapTrackOptions& opts)
{
    if (!log || !stream || !stream->schema || !log->file().isOpen())
    {
        return false;
    }

    const packetDef& def = *stream->schema;
    int latCol = def.lookupItem(itemType::latitude);
    int lonCol = def.lookupItem(itemType::longitude);
    int exCol = def.lookupItem(itemType::ecefX);
    int eyCol = def.lookupItem(itemType::ecefY);
    int ezCol = def.lookupItem(itemType::ecefZ);

    bool useLlh = (latCol >= 0 && lonCol >= 0);
    bool useEcef = (!useLlh && exCol >= 0 && eyCol >= 0 && ezCol >= 0);
    if (!useLlh && !useEcef)
    {
        return false;
    }

    mapTrackLayer layer;
    layer.name = opts.layerName.empty() ? stream->key : opts.layerName;
    layer.style = opts.style;
    layer.pointRadius = std::max(1, opts.pointRadius);
    layer.lineWidth = std::max(1, opts.lineWidth);
    layer.decimate = std::max(1, opts.decimate);
    layer.useColormap = (opts.colorColumnIndex >= 0);
    layer.solidColor = opts.solidColor;
    layer.highlightTimeMask = opts.highlightTimeMask;
    layer.points.reserve(stream->entries.size());

    const uint8_t* fileBuf = log->file().data();
    decodedRow dr;
    double cMin = 1e30;
    double cMax = -1e30;
    bool hadGap = false;

    for (const auto& e : stream->entries)
    {
        if (!packetSchemaDecoder::decodeRow(def, fileBuf + e.fileOffset, e.length, 0, dr, false))
        {
            hadGap = true;
            continue;
        }
        if (opts.enableFilter &&
            opts.filterColumnIndex >= 0 &&
            opts.filterColumnIndex < static_cast<int>(dr.values.size()))
        {
            double fv = dr.values[static_cast<size_t>(opts.filterColumnIndex)].number;
            if (!std::isfinite(fv) || fv < opts.filterMin || fv > opts.filterMax)
            {
                hadGap = true;
                continue;
            }
        }

        double lat = 0.0, lon = 0.0;
        if (useLlh)
        {
            lat = dr.values[static_cast<size_t>(latCol)].number;
            lon = dr.values[static_cast<size_t>(lonCol)].number;
            if (!std::isfinite(lat) || !std::isfinite(lon))
            {
                hadGap = true;
                continue;
            }
        }
        else
        {
            double x = dr.values[static_cast<size_t>(exCol)].number;
            double y = dr.values[static_cast<size_t>(eyCol)].number;
            double z = dr.values[static_cast<size_t>(ezCol)].number;
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
                (x == 0.0 && y == 0.0 && z == 0.0))
            {
                hadGap = true;
                continue;
            }
            ecefToLlh(x, y, z, lat, lon);
        }
        if (!std::isfinite(lat) || !std::isfinite(lon) ||
            (std::fabs(lat) < 1e-6 && std::fabs(lon) < 1e-6) ||
            lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0)
        {
            hadGap = true;
            continue;
        }

        double colorVal = 0.0;
        if (opts.colorColumnIndex >= 0 && opts.colorColumnIndex < static_cast<int>(dr.values.size()))
        {
            colorVal = dr.values[static_cast<size_t>(opts.colorColumnIndex)].number;
            if (!std::isfinite(colorVal))
            {
                hadGap = true;
                continue;
            }
        }

        mapTrackPoint pt;
        pt.latDeg = lat;
        pt.lonDeg = lon;
        pt.timeSec = e.hasSyncedTime ? e.syncedTime : 0.0;
        pt.colorValue = colorVal;
        pt.breakBefore = hadGap;
        hadGap = false;
        cMin = std::min(cMin, pt.colorValue);
        cMax = std::max(cMax, pt.colorValue);
        layer.points.push_back(pt);
    }

    if (layer.points.empty())
    {
        return false;
    }

    if (opts.autoColorRange)
    {
        layer.colorMin = (cMax > cMin) ? cMin : 0.0;
        layer.colorMax = (cMax > cMin) ? cMax : 4.0;
    }
    else
    {
        layer.colorMin = opts.colorMin;
        layer.colorMax = (opts.colorMax > opts.colorMin) ? opts.colorMax : (opts.colorMin + 1.0);
    }
    layers_.push_back(std::move(layer));
    fitToTracks();
    return true;
}

void mapPanel::fitToTracks()
{
    double minLat = 90.0, maxLat = -90.0, minLon = 180.0, maxLon = -180.0;
    bool any = false;
    for (const auto& l : layers_)
    {
        if (!l.visible) continue;
        for (const auto& p : l.points)
        {
            minLat = std::min(minLat, p.latDeg);
            maxLat = std::max(maxLat, p.latDeg);
            minLon = std::min(minLon, p.lonDeg);
            maxLon = std::max(maxLon, p.lonDeg);
            any = true;
        }
    }
    if (any)
    {
        centerLat_ = 0.5 * (minLat + maxLat);
        centerLon_ = 0.5 * (minLon + maxLon);
        double span = std::max(maxLat - minLat, maxLon - minLon);
        if (span > 0.0)
        {
            int z = static_cast<int>(std::floor(std::log2(360.0 / span)));
            zoom_ = std::max(2, std::min(17, z));
        }
        else
        {
            zoom_ = 16;
        }
    }
    Refresh();
}

std::string mapPanel::tileCachePath(const std::string& providerId, int z, int x, int y) const
{
    fs::path p = fs::path(userStorage::tileCacheDir()) / providerId / std::to_string(z) /
                 (std::to_string(x) + "_" + std::to_string(y) + ".img");
    return p.string();
}

const wxBitmap* mapPanel::requestOrGetTile(int z, int x, int y)
{
    const auto& prov = providers_[currentProvider_];
    std::string key = prov.id + "/" + std::to_string(z) + "/" + std::to_string(x) + "/" + std::to_string(y);

    auto it = tileMap_.find(key);
    if (it != tileMap_.end())
    {
        tileLru_.splice(tileLru_.begin(), tileLru_, it->second);
        return &it->second->second;
    }

    // Check local disk cache first
    std::string diskPath = tileCachePath(prov.id, z, x, y);
    if (fs::exists(diskPath))
    {
        wxBitmap bmp;
        if (loadTileFromDisk(diskPath, bmp))
        {
            tileLru_.emplace_front(key, std::move(bmp));
            tileMap_[key] = tileLru_.begin();
            if (tileLru_.size() > kMaxCachedTiles)
            {
                tileMap_.erase(tileLru_.back().first);
                tileLru_.pop_back();
            }
            return &tileLru_.front().second;
        }
        else
        {
            std::error_code ec;
            fs::remove(diskPath, ec);
        }
    }

    // Trigger asynchronous wxWebRequest fetch if not already in-flight
    if (pendingTiles_.find(key) == pendingTiles_.end())
    {
        pendingTiles_.insert(key);
        std::string url = prov.urlTemplate;
        auto replaceAll = [](std::string& s, const std::string& from, const std::string& to)
        {
            size_t pos = s.find(from);
            if (pos != std::string::npos) s.replace(pos, from.size(), to);
        };
        replaceAll(url, "{z}", std::to_string(z));
        replaceAll(url, "{x}", std::to_string(x));
        replaceAll(url, "{y}", std::to_string(y));
        replaceAll(url, "{q}", tileToQuadKey(z, x, y));

        if (closing_) return nullptr;
        int reqId = nextRequestId_++;
        wxWebRequest req = wxWebSession::GetDefault().CreateRequest(this, url, reqId);
        if (req.IsOk())
        {
            req.SetHeader("User-Agent", "w2rLogDecoderGen2/1.0");
            requestIdToKey_[reqId] = key;
            activeRequests_[reqId] = req;
            req.Start();
        }
        else
        {
            pendingTiles_.erase(key);
        }
    }
    return nullptr;
}

void mapPanel::onWebRequestState(wxWebRequestEvent& event)
{
    if (closing_)
    {
        return;
    }
    int reqId = event.GetId();
    auto it = requestIdToKey_.find(reqId);
    if (it == requestIdToKey_.end())
    {
        return;
    }

    if (event.GetState() == wxWebRequest::State_Completed)
    {
        std::string key = it->second;
        requestIdToKey_.erase(it);
        activeRequests_.erase(reqId);
        pendingTiles_.erase(key);

        int status = event.GetResponse().GetStatus();
        wxInputStream* stream = event.GetResponse().GetStream();
        if (status == 200 && stream)
        {
            wxMemoryOutputStream memOut;
            stream->Read(memOut);
            size_t len = memOut.GetLength();
            if (len > 0)
            {
                std::vector<uint8_t> bytes(len);
                memOut.CopyTo(bytes.data(), len);

                wxBitmap bmp;
                if (decodeImageBytes(bytes.data(), bytes.size(), bmp))
                {
                    // Save valid decoded image bytes to disk cache
                    size_t p1 = key.find('/');
                    size_t p2 = key.find('/', p1 + 1);
                    size_t p3 = key.find('/', p2 + 1);
                    if (p1 != std::string::npos && p2 != std::string::npos && p3 != std::string::npos)
                    {
                        std::string provId = key.substr(0, p1);
                        int z = std::stoi(key.substr(p1 + 1, p2 - p1 - 1));
                        int x = std::stoi(key.substr(p2 + 1, p3 - p2 - 1));
                        int y = std::stoi(key.substr(p3 + 1));
                        std::string diskPath = tileCachePath(provId, z, x, y);
                        std::error_code ec;
                        fs::create_directories(fs::path(diskPath).parent_path(), ec);
                        std::ofstream ofs(diskPath, std::ios::binary);
                        if (ofs.is_open())
                        {
                            ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
                        }
                    }

                    tileLru_.emplace_front(key, std::move(bmp));
                    tileMap_[key] = tileLru_.begin();
                    if (tileLru_.size() > kMaxCachedTiles)
                    {
                        tileMap_.erase(tileLru_.back().first);
                        tileLru_.pop_back();
                    }
                    Refresh(false);
                }
            }
        }
    }
    else if (event.GetState() == wxWebRequest::State_Failed ||
             event.GetState() == wxWebRequest::State_Cancelled)
    {
        pendingTiles_.erase(it->second);
        requestIdToKey_.erase(it);
        activeRequests_.erase(reqId);
    }
}

void mapPanel::onProviderChanged(wxCommandEvent& event)
{
    (void)event;
    int sel = choiceProvider_->GetSelection();
    if (sel >= 0 && sel < static_cast<int>(providers_.size()))
    {
        currentProvider_ = static_cast<size_t>(sel);
        Refresh();
    }
}

void mapPanel::onPaint(wxPaintEvent& event)
{
    (void)event;
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(wxColour(230, 234, 238)));
    dc.Clear();

    wxSize sz = GetClientSize();
    double centerPx = 0.0, centerPy = 0.0;
    latLonToWorldPixel(centerLat_, centerLon_, zoom_, centerPx, centerPy);

    double topLeftPx = centerPx - sz.GetWidth() * 0.5;
    double topLeftPy = centerPy - sz.GetHeight() * 0.5;

    const auto& prov = providers_[currentProvider_];
    int tileZ = std::max(prov.minZoom, std::min(zoom_, prov.maxZoom));
    int scaleShift = zoom_ - tileZ;
    double tileScreenSize = std::ldexp(256.0, scaleShift);

    int maxTile = (1 << tileZ) - 1;
    int tx0 = std::max(0, static_cast<int>(std::floor(topLeftPx / tileScreenSize)));
    int ty0 = std::max(0, static_cast<int>(std::floor(topLeftPy / tileScreenSize)));
    int tx1 = std::min(maxTile, static_cast<int>(std::floor((topLeftPx + sz.GetWidth()) / tileScreenSize)));
    int ty1 = std::min(maxTile, static_cast<int>(std::floor((topLeftPy + sz.GetHeight()) / tileScreenSize)));

    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::CreateFromUnknownDC(dc));
    if (!gc) return;

    for (int tx = tx0; tx <= tx1; ++tx)
    {
        for (int ty = ty0; ty <= ty1; ++ty)
        {
            double sx = tx * tileScreenSize - topLeftPx;
            double sy = ty * tileScreenSize - topLeftPy;
            const wxBitmap* bmp = requestOrGetTile(tileZ, tx, ty);
            if (bmp && bmp->IsOk())
            {
                if (scaleShift == 0)
                {
                    dc.DrawBitmap(*bmp, static_cast<int>(std::round(sx)), static_cast<int>(std::round(sy)), false);
                }
                else
                {
                    gc->DrawBitmap(*bmp, sx, sy, tileScreenSize, tileScreenSize);
                }
            }
            else
            {
                gc->SetPen(wxPen(wxColour(205, 210, 215), 1));
                gc->SetBrush(wxBrush(wxColour(238, 240, 244)));
                gc->DrawRectangle(sx, sy, tileScreenSize, tileScreenSize);
            }
        }
    }

    // Draw track layers

    for (const auto& layer : layers_)
    {
        if (!layer.visible || layer.points.empty()) continue;
        int step = std::max(1, layer.decimate);
        double span = (layer.colorMax > layer.colorMin) ? (layer.colorMax - layer.colorMin) : 1.0;
        bool drawLine = (layer.style == mapTrackStyle::line || layer.style == mapTrackStyle::pointsAndLine);
        bool drawPoints = (layer.style == mapTrackStyle::points || layer.style == mapTrackStyle::pointsAndLine);

        if (drawLine)
        {
            gc->SetPen(wxPen(layer.solidColor, layer.lineWidth));
            wxGraphicsPath path = gc->CreatePath();
            bool started = false;
            size_t prevIdx = 0;
            for (size_t i = 0; i < layer.points.size(); i += static_cast<size_t>(step))
            {
                bool segmentBroken = false;
                if (started)
                {
                    for (size_t k = prevIdx + 1; k <= i; ++k)
                    {
                        if (layer.points[k].breakBefore)
                        {
                            segmentBroken = true;
                            break;
                        }
                    }
                }
                const auto& pt = layer.points[i];
                double wpx = 0.0, wpy = 0.0;
                latLonToWorldPixel(pt.latDeg, pt.lonDeg, zoom_, wpx, wpy);
                double sx = wpx - topLeftPx;
                double sy = wpy - topLeftPy;
                if (!started || segmentBroken)
                {
                    path.MoveToPoint(sx, sy);
                    started = true;
                }
                else
                {
                    path.AddLineToPoint(sx, sy);
                }
                prevIdx = i;
            }
            if (started)
            {
                gc->StrokePath(path);
            }
        }

        if (drawPoints)
        {
            double r = static_cast<double>(layer.pointRadius);
            for (size_t i = 0; i < layer.points.size(); i += static_cast<size_t>(step))
            {
                const auto& pt = layer.points[i];
                double wpx = 0.0, wpy = 0.0;
                latLonToWorldPixel(pt.latDeg, pt.lonDeg, zoom_, wpx, wpy);
                double sx = wpx - topLeftPx;
                double sy = wpy - topLeftPy;
                if (sx < -r - 2 || sx > sz.GetWidth() + r + 2 || sy < -r - 2 || sy > sz.GetHeight() + r + 2)
                {
                    continue;
                }
                bool masked = (layer.highlightTimeMask && mask_ && mask_->isMasked(pt.timeSec));
                wxColour col = masked
                                   ? wxColour(220, 0, 220)
                                   : (layer.useColormap
                                          ? colormapValue((pt.colorValue - layer.colorMin) / span)
                                          : layer.solidColor);
                gc->SetPen(*wxTRANSPARENT_PEN);
                gc->SetBrush(wxBrush(col));
                gc->DrawEllipse(sx - r, sy - r, r * 2.0, r * 2.0);
            }
        }
    }

    // Draw zoom level badge in bottom-left corner
    std::string zoomBadge = "Zoom: " + std::to_string(zoom_);
    if (zoom_ > prov.maxZoom)
    {
        zoomBadge += " (overzoom from " + std::to_string(prov.maxZoom) + ")";
    }
    gc->SetFont(wxFont(8, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD), *wxBLACK);
    double tw = 0.0, th = 0.0;
    gc->GetTextExtent(zoomBadge, &tw, &th);
    gc->SetBrush(wxBrush(wxColour(255, 255, 255, 210)));
    gc->SetPen(wxPen(wxColour(160, 160, 160), 1));
    gc->DrawRoundedRectangle(8, sz.GetHeight() - th - 14, tw + 12, th + 6, 3);
    gc->DrawText(zoomBadge, 14, sz.GetHeight() - th - 11);
}

void mapPanel::onMouseDown(wxMouseEvent& event)
{
    dragging_ = true;
    dragStart_ = event.GetPosition();
    latLonToWorldPixel(centerLat_, centerLon_, zoom_, dragCenterPx_, dragCenterPy_);
    CaptureMouse();
}

void mapPanel::onMouseMove(wxMouseEvent& event)
{
    if (!dragging_ || !event.Dragging()) return;
    wxPoint cur = event.GetPosition();
    double newPx = dragCenterPx_ - (cur.x - dragStart_.x);
    double newPy = dragCenterPy_ - (cur.y - dragStart_.y);
    worldPixelToLatLon(newPx, newPy, zoom_, centerLat_, centerLon_);
    Refresh(false);
}

void mapPanel::onMouseUp(wxMouseEvent& event)
{
    (void)event;
    if (dragging_)
    {
        dragging_ = false;
        if (HasCapture()) ReleaseMouse();
    }
}

void mapPanel::onMouseWheel(wxMouseEvent& event)
{
    const auto& prov = providers_[currentProvider_];
    int newZoom = zoom_;
    if (event.GetWheelRotation() > 0 && zoom_ < kMaxDisplayZoom)
    {
        newZoom = zoom_ + 1;
    }
    else if (event.GetWheelRotation() < 0 && zoom_ > prov.minZoom)
    {
        newZoom = zoom_ - 1;
    }
    if (newZoom == zoom_) return;

    // Keep geographic point under mouse cursor fixed during zoom
    wxSize sz = GetClientSize();
    wxPoint pt = event.GetPosition();
    double oldCenterPx = 0.0, oldCenterPy = 0.0;
    latLonToWorldPixel(centerLat_, centerLon_, zoom_, oldCenterPx, oldCenterPy);
    double cursorWorldPx = oldCenterPx - sz.GetWidth() * 0.5 + pt.x;
    double cursorWorldPy = oldCenterPy - sz.GetHeight() * 0.5 + pt.y;
    double cursorLat = 0.0, cursorLon = 0.0;
    worldPixelToLatLon(cursorWorldPx, cursorWorldPy, zoom_, cursorLat, cursorLon);

    zoom_ = newZoom;
    double newCursorPx = 0.0, newCursorPy = 0.0;
    latLonToWorldPixel(cursorLat, cursorLon, zoom_, newCursorPx, newCursorPy);
    double newCenterPx = newCursorPx - pt.x + sz.GetWidth() * 0.5;
    double newCenterPy = newCursorPy - pt.y + sz.GetHeight() * 0.5;
    worldPixelToLatLon(newCenterPx, newCenterPy, zoom_, centerLat_, centerLon_);

    Refresh(false);
}

void mapPanel::onRightUp(wxMouseEvent& event)
{
    wxMenu menu;
    enum { idFit = 5001, idClearLayers, idToggleBase = 5100 };
    menu.Append(idFit, "Fit to Tracks");
    menu.Append(idClearLayers, "Clear All Tracks");
    if (!layers_.empty())
    {
        menu.AppendSeparator();
        for (size_t i = 0; i < layers_.size(); ++i)
        {
            menu.AppendCheckItem(idToggleBase + static_cast<int>(i), layers_[i].name)->Check(layers_[i].visible);
        }
    }
    int sel = GetPopupMenuSelectionFromUser(menu, event.GetPosition());
    if (sel == idFit)
    {
        fitToTracks();
    }
    else if (sel == idClearLayers)
    {
        layers_.clear();
        Refresh(false);
    }
    else if (sel >= idToggleBase)
    {
        size_t idx = static_cast<size_t>(sel - idToggleBase);
        if (idx < layers_.size())
        {
            layers_[idx].visible = !layers_[idx].visible;
            Refresh(false);
        }
    }
}
