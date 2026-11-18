/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "SpriteAudit.h"

#include "../core/Json.hpp"

#include <fstream>
#include <memory>
#include <mutex>
#include <utility>

namespace OpenRCT2::SpriteAudit
{
    namespace
    {
        constexpr const char* kSurfaceNames[] = { "widget", "viewport", "load" };

        const char* NameOf(Surface surface)
        {
            return kSurfaceNames[static_cast<int>(surface)];
        }

        struct Session
        {
            std::mutex lock;
            std::string path;
            std::unique_ptr<Recorder> recorder;
        };

        Session& GetSession()
        {
            static Session session;
            return session;
        }

        // A load scope is per thread: a loader thread's copies must not reclassify the UI thread's draws. A viewport
        // scope is process-wide: the world paints on worker jobs that the scope's thread starts and joins.
        thread_local int _loadDepth = 0;
        std::atomic<int> _viewportDepth{ 0 };

        Surface CurrentSurface()
        {
            if (_loadDepth > 0)
                return Surface::load;
            return _viewportDepth.load() > 0 ? Surface::viewport : Surface::widget;
        }
    } // namespace

    namespace Detail
    {
        std::atomic<bool> gEnabled{ false };

        void RecordG1Slow(uint32_t index)
        {
            auto& session = GetSession();
            std::lock_guard guard(session.lock);
            if (session.recorder)
                session.recorder->recordG1(index, CurrentSurface());
        }

        void RecordObjDataSlow(std::string_view file, int32_t index)
        {
            auto& session = GetSession();
            std::lock_guard guard(session.lock);
            if (session.recorder)
                session.recorder->recordObjData(file, index);
        }
    } // namespace Detail

    Recorder::Recorder(std::string mode, CoverageFn coverage)
        : _mode(std::move(mode))
        , _coverage(std::move(coverage))
    {
    }

    void Recorder::setContext(std::string context)
    {
        _context = std::move(context);
        if (!_context.empty())
            _contexts.insert(_context);
    }

    void Recorder::recordMiss(MissKey key)
    {
        auto& miss = _missing[std::move(key)];
        miss.count++;
        if (!_context.empty())
            miss.contexts.insert(_context);
    }

    void Recorder::recordG1(uint32_t index, Surface surface)
    {
        _drawn.insert(index);
        if (_coverage(index) == Coverage::missing)
            recordMiss({ "g1", NameOf(surface), "", index });
    }

    void Recorder::recordObjData(std::string_view file, int32_t index)
    {
        recordMiss({ "objdata", NameOf(Surface::load), std::string(file), index });
    }

    std::string Recorder::toJson() const
    {
        json_t missing = json_t::array();
        for (const auto& [key, miss] : _missing)
        {
            const auto& [kind, surface, file, index] = key;
            json_t entry = { { "kind", kind }, { "index", index }, { "surface", surface }, { "count", miss.count },
                             { "contexts", miss.contexts } };
            if (!file.empty())
                entry["file"] = file;
            missing.push_back(std::move(entry));
        }

        json_t ranges = json_t::array();
        for (const auto index : _drawn)
        {
            if (!ranges.empty() && ranges.back()[1].get<uint32_t>() + 1 == index)
                ranges.back()[1] = index;
            else
                ranges.push_back({ index, index });
        }

        json_t report = { { "version", kReportVersion },
                          { "mode", _mode },
                          { "contexts", _contexts },
                          { "missing", std::move(missing) },
                          { "drawn", { { "g1", std::move(ranges) } } } };
        return report.dump(1);
    }

    void Start(std::string path, std::string mode, CoverageFn coverage)
    {
        auto& session = GetSession();
        std::lock_guard guard(session.lock);
        session.path = std::move(path);
        session.recorder = std::make_unique<Recorder>(std::move(mode), std::move(coverage));
        Detail::gEnabled.store(true);
    }

    void Stop()
    {
        auto& session = GetSession();
        std::lock_guard guard(session.lock);
        Detail::gEnabled.store(false);
        session.recorder.reset();
        session.path.clear();
    }

    bool IsEnabled()
    {
        return Detail::gEnabled.load();
    }

    void SetContext(std::string_view context)
    {
        if (!IsEnabled())
            return;
        auto& session = GetSession();
        std::lock_guard guard(session.lock);
        if (session.recorder)
            session.recorder->setContext(std::string(context));
    }

    void Flush()
    {
        if (!IsEnabled())
            return;
        auto& session = GetSession();
        std::lock_guard guard(session.lock);
        if (!session.recorder)
            return;
        // A plain stream: the report is a diagnostic, not game data.
        std::ofstream(session.path, std::ios::binary | std::ios::trunc) << session.recorder->toJson() << '\n';
    }

    SurfaceScope::SurfaceScope(Surface surface)
        : _surface(surface)
    {
        switch (_surface)
        {
            case Surface::load:
                _loadDepth++;
                break;
            case Surface::viewport:
                _viewportDepth++;
                break;
            case Surface::widget:
                break;
        }
    }

    SurfaceScope::~SurfaceScope()
    {
        switch (_surface)
        {
            case Surface::load:
                _loadDepth--;
                break;
            case Surface::viewport:
                _viewportDepth--;
                break;
            case Surface::widget:
                break;
        }
    }
} // namespace OpenRCT2::SpriteAudit
