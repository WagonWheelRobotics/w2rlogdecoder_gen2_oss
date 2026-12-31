#ifndef MAP_PANEL_H__
#define MAP_PANEL_H__

#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <wx/bitmap.h>
#include <wx/choice.h>
#include <wx/panel.h>
#include <wx/webrequest.h>

#include "packetRepository.h"
#include "time/timeMask.h"
#include "views/mapTrackDialog.h"

struct tileProvider
{
    std::string id;
    std::string name;
    std::string urlTemplate; // Contains {z}, {x}, {y}
    int minZoom = 0;
    int maxZoom = 18;
};

struct mapTrackPoint
{
    double latDeg = 0.0;
    double lonDeg = 0.0;
    double timeSec = 0.0;
    double colorValue = 0.0;
    bool breakBefore = false;
};

struct mapTrackLayer
{
    std::string name;
    bool visible = true;
    mapTrackStyle style = mapTrackStyle::points;
    int pointRadius = 3;
    int lineWidth = 2;
    int decimate = 1;
    bool useColormap = true;
    wxColour solidColor = wxColour(31, 119, 180, 255);
    bool highlightTimeMask = true;
    double colorMin = 0.0;
    double colorMax = 4.0;
    std::vector<mapTrackPoint> points;
};

class mapPanel : public wxPanel
{
public:
    mapPanel(wxWindow* parent, const timeMask* mask);
    ~mapPanel() override;

    bool addTrackFromStream(const std::shared_ptr<logFileData>& log,
                            const std::shared_ptr<packetStream>& stream,
                            const mapTrackOptions& opts);
    void fitToTracks();
    void cancelAllRequests();

private:
    void onPaint(wxPaintEvent& event);
    void onMouseDown(wxMouseEvent& event);
    void onMouseMove(wxMouseEvent& event);
    void onMouseUp(wxMouseEvent& event);
    void onMouseWheel(wxMouseEvent& event);
    void onRightUp(wxMouseEvent& event);
    void onWebRequestState(wxWebRequestEvent& event);
    void onProviderChanged(wxCommandEvent& event);

    static void latLonToWorldPixel(double latDeg, double lonDeg, int zoom, double& outPx, double& outPy);
    static void worldPixelToLatLon(double px, double py, int zoom, double& outLatDeg, double& outLonDeg);
    static void ecefToLlh(double x, double y, double z, double& latDeg, double& lonDeg);
    static std::string tileToQuadKey(int z, int x, int y);
    static wxColour colormapValue(double normVal);

    static constexpr int kMaxDisplayZoom = 24;

    const wxBitmap* requestOrGetTile(int z, int x, int y);
    std::string tileCachePath(const std::string& providerId, int z, int x, int y) const;

    const timeMask* mask_;
    std::vector<tileProvider> providers_;
    size_t currentProvider_;
    wxChoice* choiceProvider_;

    double centerLat_;
    double centerLon_;
    int zoom_;

    bool dragging_;
    bool closing_;
    wxPoint dragStart_;
    double dragCenterPx_;
    double dragCenterPy_;

    std::vector<mapTrackLayer> layers_;

    // Memory LRU tile cache
    static constexpr size_t kMaxCachedTiles = 256;
    std::list<std::pair<std::string, wxBitmap>> tileLru_;
    std::unordered_map<std::string, std::list<std::pair<std::string, wxBitmap>>::iterator> tileMap_;
    std::unordered_set<std::string> pendingTiles_;
    std::unordered_map<int, std::string> requestIdToKey_;
    std::unordered_map<int, wxWebRequest> activeRequests_;
    int nextRequestId_;
};

#endif // MAP_PANEL_H__
