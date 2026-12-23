#pragma once

#include "frontier/core/error.h"
#include "frontier/core/math.h"
#include "frontier/jobs/job_system.h"

#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace frontier {

struct CellCoord {
    int x{0};
    int z{0};
    friend bool operator==(const CellCoord&, const CellCoord&) = default;
};

/// Unloaded cells have no entry. Inactive cells keep their data but are not used, so walking back
/// and forth over a border does not reload anything.
enum class CellState : std::uint8_t { Unloaded, Requested, Loading, Ready, Active, Inactive };

struct CellCounts {
    std::size_t requested{0};
    std::size_t loading{0};
    std::size_t ready{0};
    std::size_t active{0};
    std::size_t inactive{0};
};

struct CellStreamerConfig {
    float cellSize{128.0F};
    float keepMargin{64.0F}; ///< Cells stay resident this far beyond the active radius.
    std::size_t maxLoading{4};
    std::size_t maxActivationsPerUpdate{2};
    CellCoord minCell{-1'000'000, -1'000'000}; ///< Inclusive world limits.
    CellCoord maxCell{1'000'000, 1'000'000};
};

/// Keeps square cells around a focus point loaded, nearest first.
///
/// Build runs on background workers and must only read shared immutable data. Activate and Release
/// run inside Update and Clear on the calling thread. Payload is what Build returns; Resident is
/// what Activate makes of it, for example GPU handles. Main thread only.
template <typename Payload, typename Resident>
class CellStreamer {
public:
    using Build = std::function<Payload(CellCoord)>;
    using Activate = std::function<Result<Resident>(CellCoord, Payload&)>;
    using Release = std::function<void(Resident&)>;

    CellStreamer(const CellStreamerConfig& config, Build build)
        : config_(config), build_(std::make_shared<const Build>(std::move(build))) {}

    /// Returns the first activation error, after which that cell is loaded again.
    Result<void> Update(Vec2 focus, float radius, JobSystem& jobs, const Activate& activate,
                        const Release& release) {
        Request(focus, radius);
        std::vector<Entry*> ready;
        std::vector<Entry*> requested;
        std::size_t loading = 0;
        for (auto it = cells_.begin(); it != cells_.end();) {
            Entry& cell = it->second;
            cell.distance = Distance(cell.coord, focus);
            if (cell.state == CellState::Loading && cell.group.Done()) {
                cell.state = CellState::Ready;
            }
            const bool finished = cell.state != CellState::Loading;
            if (finished && cell.distance > radius + config_.keepMargin) {
                if (cell.resident) {
                    release(*cell.resident);
                }
                it = cells_.erase(it);
                continue;
            }
            switch (cell.state) {
            case CellState::Active:
            case CellState::Inactive:
                cell.state = cell.distance <= radius ? CellState::Active : CellState::Inactive;
                break;
            case CellState::Ready: ready.push_back(&cell); break;
            case CellState::Requested: requested.push_back(&cell); break;
            case CellState::Loading: ++loading; break;
            case CellState::Unloaded: break;
            }
            ++it;
        }

        const auto nearer = [](const Entry* a, const Entry* b) {
            return a->distance < b->distance;
        };
        Result<void> outcome;
        std::ranges::sort(ready, nearer);
        for (std::size_t i = 0; i < std::min(ready.size(), config_.maxActivationsPerUpdate); ++i) {
            Entry& cell = *ready[i];
            std::optional<Payload>& payload = *cell.payload;
            if (!payload) {
                continue; // Not reachable: a cell is ready only once its job has stored a payload.
            }
            auto resident = activate(cell.coord, *payload);
            cell.payload.reset();
            if (!resident) {
                cell.state = CellState::Requested;
                outcome = std::unexpected(resident.error());
                break;
            }
            cell.resident = std::move(*resident);
            cell.state = cell.distance <= radius ? CellState::Active : CellState::Inactive;
        }

        std::ranges::sort(requested, nearer);
        for (Entry* cell : requested) {
            if (loading >= config_.maxLoading) {
                break;
            }
            ++loading;
            cell->state = CellState::Loading;
            cell->payload = std::make_shared<std::optional<Payload>>();
            cell->group = JobGroup();
            // The job owns everything it touches, so the streamer may go away first.
            jobs.SubmitBackground(cell->group,
                                  [build = build_, slot = cell->payload, coord = cell->coord] {
                                      slot->emplace((*build)(coord));
                                  });
        }
        UpdateCompleteRadius(radius);
        return outcome;
    }

    /// Releases every resident cell and forgets the rest.
    void Clear(const Release& release) {
        for (auto& [key, cell] : cells_) {
            if (cell.resident) {
                release(*cell.resident);
            }
        }
        cells_.clear();
        completeRadius_ = 0.0F;
    }

    /// Calls visit(coord, resident, distance) for each active cell.
    template <typename Visit>
    void ForEachActive(const Visit& visit) const {
        for (const auto& [key, cell] : cells_) {
            if (cell.state == CellState::Active && cell.resident) {
                visit(cell.coord, *cell.resident, cell.distance);
            }
        }
    }

    [[nodiscard]] CellState State(CellCoord coord) const {
        const auto found = cells_.find(Key(coord));
        return found == cells_.end() ? CellState::Unloaded : found->second.state;
    }

    [[nodiscard]] CellCounts Counts() const {
        CellCounts counts;
        for (const auto& [key, cell] : cells_) {
            switch (cell.state) {
            case CellState::Requested: ++counts.requested; break;
            case CellState::Loading: ++counts.loading; break;
            case CellState::Ready: ++counts.ready; break;
            case CellState::Active: ++counts.active; break;
            case CellState::Inactive: ++counts.inactive; break;
            case CellState::Unloaded: break;
            }
        }
        return counts;
    }

    /// Everything closer to the focus than this is active.
    [[nodiscard]] float CompleteRadius() const noexcept { return completeRadius_; }

    /// Distance from a point to the nearest edge of a cell; zero inside.
    [[nodiscard]] float Distance(CellCoord coord, Vec2 point) const {
        const Vec2 low{static_cast<float>(coord.x) * config_.cellSize,
                       static_cast<float>(coord.z) * config_.cellSize};
        const Vec2 nearest = glm::clamp(point, low, low + Vec2(config_.cellSize));
        return glm::distance(point, nearest);
    }

private:
    struct Entry {
        CellCoord coord;
        CellState state{CellState::Requested};
        float distance{0.0F};
        JobGroup group;
        std::shared_ptr<std::optional<Payload>> payload;
        std::optional<Resident> resident;
    };

    static std::uint64_t Key(CellCoord coord) {
        return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(coord.x)) << 32U) |
               static_cast<std::uint32_t>(coord.z);
    }

    void Request(Vec2 focus, float radius) {
        const auto cell = [this](float value) {
            return static_cast<int>(std::floor(value / config_.cellSize));
        };
        const int minX = std::max(cell(focus.x - radius), config_.minCell.x);
        const int maxX = std::min(cell(focus.x + radius), config_.maxCell.x);
        const int minZ = std::max(cell(focus.y - radius), config_.minCell.z);
        const int maxZ = std::min(cell(focus.y + radius), config_.maxCell.z);
        for (int z = minZ; z <= maxZ; ++z) {
            for (int x = minX; x <= maxX; ++x) {
                const CellCoord coord{x, z};
                if (Distance(coord, focus) <= radius) {
                    Entry& entry = cells_[Key(coord)];
                    entry.coord = coord;
                }
            }
        }
    }

    void UpdateCompleteRadius(float radius) {
        completeRadius_ = radius;
        for (const auto& [key, cell] : cells_) {
            if (cell.state != CellState::Active && cell.state != CellState::Inactive) {
                completeRadius_ = std::min(completeRadius_, cell.distance);
            }
        }
    }

    CellStreamerConfig config_;
    std::shared_ptr<const Build> build_;
    std::unordered_map<std::uint64_t, Entry> cells_;
    float completeRadius_{0.0F};
};

} // namespace frontier
