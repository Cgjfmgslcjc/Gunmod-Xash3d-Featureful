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
    std::string itemEffect;
    std::string ammoType;
    std::string weaponBase;
    std::string moveType;
    std::string solidType;
    int id;
    float health;
    bool hasHealth;
    float pickupHealth;
    bool hasPickupHealth;
    float pickupArmor;
    bool hasPickupArmor;
    float gravity;
    bool hasGravity;
    float friction;
    bool hasFriction;
    int pickupAmmoAmount;
    bool hasPickupAmmoAmount;
    float mins[3];
    float maxs[3];
    bool hasMins;
    bool hasMaxs;

    GunmodEntityDefinition()
        : id(0), health(0.0f), hasHealth(false),
          pickupHealth(0.0f), hasPickupHealth(false),
          pickupArmor(0.0f), hasPickupArmor(false),
          gravity(1.0f), hasGravity(false), friction(1.0f), hasFriction(false),
          pickupAmmoAmount(0), hasPickupAmmoAmount(false),
          hasMins(false), hasMaxs(false)
    {
        mins[0] = mins[1] = mins[2] = 0.0f;
        maxs[0] = maxs[1] = maxs[2] = 0.0f;
    }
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
