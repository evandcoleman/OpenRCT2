/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <tuple>

/**
 * Zoo fork: the sprite coverage audit (D-2303). While ZOO_SPRITE_AUDIT=<path> is set, every g1 image the
 * game resolves is counted and, in open-graphics mode, every one that has no open replacement is reported
 * with the surface it was drawn on and the walk stage (context) that drew it. The report is versioned JSON:
 *
 *   {version:1, mode:"open"|"rct2", contexts:[...],
 *    missing:[{kind:"g1"|"objdata", index, file?, surface:"widget"|"viewport"|"load", count, contexts:[...]}],
 *    drawn:{g1:[[start,end],...]}}
 *
 * `missing` means not open and not intentionally blank. `widget` misses are UI sprites (M13 fixes them);
 * `viewport` misses are world art (M15's backlog); `load` is an image an object asked for while loading, a g1
 * image it copies (`$G1` ranges, terrain patterns) or an ObjData image, which no draw has asked for yet. tools/zoo-art/sprite_audit.py merges reports and gates on them.
 */
namespace OpenRCT2::SpriteAudit
{
    constexpr const char* kEnvAudit = "ZOO_SPRITE_AUDIT";
    constexpr int kReportVersion = 1;

    enum class Surface
    {
        widget,
        viewport,
        load, // an object copying a g1 image at load time: not a draw
    };

    enum class Coverage
    {
        covered,
        intentionallyBlank,
        missing,
    };

    using CoverageFn = std::function<Coverage(uint32_t g1Index)>;

    /** Accumulates hits and renders the JSON report. Not thread-safe; the process-wide wrapper locks. */
    class Recorder
    {
    public:
        Recorder(std::string mode, CoverageFn coverage);

        void setContext(std::string context);
        void recordG1(uint32_t index, Surface surface);
        void recordObjData(std::string_view file, int32_t index);
        std::string toJson() const;

    private:
        struct Miss
        {
            uint64_t count{};
            std::set<std::string> contexts;
        };
        // (kind, surface, file, index): ordered so the report is stable.
        using MissKey = std::tuple<std::string, std::string, std::string, int64_t>;

        void recordMiss(MissKey key);

        std::string _mode;
        CoverageFn _coverage;
        std::string _context;
        std::set<std::string> _contexts;
        std::set<uint32_t> _drawn;
        std::map<MissKey, Miss> _missing;
    };

    namespace Detail
    {
        extern std::atomic<bool> gEnabled;
        void RecordG1Slow(uint32_t index);
        void RecordObjDataSlow(std::string_view file, int32_t index);
    } // namespace Detail

    /** Starts the process-wide audit; `path` is where Flush writes. Replaces any running audit. */
    void Start(std::string path, std::string mode, CoverageFn coverage);
    void Stop();
    bool IsEnabled();
    void SetContext(std::string_view context);
    /** Writes the report to the Start path. No-op when disabled. */
    void Flush();

    /** One branch when the audit is off. The surface is the one set by the innermost SurfaceScope. */
    inline void RecordG1(uint32_t index)
    {
        if (Detail::gEnabled.load(std::memory_order_relaxed))
            Detail::RecordG1Slow(index);
    }
    inline void RecordObjData(std::string_view file, int32_t index)
    {
        if (Detail::gEnabled.load(std::memory_order_relaxed))
            Detail::RecordObjDataSlow(file, index);
    }

    /**
     * Everything resolved inside the scope counts as `surface`; outside any scope it is a widget. A load scope
     * covers its own thread only; a viewport scope covers every thread while it lasts, for the world's paint jobs.
     */
    class SurfaceScope
    {
    public:
        explicit SurfaceScope(Surface surface);
        ~SurfaceScope();
        SurfaceScope(const SurfaceScope&) = delete;
        SurfaceScope& operator=(const SurfaceScope&) = delete;

    private:
        Surface _surface;
    };
} // namespace OpenRCT2::SpriteAudit
