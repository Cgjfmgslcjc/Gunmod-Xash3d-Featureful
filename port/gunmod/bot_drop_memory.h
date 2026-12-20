#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace GunmodBot {
enum class DropOutcome : std::uint8_t { Unknown=0, Safe=1, Cautious=2, Unsafe=3 };
enum class DropTraversal : std::uint8_t { WalkOff=0, ControlledDrop=1, Jump=2, KzChain=3 };

struct DropObservation {
    std::uint32_t mapCrc;
    int edgeX, edgeY, edgeZ;
    int dirX, dirY;
    int landingX, landingY, landingZ;
    float dropHeight, predictedDamage, actualDamage, confidence;
    DropOutcome outcome;
    DropTraversal traversal;
    bool successfullyTraversed;
    std::uint32_t validationStamp;
};

struct DropQuery {
    std::uint32_t mapCrc;
    float edgeX, edgeY, edgeZ;
    float dirX, dirY;
    float landingX, landingY, landingZ;
    float maxEdgeError, maxLandingError;
};

struct DropDecision {
    bool found, requiresFreshInspection, mayUseDirectJump, mayUseKzChain;
    DropOutcome outcome;
    DropTraversal preferredTraversal;
    float confidence, rememberedDropHeight, rememberedDamage;
};

// Keep one instance for the map lifetime, not per bot life. Respawn must not
// clear it. The caller remains responsible for live collision/landing checks.
class DropMemory {
public:
    explicit DropMemory(std::size_t capacity=256);
    void Record(const DropObservation& observation);
    DropDecision Query(const DropQuery& query) const;
    void ResetForMap(std::uint32_t mapCrc);
    void Clear();
    std::size_t Size() const { return m_observations.size(); }
    std::uint32_t MapCrc() const { return m_mapCrc; }
private:
    static float Distance3D(float ax,float ay,float az,float bx,float by,float bz);
    std::size_t FindMatch(const DropObservation& observation) const;
    std::size_t m_capacity;
    std::uint32_t m_mapCrc;
    std::vector<DropObservation> m_observations;
};
}