#include "extdll.h"
#include "gunmod_entity_registry.h"

#include <cstdlib>
#include <cctype>
#include <cstdio>

namespace
{
std::vector<GunmodEntityDefinition> g_definitions;
int g_nextId = 10000;

void SetError(std::string* error, const char* message)
{
    if (error) *error = message ? message : "unknown parse error";
}

bool IsClassnameChar(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-';
}

class CFGReader
{
public:
    explicit CFGReader(const char* text) : m_text(text ? text : ""), m_pos(0) {}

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
                if (m_text[m_pos] == '\\' && m_text[m_pos + 1]) ++m_pos;
                out.push_back(m_text[m_pos++]);
            }
            if (m_text[m_pos] == '"') ++m_pos;
            return true;
        }
        while (m_text[m_pos] && !std::isspace(static_cast<unsigned char>(m_text[m_pos])) &&
               m_text[m_pos] != '{' && m_text[m_pos] != '}' && m_text[m_pos] != '=') {
            out.push_back(m_text[m_pos++]);
        }
        return !out.empty();
    }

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
};

bool AssignField(GunmodEntityDefinition& d, const std::string& key, const std::string& value)
{
    if (key == "classname") d.classname = value;
    else if (key == "type") d.type = value;
    else if (key == "base") d.base = value;
    else if (key == "model" || key == "model_world") d.model = value;
    else if (key == "script") d.script = value;
    else if (key == "id") d.id = std::atoi(value.c_str());
    else if (key == "health") { d.health = static_cast<float>(std::atof(value.c_str())); d.hasHealth = true; }
    else return false;
    return true;
}

bool ValidDefinition(const GunmodEntityDefinition& d, std::string* error)
{
    if (d.classname.empty()) { SetError(error, "entity classname is required"); return false; }
    if (d.classname.size() > 63) { SetError(error, "classname exceeds 63 characters"); return false; }
    for (size_t i = 0; i < d.classname.size(); ++i) {
        if (!IsClassnameChar(d.classname[i])) { SetError(error, "classname contains unsupported characters"); return false; }
    }
    if (d.type.empty()) { SetError(error, "entity type is required"); return false; }
    if (d.id < 0) { SetError(error, "entity id cannot be negative"); return false; }
    if (d.hasHealth && d.health < 0.0f) { SetError(error, "entity health cannot be negative"); return false; }
    return true;
}

bool ParseJSONString(const char*& p, std::string& out)
{
    if (*p != '"') return false;
    ++p;
    out.clear();
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            ++p;
            switch (*p) {
            case 'n': out.push_back('\n'); break;
            case 't': out.push_back('\t'); break;
            default: out.push_back(*p); break;
            }
            ++p;
        } else out.push_back(*p++);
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
    SkipJSONSpace(p);
    if (*p++ != '{') { SetError(error, "expected JSON object"); return false; }
    for (;;) {
        SkipJSONSpace(p);
        if (*p == '}') { ++p; return true; }
        std::string key, value;
        if (!ParseJSONString(p, key)) { SetError(error, "expected JSON property name"); return false; }
        SkipJSONSpace(p);
        if (*p++ != ':') { SetError(error, "expected ':' after JSON property"); return false; }
        SkipJSONSpace(p);
        if (*p == '"') {
            if (!ParseJSONString(p, value)) { SetError(error, "invalid JSON string"); return false; }
        } else {
            const char* begin = p;
            while (*p && *p != ',' && *p != '}' && !std::isspace(static_cast<unsigned char>(*p))) ++p;
            value.assign(begin, p - begin);
        }
        if (!AssignField(d, key, value)) {
            // Unknown fields are rejected to prevent silently ignored gameplay settings.
            SetError(error, "unsupported JSON entity property");
            return false;
        }
        SkipJSONSpace(p);
        if (*p == ',') { ++p; continue; }
        if (*p == '}') { ++p; return true; }
        SetError(error, "expected ',' or '}' in JSON object");
        return false;
    }
}
}

bool GunmodEntityRegistry::Register(const GunmodEntityDefinition& input, std::string* error)
{
    GunmodEntityDefinition d = input;
    if (!ValidDefinition(d, error)) return false;
    if (Find(d.classname.c_str())) { SetError(error, "duplicate entity classname"); return false; }
    if (d.id == 0) d.id = g_nextId++;
    else {
        if (FindById(d.id)) { SetError(error, "duplicate entity id"); return false; }
        if (d.id >= g_nextId) g_nextId = d.id + 1;
    }
    g_definitions.push_back(d);
    return true;
}

const GunmodEntityDefinition* GunmodEntityRegistry::Find(const char* classname)
{
    if (!classname) return 0;
    for (size_t i = 0; i < g_definitions.size(); ++i)
        if (g_definitions[i].classname == classname) return &g_definitions[i];
    return 0;
}

const GunmodEntityDefinition* GunmodEntityRegistry::FindById(int id)
{
    for (size_t i = 0; i < g_definitions.size(); ++i)
        if (g_definitions[i].id == id) return &g_definitions[i];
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
    CFGReader reader(text);
    std::string token;
    int loaded = 0;
    while (reader.ReadToken(token)) {
        if (token != "entity") { SetError(error, "expected 'entity' declaration"); return false; }
        GunmodEntityDefinition d;
        if (!reader.ReadToken(d.classname)) { SetError(error, "missing entity classname"); return false; }
        if (!reader.ReadToken(token) || token != "{") { SetError(error, "expected '{' after classname"); return false; }
        while (reader.ReadToken(token) && token != "}") {
            const std::string key = token;
            std::string value;
            if (!reader.ReadToken(value)) { SetError(error, "missing value in entity block"); return false; }
            if (value == "=") {
                if (!reader.ReadToken(value)) { SetError(error, "missing value after '='"); return false; }
            }
            if (!AssignField(d, key, value)) { SetError(error, "unsupported CFG entity property"); return false; }
        }
        if (token != "}") { SetError(error, "unterminated entity block"); return false; }
        if (!Register(d, error)) return false;
        ++loaded;
    }
    if (!loaded) { SetError(error, "CFG file contains no entity definitions"); return false; }
    return true;
}

bool GunmodEntityRegistry::LoadJSON(const char* text, std::string* error)
{
    if (!text) { SetError(error, "JSON input is null"); return false; }
    const char* p = text;
    SkipJSONSpace(p);
    int loaded = 0;
    const bool array = (*p == '[');
    if (array) ++p;
    for (;;) {
        SkipJSONSpace(p);
        if (array && *p == ']') { ++p; break; }
        GunmodEntityDefinition d;
        if (!ParseJSONObject(p, d, error) || !Register(d, error)) return false;
        ++loaded;
        SkipJSONSpace(p);
        if (*p == ',') { ++p; continue; }
        if (array && *p == ']') { ++p; break; }
        if (!array) break;
        SetError(error, "expected ',' or ']' in JSON array");
        return false;
    }
    SkipJSONSpace(p);
    if (*p) { SetError(error, "trailing data after JSON entity definitions"); return false; }
    if (!loaded) { SetError(error, "JSON contains no entity definitions"); return false; }
    return true;
}

void GunmodEntityRegistry::LoadDefaultFiles()
{
    Clear();
    const char* files[] = { "cfg/gunmod/entities.cfg", "cfg/gunmod/entities.json" };
    bool loadedAny = false;
    for (int i = 0; i < 2; ++i) {
        int length = 0;
        byte* raw = LOAD_FILE_FOR_ME((char*)files[i], &length);
        if (!raw || length <= 0) {
            if (raw) FREE_FILE(raw);
            continue;
        }
        std::string text((const char*)raw, (size_t)length);
        FREE_FILE(raw);
        text.push_back('\0');
        std::string error;
        const bool ok = (i == 0)
            ? LoadCFG(text.c_str(), &error)
            : LoadJSON(text.c_str(), &error);
        if (!ok) {
            ALERT(at_console, "Gunmod entity definitions: %s: %s\\n", files[i], error.c_str());
            Clear();
            return;
        }
        loadedAny = true;
    }
    ALERT(at_console, "Gunmod entity registry: %d definitions loaded%s\\n",
          Count(), loadedAny ? "" : " (no definition files found)");
}
