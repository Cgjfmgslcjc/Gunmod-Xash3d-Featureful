#include "bot_drop_memory.h"
#include <algorithm>
#include <cmath>

namespace GunmodBot {
namespace {
const float kDirectionDotMinimum=0.82f;
const float kKnownSafeConfidence=0.70f;
const float kDirectJumpConfidence=0.82f;
const float kKzConfidence=0.90f;
}

DropMemory::DropMemory(std::size_t capacity)
    : m_capacity(capacity ? capacity : 1), m_mapCrc(0) {
    m_observations.reserve(m_capacity);
}

float DropMemory::Distance3D(float ax,float ay,float az,float bx,float by,float bz) {
    const float dx=ax-bx, dy=ay-by, dz=az-bz;
    return std::sqrt(dx*dx+dy*dy+dz*dz);
}

std::size_t DropMemory::FindMatch(const DropObservation& c) const {
    const float cl=std::sqrt(float(c.dirX*c.dirX+c.dirY*c.dirY));
    if (cl<0.001f) return m_observations.size();
    for (std::size_t i=0;i<m_observations.size();++i) {
        const DropObservation& k=m_observations[i];
        if (k.mapCrc!=c.mapCrc) continue;
        const float kl=std::sqrt(float(k.dirX*k.dirX+k.dirY*k.dirY));
        if (kl<0.001f) continue;
        const float dot=(c.dirX*k.dirX+c.dirY*k.dirY)/(cl*kl);
        if (dot<kDirectionDotMinimum) continue;
        if (Distance3D(float(c.edgeX),float(c.edgeY),float(c.edgeZ),
                       float(k.edgeX),float(k.edgeY),float(k.edgeZ))>96.0f) continue;
        if (Distance3D(float(c.landingX),float(c.landingY),float(c.landingZ),
                       float(k.landingX),float(k.landingY),float(k.landingZ))>128.0f) continue;
        return i;
    }
    return m_observations.size();
}

void DropMemory::Record(const DropObservation& input) {
    if (!input.mapCrc) return;
    DropObservation v=input;
    if (!std::isfinite(v.dropHeight) || !std::isfinite(v.predictedDamage) ||
        !std::isfinite(v.actualDamage) || !std::isfinite(v.confidence)) return;
    if (m_mapCrc && m_mapCrc!=input.mapCrc) Clear();
    m_mapCrc=input.mapCrc;
    v.confidence=std::max(0.0f,std::min(1.0f,v.confidence));
    const std::size_t match=FindMatch(v);
    if (match<m_observations.size()) {
        DropObservation& old=m_observations[match];
        if (old.outcome==DropOutcome::Unsafe && !v.successfullyTraversed) {
            old.validationStamp=v.validationStamp;
            return;
        }
        v.confidence=std::max(v.confidence,old.confidence);
        if (v.successfullyTraversed) v.confidence=std::max(v.confidence,0.95f);
        old=v;
        return;
    }
    if (m_observations.size()>=m_capacity) {
        std::size_t victim=0;
        for (std::size_t i=1;i<m_observations.size();++i) {
            const DropObservation& a=m_observations[i];
            const DropObservation& b=m_observations[victim];
            const float sa=a.confidence+(a.successfullyTraversed?1.0f:0.0f);
            const float sb=b.confidence+(b.successfullyTraversed?1.0f:0.0f);
            if (sa<sb) victim=i;
        }
        m_observations[victim]=v;
    } else m_observations.push_back(v);
}

DropDecision DropMemory::Query(const DropQuery& q) const {
    DropDecision r={};
    r.requiresFreshInspection=true;
    r.outcome=DropOutcome::Unknown;
    r.preferredTraversal=DropTraversal::WalkOff;
    if (!q.mapCrc || q.mapCrc!=m_mapCrc ||
        !std::isfinite(q.edgeX) || !std::isfinite(q.edgeY) || !std::isfinite(q.edgeZ) ||
        !std::isfinite(q.dirX) || !std::isfinite(q.dirY) ||
        !std::isfinite(q.landingX) || !std::isfinite(q.landingY) || !std::isfinite(q.landingZ) ||
        !std::isfinite(q.maxEdgeError) || !std::isfinite(q.maxLandingError) ||
        q.maxEdgeError < 0.0f || q.maxLandingError < 0.0f) return r;
    const float ql=std::sqrt(q.dirX*q.dirX+q.dirY*q.dirY);
    if (ql<0.001f) return r;
    for (std::size_t i=0;i<m_observations.size();++i) {
        const DropObservation& k=m_observations[i];
        if (k.mapCrc!=q.mapCrc) continue;
        const float kl=std::sqrt(float(k.dirX*k.dirX+k.dirY*k.dirY));
        if (kl<0.001f) continue;
        const float dot=(q.dirX*k.dirX+q.dirY*k.dirY)/(ql*kl);
        if (dot<kDirectionDotMinimum) continue;
        if (Distance3D(q.edgeX,q.edgeY,q.edgeZ,float(k.edgeX),float(k.edgeY),float(k.edgeZ))>q.maxEdgeError) continue;
        if (Distance3D(q.landingX,q.landingY,q.landingZ,float(k.landingX),float(k.landingY),float(k.landingZ))>q.maxLandingError) continue;
        r.found=true; r.outcome=k.outcome; r.confidence=k.confidence;
        r.rememberedDropHeight=k.dropHeight;
        r.rememberedDamage=k.successfullyTraversed?k.actualDamage:k.predictedDamage;
        r.requiresFreshInspection=(k.outcome==DropOutcome::Unknown || k.confidence<kKnownSafeConfidence);
        if (k.outcome==DropOutcome::Safe && k.successfullyTraversed && k.confidence>=kDirectJumpConfidence) {
            r.requiresFreshInspection=false;
            r.mayUseDirectJump=(k.traversal==DropTraversal::Jump || k.traversal==DropTraversal::KzChain);
            r.preferredTraversal=k.traversal;
            r.mayUseKzChain=(k.traversal==DropTraversal::KzChain && k.confidence>=kKzConfidence);
        } else if (k.outcome==DropOutcome::Cautious) {
            r.preferredTraversal=DropTraversal::ControlledDrop;
        } else if (k.outcome==DropOutcome::Unsafe) {
            r.requiresFreshInspection=false;
            r.preferredTraversal=DropTraversal::WalkOff;
        }
        return r;
    }
    return r;
}

void DropMemory::ResetForMap(std::uint32_t mapCrc) { Clear(); m_mapCrc=mapCrc; }
void DropMemory::Clear() { m_observations.clear(); }
}