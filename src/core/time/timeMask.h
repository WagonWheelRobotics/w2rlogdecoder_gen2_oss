#ifndef TIME_MASK_H__
#define TIME_MASK_H__

#include <string>
#include <utility>
#include <vector>

struct timeMaskInterval
{
    double start = 0.0;
    double duration = 0.0;
    double end() const { return start + duration; }
};

class timeMask
{
public:
    timeMask();

    int load(const std::string& filePath);
    int save(const std::string& filePath);
    void clear();

    bool isMasked(double t) const;
    bool empty() const { return intervals_.empty(); }
    const std::vector<timeMaskInterval>& intervals() const { return intervals_; }
    void setIntervals(const std::vector<timeMaskInterval>& intervals);
    const std::string& filePath() const { return filePath_; }

private:
    std::vector<timeMaskInterval> intervals_;
    std::string filePath_;
};

#endif // TIME_MASK_H__
