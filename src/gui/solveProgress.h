#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

class SolveProgress
{
public:
    void reset(std::size_t count = 0)
    {
        runs.assign(count, 0);
        total = 0;
    }

    int update(int run, int percent)
    {
        if(run < 0 || static_cast<std::size_t>(run) >= runs.size())
            return -1;

        int &previous = runs[run];
        percent = std::min(percent, 100);
        if(percent <= previous)
            return -1;

        total += percent - previous;
        previous = percent;
        // Solver estimates can reach 100 before output files have been written.
        return std::min(99, static_cast<int>(total / runs.size()));
    }

private:
    std::vector<int> runs;
    long long total = 0;
};
