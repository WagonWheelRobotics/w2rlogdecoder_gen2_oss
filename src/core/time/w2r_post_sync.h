#ifndef W2R_POST_SYNC_H__
#define W2R_POST_SYNC_H__

#include <cstdint>
#include <list>
#include <vector>
#include <algorithm>
#include <stdexcept>

#include <Eigen/Dense>

namespace w2r
{
    typedef struct
    {
        double tow;
        double time;
        uint16_t week;
    } post_sync_t;

class post_sync
{
    struct point {
        double gps_time;
        double cpu_time;
        double diff; // cpu_time - gps_time
    };

public:
	post_sync()
    {
        week0=0;
    }

	virtual ~post_sync()
    {
        //printf("~post_sync\n");
    }

    void fit(const std::list<post_sync_t>& raw_data) 
    {
        if (raw_data.empty()) return;

        week0 = raw_data.front().week;
        gps0 =  raw_data.front().tow;
        cpu0 =  raw_data.front().time;

        //printf("week0=%d, gps0=%.9lf, cpu0=%.9lf size=%d\n",week0, gps0, cpu0, (int)sizeof(post_sync_t));

        gps0 -=cpu0;
        if(gps0<0.0)
        {
            gps0+=total_sec_of_week;
            week0--;
        }


        std::vector<point> points;
        points.reserve(raw_data.size());
        for (const auto& d : raw_data)
        {
            double gps_time =d.tow + (d.week - week0) * total_sec_of_week - gps0;
            double cpu_time =d.time - cpu0;
            points.push_back({gps_time, cpu_time, cpu_time - gps_time});
        }
        std::sort(points.begin(), points.end(), [](const point& a, const point& b) { return a.gps_time < b.gps_time; });

        const size_t n = points.size();
        if (n < 2) 
        {
            inliers_ = points;
            return;
        }

        // IRLS + Huber
        double t0 = points.front().gps_time;
        Eigen::MatrixXd A(n, 2);
        Eigen::VectorXd b(n);
        for (size_t i = 0; i < n; ++i) 
        {
            A(i, 0) = 1.0;
            A(i, 1) = points[i].gps_time - t0;
            b(i) = points[i].diff;
        }

        Eigen::VectorXd weights = Eigen::VectorXd::Ones(n);
        Eigen::Vector2d x = Eigen::Vector2d::Zero();
        const double kHuber = 0.05; // reduce wait >=50ms

        for (int iter = 0; iter < 10; ++iter) 
        {
            Eigen::MatrixXd W = weights.asDiagonal();
            x = (A.transpose() * W * A).ldlt().solve(A.transpose() * W * b);
            Eigen::VectorXd residuals = (A * x - b).cwiseAbs();

            for (size_t i = 0; i < n; ++i) 
            {
                double r = residuals(i);
                weights(i) = (r <= kHuber) ? 1.0 : (kHuber / r);
            }
        }

        // remove outlier and clock model filtering
        inliers_.clear();
        inliers_.reserve(n);
        
        const double kMaxResidual = 0.100; // >=100ms, bad measurement
        const double kMaxDriftRate = 1e-3;  // too much drift (1000 ppm)

        for (size_t i = 0; i < n; ++i)
        {
            double est_diff = x(0) + x(1) * (points[i].gps_time - t0);
            if (std::abs(points[i].diff - est_diff) > kMaxResidual) continue;

            if (!inliers_.empty()) 
            {
                double dt_gps = points[i].gps_time - inliers_.back().gps_time;
                double dt_cpu = points[i].cpu_time - inliers_.back().cpu_time;
                if (dt_gps <= 1e-6) continue; // backward time or duplicated

                double drift_rate = std::abs((dt_cpu / dt_gps) - 1.0);
                if (drift_rate > kMaxDriftRate) continue; // bad span
            }
            inliers_.push_back(points[i]);
        }
    }

    double global_to_local(double global, uint16_t &week) const 
    {
        if(!week)
        {//unknown week
            if(global<gps0) week=week0+1;
            else week=week0;
        }
        else if(week>week0)
        {
            global += (week-week0) * total_sec_of_week;
        }
        global-=gps0;
        
        if (inliers_.size() == 1) return global + inliers_.front().diff + cpu0;

        auto it = std::lower_bound(inliers_.begin(), inliers_.end(), global, [](const point& p, double val) { return p.gps_time < val; });

        if (it == inliers_.begin())
        {
            return interpolate_gps(inliers_[0], inliers_[1], global) + cpu0;
        }
        else if (it == inliers_.end()) 
        {
            size_t sz = inliers_.size();
            return interpolate_gps(inliers_[sz - 2], inliers_[sz - 1], global) + cpu0;
        }
        else 
        {
            auto prev = std::prev(it);
            return interpolate_gps(*prev, *it, global) + cpu0;
        }
    }

    double local_to_global(double cpu_time) const 
    {
        cpu_time -=cpu0;
        if (inliers_.size() == 1) return cpu_time - inliers_.front().diff + gps0;

        auto it = std::lower_bound(inliers_.begin(), inliers_.end(), cpu_time, [](const point& p, double val) { return p.cpu_time < val; });

        if (it == inliers_.begin()) 
        {
            return interpolate_cpu(inliers_[0], inliers_[1], cpu_time) + gps0;
        }
        else if (it == inliers_.end()) 
        {
            size_t sz = inliers_.size();
            return interpolate_cpu(inliers_[sz - 2], inliers_[sz - 1], cpu_time) + gps0;
        }
        else 
        {
            auto prev = std::prev(it);
            return interpolate_cpu(*prev, *it, cpu_time) + gps0;
        }
    }

    double local_to_global(double cpu_time, uint16_t &week) const 
    {
        double gps=local_to_global(cpu_time);
        uint16_t week1=week0;
        for(;;)
        {
            if(gps<0.0)
            {
                gps+=total_sec_of_week;
                week1--;
            }
            else
            {
                break;
            }
        }
        for(;;)
        {
            if(gps>=total_sec_of_week)
            {
                gps-=total_sec_of_week;
                week1++;
            }
            else
            {
                break;
            }
        }
        week=week1;
        return gps;
    }

    bool check() const 
    {
        if (inliers_.empty()) return false;
        if (!week0) return false;
        return true;
    }

    size_t inlierCount() const
    {
        return inliers_.size();
    }

private:
    static double interpolate_cpu(const point& p1, const point& p2, double query) 
    {
        double t = (query - p1.cpu_time) / (p2.cpu_time - p1.cpu_time);
        double diff = p1.diff + t * (p2.diff - p1.diff);
        return query - diff;
    }

    static double interpolate_gps(const point& p1, const point& p2, double query) 
    {
        double t = (query - p1.gps_time) / (p2.gps_time - p1.gps_time);
        double diff = p1.diff + t * (p2.diff - p1.diff);
        return query + diff;
    }



private:
    uint16_t week0;
    double cpu0;
    double gps0;
    std::vector<point> inliers_;
    const double total_sec_of_week=7.0*24.0*3600.0;
};

} // namespace w2r

#endif /* W2R_POST_SYNC_H__ */

