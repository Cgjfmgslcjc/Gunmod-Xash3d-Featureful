#include "extdll.h"
#include "enginecallback.h"
#include "weapons.h"
#include "gunmod_entity_registry.h"

#include <cstdlib>
#include <cctype>
#include <cstdio>
#include <cerrno>
#include <cmath>
#include <list>
#include <map>
#include <climits>

namespace
{
std::list<GunmodEntityDefinition> g_definitions;
int g_nextId = 10000;

void SetError(std::string* error, const char* message)
{
    if (error) *error = message ? message : "unknown parse error";
}

bool IsClassnameChar(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-';
}

bool ParseInteger(const std::string& value, int& result)
{
    if (value.empty()) return false;
    errno = 0;
    char* end = 0;
    const long parsed = std::strtol(value.c_str(), &end, 10);
    if (errno == ERANGE || !end || *end || parsed < INT_MIN || parsed > INT_MAX)
        return false;
    result = static_cast<int>(parsed);
    return true;
}

bool ParseFloat(const std::string& value, float& result)
{
    if (value.empty()) return false;
    errno = 0;
    char* end = 0;
    const float parsed = std::strtof(value.c_str(), &end);
    if (errno == ERANGE || !end || *end || !std::isfinite(parsed))
        return false;
    result = parsed;
    return true;
}

bool ParseVector3(const std::string& value, float result[3])
{
    float x = 0.0f, y = 0.0f, z = 0.0f;
    char extra = 0;
    if (std::sscanf(value.c_str(), "%f %f %f %c", &x, &y, &z, &extra) != 3)
        return false;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        return false;
    result[0] = x;
    result[1] = y;
    result[2] = z;
    return true;
}

class CFGReader
{
public:
    explicit CFGReader(const char* text) : m_text(text ? text : ""), m_pos(0), m_error(false) {}

    bool ReadToken(std::string& out)
    {
        out.clear();
        SkipSpaceAndComments();
        const char c = m_text[m_pos];
        if (!c) return false;
        if (c == '{' || c == '}' || c == '=') {
            out.push_back(c);
            ++m_pos;
            return true;
        }
        if (c == '"') {
            ++m_pos;
            while (m_text[m_pos] && m_text[m_pos] != '"') {
                if (m_text[m_pos] == '\\') {
                    ++m_pos;
                    if (!m_text[m_pos]) {
                        m_error = true;
                        return false;
                    }
                }
                out.push_back(m_text[m_pos++]);
            }
            if (m_text[m_pos] != '"') {
                m_error = true;
                return false;
            }
            ++m_pos;
            return true;
        }
        while (m_text[m_pos] && !std::isspace(static_cast<unsigned char>(m_text[m_pos])) &&
               m_text[m_pos] != '{' && m_text[m_pos] != '}' && m_text[m_pos] != '=') {
            out.push_back(m_text[m_pos++]);
        }
        return !out.empty();
    }

    bool HasError() const { return m_error; }

private:
    void SkipSpaceAndComments()
    {
        for (;;) {
            while (std::isspace(static_cast<unsigned char>(m_text[m_pos]))) ++m_pos;
            if (m_text[m_pos] == '#' || (m_text[m_pos] == '/' && m_text[m_pos + 1] == '/')) {
                while (m_text[m_pos] && m_text[m_pos] != '\n') ++m_pos;
                continue;
            }
            break;
        }
    }
    const char* m_text;
    size_t m_pos;
    bool m_error;
};

bool AssignField(GunmodEntityDefinition& d, const std::string& key, const std::string& value)
{
    if (key == "classname") d.classname = value;
    else if (key == "type") d.type = value;
    else if (key == "base") d.base = value;
    else if (key == "model" || key == "model_world") d.model = value;
    else if (key == "script") d.script = value;
    else if (key == "item_effect") d.itemEffect = value;
    else if (key == "ammo_type") d.ammoType = value;
    else if (key == "weapon_base") d.weaponBase = value;
    else if (key == "move_type") d.moveType = value;
    else if (key == "solid") d.solidType = value;
    else if (key == "gravity") {
        if (!ParseFloat(value, d.gravity)) return false;
        d.hasGravity = true;
    }
    else if (key == "friction") {
        if (!ParseFloat(value, d.friction)) return false;
        d.hasFriction = true;
    }
    else if (key == "pickup_armor") {
        if (!ParseFloat(value, d.pickupArmor)) return false;
        d.hasPickupArmor = true;
    }
    else if (key == "ammo_amount") {
        if (!ParseInteger(value, d.pickupAmmoAmount)) return false;
        d.hasPickupAmmoAmount = true;
    }
    else if (key == "pickup_health") {
        if (!ParseFloat(value, d.pickupHealth)) return false;
        d.hasPickupHealth = true;
    }
    else if (key == "id") {
        if (!ParseInteger(value, d.id)) return false;
    }
    else if (key == "health") {
        if (!ParseFloat(value, d.health)) return false;
        d.hasHealth = true;
    }
    else if (key == "mins") {
        if (!ParseVector3(value, d.mins)) return false;
        d.hasMins = true;
    }
    else if (key == "maxs") {
        if (!ParseVector3(value, d.maxs)) return false;
        d.hasMaxs = true;
    }
    else return false;
    return true;
}

bool ValidIdentityAndValues(const GunmodEntityDefinition& d, std::string* error)
{
    if (d.classname.empty()) { SetError(error, "entity classname is required"); return false; }
    if (d.classname.size() > 63) { SetError(error, "classname exceeds 63 characters"); return false; }
    for (size_t i = 0; i < d.classname.size(); ++i) {
        if (!IsClassnameChar(d.classname[i])) { SetError(error, "classname contains unsupported characters"); return false; }
    }
    if (d.id < 0) { SetError(error, "entity id cannot be negative"); return false; }
    if (d.hasHealth && (!std::isfinite(d.health) || d.health < 0.0f)) {
        SetError(error, "entity health must be finite and cannot be negative");
        return false;
    }
    if (d.hasPickupHealth && (!std::isfinite(d.pickupHealth) || d.pickupHealth <= 0.0f)) {
        SetError(error, "pickup_health must be finite and greater than zero");
        return false;
    }
    if (d.hasPickupArmor && (!std::isfinite(d.pickupArmor) || d.pickupArmor <= 0.0f)) {
        SetError(error, "pickup_armor must be finite and greater than zero");
        return false;
    }
    if (d.hasPickupAmmoAmount && d.pickupAmmoAmount <= 0) {
        SetError(error, "ammo_amount must be greater than zero");
        return false;
    }
    if (d.hasGravity && (!std::isfinite(d.gravity) || d.gravity < 0.0f || d.gravity > 10.0f)) {
        SetError(error, "gravity must be between 0 and 10");
        return false;
    }
    if (d.hasFriction && (!std::isfinite(d.friction) || d.friction < 0.0f || d.friction > 10.0f)) {
        SetError(error, "friction must be between 0 and 10");
        return false;
    }
    if (d.hasMins != d.hasMaxs) {
        SetError(error, "entity bounds require both mins and maxs");
        return false;
    }
    if (d.hasMins) {
        for (int axis = 0; axis < 3; ++axis) {
            if (!std::isfinite(d.mins[axis]) || !std::isfinite(d.maxs[axis]) ||
                d.mins[axis] >= d.maxs[axis]) {
                SetError(error, "entity mins must be smaller than maxs on every axis");
                return false;
            }
        }
    }
    return true;
}

bool ResolveOne(const std::string& classname,
                std::map<std::string, GunmodEntityDefinition*>& definitions,
                std::map<std::string, int>& states,
                std::string* error)
{
    std::map<std::string, GunmodEntityDefinition*>::iterator found = definitions.find(classname);
    if (found == definitions.end()) return false;
    int& state = states[classname];
    if (state == 2) return true;
    if (state == 1) {
        SetError(error, "entity inheritance cycle detected");
        return false;
    }
    state = 1;

    GunmodEntityDefinition& child = *found->second;
    if (!child.base.empty()) {
        std::map<std::string, GunmodEntityDefinition*>::iterator parentIt = definitions.find(child.base);
        if (parentIt == definitions.end()) {
            SetError(error, "entity inheritance parent does not exist");
            return false;
        }
        if (!ResolveOne(child.base, definitions, states, error)) return false;

        const GunmodEntityDefinition& parent = *parentIt->second;
        if (child.type.empty()) child.type = parent.type;
        if (child.model.empty()) child.model = parent.model;
        if (child.moveType.empty()) child.moveType = parent.moveType;
        if (child.solidType.empty()) child.solidType = parent.solidType;
        if (!child.hasGravity && parent.hasGravity) {
            child.gravity = parent.gravity;
            child.hasGravity = true;
        }
        if (!child.hasFriction && parent.hasFriction) {
            child.friction = parent.friction;
            child.hasFriction = true;
        }
        if (child.script.empty()) child.script = parent.script;
        if (child.itemEffect.empty()) child.itemEffect = parent.itemEffect;
        if (child.ammoType.empty()) child.ammoType = parent.ammoType;
        if (child.weaponBase.empty()) child.weaponBase = parent.weaponBase;
        if (!child.hasPickupArmor && parent.hasPickupArmor) {
            child.pickupArmor = parent.pickupArmor;
            child.hasPickupArmor = true;
        }
        if (!child.hasPickupAmmoAmount && parent.hasPickupAmmoAmount) {
            child.pickupAmmoAmount = parent.pickupAmmoAmount;
            child.hasPickupAmmoAmount = true;
        }
        if (!child.hasPickupHealth && parent.hasPickupHealth) {
            child.pickupHealth = parent.pickupHealth;
            child.hasPickupHealth = true;
        }
        if (!child.hasHealth && parent.hasHealth) {
            child.health = parent.health;
            child.hasHealth = true;
        }
        if (!child.hasMins && parent.hasMins) {
            for (int axis = 0; axis < 3; ++axis) child.mins[axis] = parent.mins[axis];
            child.hasMins = true;
        }
        if (!child.hasMaxs && parent.hasMaxs) {
            for (int axis = 0; axis < 3; ++axis) child.maxs[axis] = parent.maxs[axis];
            child.hasMaxs = true;
        }
    }

    if (child.type.empty()) {
        SetError(error, "entity type is required (directly or through base)");
        return false;
    }
    state = 2;
    return true;
}

bool ResolveInheritance(std::list<GunmodEntityDefinition>& definitions, std::string* error)
{
    std::map<std::string, GunmodEntityDefinition*> byName;
    std::map<std::string, int> states;
    for (std::list<GunmodEntityDefinition>::iterator it = definitions.begin();
         it != definitions.end(); ++it)
        byName[it->classname] = &*it;

    for (std::map<std::string, GunmodEntityDefinition*>::const_iterator it = byName.begin();
         it != byName.end(); ++it) {
        if (!ResolveOne(it->first, byName, states, error)) return false;
    }
    return true;
}

bool IsSupportedDynamicWeapon(const GunmodEntityDefinition& d)
{
    if (d.type != "weapon" || d.weaponBase.empty())
        return false;

    const int weaponId = GetWeaponIdByName(d.weaponBase.c_str());
    if (weaponId <= 0 || weaponId >= MAX_WEAPONS)
        return false;

    const WeaponInfo& info = AccessWeaponInfo(weaponId);
    if (!info.pWeapon || !info.pWeapon->MyConfigurableWeaponPointer())
        return false;

    const WeaponParameters& params = GetWeaponParameters(weaponId);
    // A dynamic wrapper can reuse Featureful's parameter-driven fire paths,
    // but cannot reproduce a concrete weapon's custom NativeAttack override.
    return params.fire.fireType.Get(false) != WeaponParameters::Fire::NATIVE &&
           params.fire.fireType.Get(true) != WeaponParameters::Fire::NATIVE;
}

bool ValidDefinition(const GunmodEntityDefinition& d, std::string* error)
{
    if (!ValidIdentityAndValues(d, error)) return false;
    if (d.type.empty()) { SetError(error, "entity type is required"); return false; }
    // Type-specific checks run after inheritance resolution so item effects
    // and configurable weapon bases may be supplied by a parent definition.
    if (d.type == "prop" || d.type == "entity") {
        if (!d.moveType.empty() && d.moveType != "none" && d.moveType != "toss" &&
            d.moveType != "bounce" && d.moveType != "fly" && d.moveType != "noclip") {
            SetError(error, "move_type must be none, toss, bounce, fly or noclip");
            return false;
        }
        if (!d.solidType.empty() && d.solidType != "not" && d.solidType != "bbox") {
            SetError(error, "solid must be not or bbox for dynamic props/entities");
            return false;
        }
        if (d.type == "entity" && (!d.moveType.empty() || !d.solidType.empty() || d.hasGravity || d.hasFriction)) {
            SetError(error, "physics properties are currently supported only by prop definitions");
            return false;
        }
    } else if (d.type == "item" || d.type == "npc" || d.type == "weapon") {
        if (!d.moveType.empty() || !d.solidType.empty() || d.hasGravity || d.hasFriction) {
            SetError(error, "physics properties are supported only by prop definitions");
            return false;
        }
    }
    if (d.type == "item") {
        if (d.model.empty()) {
            SetError(error, "dynamic item requires a model");
            return false;
        }
        if (d.itemEffect == "health") {
            if (!d.hasPickupHealth) { SetError(error, "health item requires pickup_health"); return false; }
        } else if (d.itemEffect == "armor") {
            if (!d.hasPickupArmor) { SetError(error, "armor item requires pickup_armor"); return false; }
        } else if (d.itemEffect == "ammo") {
            if (d.ammoType.empty() || !d.hasPickupAmmoAmount) {
                SetError(error, "ammo item requires ammo_type and ammo_amount");
                return false;
            }
            if (!CBasePlayerWeapon::GetAmmoType(d.ammoType.c_str())) {
                SetError(error, "ammo item references an unknown ammo_type");
                return false;
            }
        } else {
            SetError(error, "unsupported dynamic item_effect (health, armor, ammo)");
            return false;
        }
    } else if (d.type == "npc") {
        if (d.model.empty()) {
            SetError(error, "dynamic npc requires a monster model");
            return false;
        }
        if (d.hasHealth && d.health <= 0.0f) {
            SetError(error, "dynamic npc health must be greater than zero");
            return false;
        }
    } else if (d.type == "weapon") {
        if (!d.model.empty()) {
            SetError(error, "dynamic weapon aliases inherit their world model from weapon_base");
            return false;
        }
        if (!IsSupportedDynamicWeapon(d)) {
            SetError(error, "weapon_base must name a registered parameter-driven configurable weapon");
            return false;
        }
    } else if (d.type != "prop" && d.type != "entity") {
        SetError(error, "unsupported dynamic entity type (prop, entity, item, weapon, npc)");
        return false;
    }
    return true;
}

bool CommitDefinitions(const std::vector<GunmodEntityDefinition>& incoming, std::string* error)
{
    std::list<GunmodEntityDefinition> candidate = g_definitions;
    int nextId = g_nextId;

    for (size_t i = 0; i < incoming.size(); ++i) {
        GunmodEntityDefinition d = incoming[i];
        if (!ValidIdentityAndValues(d, error)) return false;

        for (std::list<GunmodEntityDefinition>::const_iterator it = candidate.begin();
             it != candidate.end(); ++it) {
            if (it->classname == d.classname) {
                SetError(error, "duplicate entity classname");
                return false;
            }
            if (d.id != 0 && it->id == d.id) {
                SetError(error, "duplicate entity id");
                return false;
            }
        }

        if (d.id == 0) {
            while (nextId > 0) {
                bool used = false;
                for (std::list<GunmodEntityDefinition>::const_iterator it = candidate.begin();
                     it != candidate.end(); ++it) {
                    if (it->id == nextId) { used = true; break; }
                }
                if (!used) break;
                ++nextId;
            }
            if (nextId <= 0 || nextId == INT_MAX) {
                SetError(error, "dynamic entity id space exhausted");
                return false;
            }
            d.id = nextId++;
        } else if (d.id >= nextId) {
            if (d.id == INT_MAX) {
                SetError(error, "explicit entity id leaves no room for automatic ids");
                return false;
            }
            nextId = d.id + 1;
        }
        candidate.push_back(d);
    }

    if (!ResolveInheritance(candidate, error)) return false;
    for (std::list<GunmodEntityDefinition>::const_iterator it = candidate.begin();
         it != candidate.end(); ++it) {
        if (!ValidDefinition(*it, error)) return false;
    }

    g_definitions.swap(candidate);
    g_nextId = nextId;
    return true;
}

bool ParseHex4(const char*& p, unsigned int& value)
{
    value = 0;
    for (int i = 0; i < 4; ++i) {
        if (!*p) return false;
        const char c = *p++;
        unsigned int digit = 0;
        if (c >= '0' && c <= '9') digit = static_cast<unsigned int>(c - '0');
        else if (c >= 'a' && c <= 'f') digit = static_cast<unsigned int>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') digit = static_cast<unsigned int>(c - 'A' + 10);
        else return false;
        value = (value << 4) | digit;
    }
    return true;
}

void AppendUTF8(std::string& out, unsigned int codepoint)
{
    if (codepoint <= 0x7F) out.push_back(static_cast<char>(codepoint));
    else if (codepoint <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

bool ParseJSONString(const char*& p, std::string& out)
{
    if (*p != '"') return false;
    ++p;
    out.clear();
    while (*p && *p != '"') {
        if (static_cast<unsigned char>(*p) < 0x20) return false;
        if (*p == '\\') {
            ++p;
            if (!*p) return false;
            switch (*p) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                ++p;
                unsigned int codepoint = 0;
                if (!ParseHex4(p, codepoint) || codepoint == 0) return false;
                if (codepoint >= 0xD800 && codepoint <= 0xDBFF) {
                    if (p[0] != '\\' || p[1] != 'u') return false;
                    p += 2;
                    unsigned int low = 0;
                    if (!ParseHex4(p, low) || low < 0xDC00 || low > 0xDFFF) return false;
                    codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
                } else if (codepoint >= 0xDC00 && codepoint <= 0xDFFF) {
                    return false;
                }
                AppendUTF8(out, codepoint);
                continue;
            }
            default: return false;
            }
            ++p;
        } else {
            out.push_back(*p++);
        }
    }
    if (*p != '"') return false;
    ++p;
    return true;
}

void SkipJSONSpace(const char*& p)
{
    while (*p && std::isspace(static_cast<unsigned char>(*p))) ++p;
}

bool ParseJSONObject(const char*& p, GunmodEntityDefinition& d, std::string* error)
{
    std::map<std::string, bool> seenKeys;
    SkipJSONSpace(p);
    if (*p != '{') { SetError(error, "expected JSON object"); return false; }
    ++p;
    SkipJSONSpace(p);
    if (*p == '}') { ++p; return true; }

    for (;;) {
        std::string key, value;
        if (!ParseJSONString(p, key)) { SetError(error, "expected JSON property name"); return false; }
        if (seenKeys.find(key) != seenKeys.end()) {
            SetError(error, "duplicate JSON entity property");
            return false;
        }
        seenKeys[key] = true;
        SkipJSONSpace(p);
        if (*p != ':') { SetError(error, "expected ':' after JSON property"); return false; }
        ++p;
        SkipJSONSpace(p);

        if (*p == '"') {
            if (!ParseJSONString(p, value)) { SetError(error, "invalid JSON string or escape"); return false; }
        } else {
            const char* begin = p;
            while (*p && *p != ',' && *p != '}' && !std::isspace(static_cast<unsigned char>(*p))) ++p;
            if (begin == p) { SetError(error, "missing JSON property value"); return false; }
            value.assign(begin, p - begin);
            if (value == "null" || value == "true" || value == "false" ||
                value.find_first_of("{}[]") != std::string::npos) {
                SetError(error, "entity properties must use supported scalar values");
                return false;
            }
        }

        if (!AssignField(d, key, value)) {
            SetError(error, "unsupported JSON entity property or invalid property value");
            return false;
        }
        SkipJSONSpace(p);
        if (*p == ',') {
            ++p;
            SkipJSONSpace(p);
            if (*p == '}' || !*p) { SetError(error, "trailing comma or incomplete JSON object"); return false; }
            continue;
        }
        if (*p == '}') { ++p; return true; }
        SetError(error, "expected ',' or '}' in JSON object");
        return false;
    }
}

bool ParseCFGDefinitions(const char* text, std::vector<GunmodEntityDefinition>& parsed, std::string* error)
{
    CFGReader reader(text);
    std::string token;
    while (reader.ReadToken(token)) {
        if (token != "entity") { SetError(error, "expected 'entity' declaration"); return false; }
        GunmodEntityDefinition d;
        if (!reader.ReadToken(d.classname)) { SetError(error, "missing entity classname"); return false; }
        if (!reader.ReadToken(token) || token != "{") { SetError(error, "expected '{' after classname"); return false; }
        bool closed = false;
        std::map<std::string, bool> seenKeys;
        while (reader.ReadToken(token)) {
            if (token == "}") { closed = true; break; }
            const std::string key = token;
            if (seenKeys.find(key) != seenKeys.end()) {
                SetError(error, "duplicate CFG entity property");
                return false;
            }
            seenKeys[key] = true;
            if (key == "classname") {
                SetError(error, "CFG classname is declared after 'entity' and cannot be overridden in its block");
                return false;
            }
            std::string value;
            if (!reader.ReadToken(value)) { SetError(error, "missing value in entity block"); return false; }
            if (value == "=") {
                if (!reader.ReadToken(value)) { SetError(error, "missing value after '='"); return false; }
            }
            if (!AssignField(d, key, value)) { SetError(error, "unsupported CFG entity property or invalid value"); return false; }
        }
        if (reader.HasError()) { SetError(error, "unterminated quoted CFG token"); return false; }
        if (!closed) { SetError(error, "unterminated entity block"); return false; }
        parsed.push_back(d);
    }
    if (reader.HasError()) { SetError(error, "unterminated quoted CFG token"); return false; }
    if (parsed.empty()) { SetError(error, "CFG file contains no entity definitions"); return false; }
    return true;
}

bool ParseJSONDefinitions(const char* text, std::vector<GunmodEntityDefinition>& parsed, std::string* error)
{
    if (!text) { SetError(error, "JSON input is null"); return false; }
    const char* p = text;
    SkipJSONSpace(p);
    const bool array = (*p == '[');
    if (array) ++p;

    for (;;) {
        SkipJSONSpace(p);
        if (array && *p == ']') {
            ++p;
            break;
        }
        GunmodEntityDefinition d;
        if (!ParseJSONObject(p, d, error)) return false;
        parsed.push_back(d);
        SkipJSONSpace(p);

        if (*p == ',') {
            if (!array) { SetError(error, "multiple JSON objects require an array"); return false; }
            ++p;
            SkipJSONSpace(p);
            if (*p == ']' || !*p) { SetError(error, "trailing comma or incomplete JSON array"); return false; }
            continue;
        }
        if (array && *p == ']') { ++p; break; }
        if (!array) break;
        SetError(error, "expected ',' or ']' in JSON array");
        return false;
    }

    SkipJSONSpace(p);
    if (*p) { SetError(error, "trailing data after JSON entity definitions"); return false; }
    if (parsed.empty()) { SetError(error, "JSON contains no entity definitions"); return false; }
    return true;
}
}

bool GunmodEntityRegistry::Register(const GunmodEntityDefinition& definition, std::string* error)
{
    std::vector<GunmodEntityDefinition> one;
    one.push_back(definition);
    return CommitDefinitions(one, error);
}

const GunmodEntityDefinition* GunmodEntityRegistry::Find(const char* classname)
{
    if (!classname) return 0;
    for (std::list<GunmodEntityDefinition>::const_iterator it = g_definitions.begin();
         it != g_definitions.end(); ++it)
        if (it->classname == classname) return &*it;
    return 0;
}

const GunmodEntityDefinition* GunmodEntityRegistry::FindById(int id)
{
    for (std::list<GunmodEntityDefinition>::const_iterator it = g_definitions.begin();
         it != g_definitions.end(); ++it)
        if (it->id == id) return &*it;
    return 0;
}

void GunmodEntityRegistry::Clear()
{
    g_definitions.clear();
    g_nextId = 10000;
}

int GunmodEntityRegistry::Count()
{
    return static_cast<int>(g_definitions.size());
}

bool GunmodEntityRegistry::LoadCFG(const char* text, std::string* error)
{
    std::vector<GunmodEntityDefinition> parsed;
    if (!ParseCFGDefinitions(text, parsed, error)) return false;
    return CommitDefinitions(parsed, error);
}

bool GunmodEntityRegistry::LoadJSON(const char* text, std::string* error)
{
    std::vector<GunmodEntityDefinition> parsed;
    if (!ParseJSONDefinitions(text, parsed, error)) return false;
    return CommitDefinitions(parsed, error);
}

void GunmodEntityRegistry::LoadDefaultFiles()
{
    Clear();
    const char* files[] = { "cfg/gunmod/entities.cfg", "cfg/gunmod/entities.json" };
    std::vector<GunmodEntityDefinition> allDefinitions;
    bool loadedAny = false;

    for (int i = 0; i < 2; ++i) {
        int length = 0;
        byte* raw = LOAD_FILE_FOR_ME((char*)files[i], &length);
        if (!raw || length <= 0) {
            if (raw) FREE_FILE(raw);
            continue;
        }

        std::string source((const char*)raw, (size_t)length);
        FREE_FILE(raw);
        std::vector<GunmodEntityDefinition> parsed;
        std::string error;
        const bool ok = (i == 0)
            ? ParseCFGDefinitions(source.c_str(), parsed, &error)
            : ParseJSONDefinitions(source.c_str(), parsed, &error);
        if (!ok) {
            ALERT(at_console, "Gunmod entity definitions: %s: %s\n", files[i], error.c_str());
            return;
        }
        allDefinitions.insert(allDefinitions.end(), parsed.begin(), parsed.end());
        loadedAny = true;
    }

    std::string error;
    if (loadedAny && !CommitDefinitions(allDefinitions, &error)) {
        ALERT(at_console, "Gunmod entity definitions rejected: %s\n", error.c_str());
        Clear();
        return;
    }

    ALERT(at_console, "Gunmod entity registry: %d definitions loaded%s\n",
          Count(), loadedAny ? "" : " (no definition files found)");
}

/*
 * Called by Featureful's existing Server_GetPhysicsInterface export before
 * map entity parsing begins. Kept as a narrow bridge so the upstream adapter
 * does not need to include Gunmod registry implementation details.
 */
extern "C" void GunmodEntityRegistry_LoadDefaultFiles(void)
{
    GunmodEntityRegistry::LoadDefaultFiles();
}

/*
 * Featureful GiveNamedItem policy bridge. Native classnames are not in this
 * registry and remain unaffected; only supported dynamic items and weapon
 * aliases are inventory grants. Props, generic entities and NPCs are rejected.
 */
extern "C" int GunmodEntityRegistry_AllowGive(const char* classname)
{
    if (!classname || !classname[0])
        return 1;
    const GunmodEntityDefinition* definition = GunmodEntityRegistry::Find(classname);
    if (!definition)
        return 1;
    if (definition->type == "weapon")
        return IsSupportedDynamicWeapon(*definition);
    if (definition->type != "item" || definition->model.empty())
        return 0;
    if (definition->itemEffect == "health")
        return definition->hasPickupHealth && definition->pickupHealth > 0.0f;
    if (definition->itemEffect == "armor")
        return definition->hasPickupArmor && definition->pickupArmor > 0.0f;
    if (definition->itemEffect == "ammo")
        return !definition->ammoType.empty() && definition->hasPickupAmmoAmount &&
               definition->pickupAmmoAmount > 0;
    return 0;
}
