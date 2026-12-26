#pragma once

#include <string>
#include <vector>

struct GunmodEntityDefinition
{
    std::string classname;
    std::string type;
    std::string base;
    std::string model;
    std::string script;
    int id;
    float health;
    bool hasHealth;

    GunmodEntityDefinition()
        : id(0), health(0.0f), hasHealth(false) {}
};

class GunmodEntityRegistry
{
public:
    static bool Register(const GunmodEntityDefinition& definition, std::string* error = 0);
    static const GunmodEntityDefinition* Find(const char* classname);
    static const GunmodEntityDefinition* FindById(int id);
    static void Clear();
    static int Count();

    // Parsers accept UTF-8 text already read by the server DLL.
    // CFG format: entity <classname> { key value ... }
    static bool LoadCFG(const char* text, std::string* error = 0);
    // JSON format: one object or an array of flat entity objects. Parsing is transactional.
    static bool LoadJSON(const char* text, std::string* error = 0);
    static void LoadDefaultFiles();
};
