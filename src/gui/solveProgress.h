#pragma once

#include <QRegularExpression>
#include <optional>
#include <algorithm>
#include <cstddef>
#include <vector>

class SolveProgress
{
public:
    struct Estimate
    {
        int run;
        int percent;
    };

    static std::optional<Estimate> parse(const QString &message)
    {
        // Mesh preparation also reports percentages, independent of solver progress.
        static const QRegularExpression pattern(
            R"(^Run (\d+): (?:Solver(?: \(matching\))?:|\(solver\)) (\d+)% complete(?:\.\.\.)?$)");
        const auto match = pattern.match(message);
        if(!match.hasMatch())
            return std::nullopt;
        bool validRun, validPercent;
        const int run = match.captured(1).toInt(&validRun);
        const int percent = match.captured(2).toInt(&validPercent);
        if(!validRun || !validPercent)
            return std::nullopt;
        return Estimate{run, percent};
    }

    bool finish(int result, bool canceled)
    {
        reset();
        // NinjaStartRuns returns 1 for a successful solve.
        return result == 1 && !canceled;
    }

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
