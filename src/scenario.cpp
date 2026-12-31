#include "game_app.h"
#include "building.h"
#include "campaign.h"
#include "item.h"
#include "map_stuff.h"
#ifndef A2EDITOR
#include "director.h"
#endif

#include <cstring>

static CampaignRuntime g_fallbackCampaignRuntime;

CampaignRuntime& ActiveCampaign() {
#ifndef A2EDITOR
    if (g_Director != nullptr) {
        return g_Director->campaign;
    }
#endif
    return g_fallbackCampaignRuntime;
}

#define g_scenarioState           (ActiveCampaign().state)
#define g_currentScenarioLocation (ActiveCampaign().current_location)
#define g_allLocations            (ActiveCampaign().all_locations)
#define g_availableLocations      (ActiveCampaign().available_locations)
#define g_ShopsAssortment         (ActiveCampaign().shops_assortment)

ScenarioLocation g_scenarioLocationTown1_1(2, 1, 215, 234, 0, 0); //10035f60
ScenarioLocation g_scenarioLocationTown1_2(2, 2, 370, 305, 0, 0); //10035f78
ScenarioLocation g_scenarioLocationTown3(2, 3, 194, 225, 0, 0); //10037568
ScenarioLocation g_scenarioLocationTown10(1, 10, 380, 364, 0, 0); //10037580
ScenarioLocation g_scenarioLocationTown20(1, 20, 210, 260, 0, 0); //10037598
ScenarioLocation g_scenarioLocationTown30(1, 30, 511, 301, 0, 0); //100375b0
ScenarioLocation g_scenarioLocationMission73(1, 73, 343, 347, 0, 0); //10037048
ScenarioLocation g_scenarioLocationMission74(1, 74, 595, 313, 0, 0); //10037060
ScenarioLocation g_scenarioLocationMission80(1, 80, 554, 299, 0, 0); //10037078
ScenarioLocation g_scenarioLocationMission71(1, 71, 337, 306, 0, 0); //10037090
ScenarioLocation g_scenarioLocationMission72(1, 72, 530, 255, 0, 0); //100370a8
ScenarioLocation g_scenarioLocationMission83(1, 83, 521, 372, 0, 0); //100370c0
ScenarioLocation g_scenarioLocationMission77(1, 77, 406, 117, 0, 0); //100370d8
ScenarioLocation g_scenarioLocationMission84(1, 84, 552, 377, 0, 0); //100370f0
ScenarioLocation g_scenarioLocationMission90(1, 90, 283, 244, 0, 0); //10037108
ScenarioLocation g_scenarioLocationMission81(1, 81, 510, 182, 0, 0); //10037120
ScenarioLocation g_scenarioLocationMission75(1, 75, 356, 359, 0, 0); //10037138
ScenarioLocation g_scenarioLocationMission82(1, 82, 424, 186, 0, 0); //10037150
ScenarioLocation g_scenarioLocationMission76(1, 76, 111, 227, 0, 0); //10037168
ScenarioLocation g_scenarioLocationMission93(1, 93, 306, 148, 0, 0); //10037180
ScenarioLocation g_scenarioLocationMission87(1, 87, 509, 161, 0, 0); //10037198
ScenarioLocation g_scenarioLocationMission94(1, 94, 306, 148, 0, 0); //100371b0
ScenarioLocation g_scenarioLocationMission91(1, 91, 477, 269, 0, 0); //100371c8
ScenarioLocation g_scenarioLocationMission85(1, 85, 393, 360, 0, 0); //100371e0
ScenarioLocation g_scenarioLocationMission92(1, 92, 93, 269, 0, 0); //100371f8
ScenarioLocation g_scenarioLocationMission86(1, 86, 67, 213, 0, 0); //10037210
ScenarioLocation g_scenarioLocationMission95(1, 95, 306, 148, 0, 0); //10037228
ScenarioLocation g_scenarioLocationMission96(1, 96, 306, 148, 0, 0); //10037240
ScenarioLocation g_scenarioLocationMission10(1, 10, 302, 158, 0, 0); //10037258
ScenarioLocation g_scenarioLocationMission20(1, 20, 380, 364, 0, 0); //10037270
ScenarioLocation g_scenarioLocationMission30(1, 30, 331, 395, 0, 0); //10037288
ScenarioLocation g_scenarioLocationMission21(1, 21, 423, 367, 0, 0); //100372a0
ScenarioLocation g_scenarioLocationMission40(1, 40, 339, 226, 0, 0); //100372b8
ScenarioLocation g_scenarioLocationMission31(1, 31, 443, 225, 0, 0); //100372d0
ScenarioLocation g_scenarioLocationMission32(1, 32, 457, 202, 0, 0); //100372e8
ScenarioLocation g_scenarioLocationMission43(1, 43, 454, 358, 0, 0); //10037300
ScenarioLocation g_scenarioLocationMission50(1, 50, 210, 260, 0, 0); //10037318
ScenarioLocation g_scenarioLocationMission41(1, 41, 403, 228, 0, 0); //10037330
ScenarioLocation g_scenarioLocationMission42(1, 42, 531, 207, 0, 0); //10037348
ScenarioLocation g_scenarioLocationMission53(1, 53, 292, 191, 0, 0); //10037360
ScenarioLocation g_scenarioLocationMission60(1, 60, 511, 301, 0, 0); //10037378
ScenarioLocation g_scenarioLocationMission51(1, 51, 450, 240, 0, 0); //10037390
ScenarioLocation g_scenarioLocationMission52(1, 52, 132, 303, 0, 0); //100373a8
ScenarioLocation g_scenarioLocationMission63(1, 63, 385, 221, 0, 0); //100373c0
ScenarioLocation g_scenarioLocationMission70(1, 70, 86, 193, 0, 0); //100373d8
ScenarioLocation g_scenarioLocationMission61(1, 61, 475, 312, 0, 0); //100373f0
ScenarioLocation g_scenarioLocationMission62(1, 62, 253, 169, 0, 0); //10037408
ScenarioLocation g_scenarioLocationMission100(1, 100, 388, 140, 0, 0); //10035fe0
ScenarioLocation g_scenarioLocationMission101(1, 101, 273, 300, 0, 0); //10035fc8
ScenarioLocation g_scenarioLocationMission102(1, 102, 351, 190, 0, 0); //10036010
ScenarioLocation g_scenarioLocationMission103(1, 103, 575, 362, 0, 0); //10035ff8
ScenarioLocation g_scenarioLocationMission110(1, 110, 448, 140, 0, 0); //10035fb0



// scenario.dll: 10001a0f
void InitAllScenatioLocations() {
    g_allLocations.clear();
    g_allLocations.push_back(&g_scenarioLocationTown1_1);
    g_allLocations.push_back(&g_scenarioLocationTown1_2);
    g_allLocations.push_back(&g_scenarioLocationTown3);
    g_allLocations.push_back(&g_scenarioLocationMission10);
    g_allLocations.push_back(&g_scenarioLocationMission20);
    g_allLocations.push_back(&g_scenarioLocationMission21);
    g_allLocations.push_back(&g_scenarioLocationMission30);
    g_allLocations.push_back(&g_scenarioLocationMission31);
    g_allLocations.push_back(&g_scenarioLocationMission32);
    g_allLocations.push_back(&g_scenarioLocationMission40);
    g_allLocations.push_back(&g_scenarioLocationMission41);
    g_allLocations.push_back(&g_scenarioLocationMission42);
    g_allLocations.push_back(&g_scenarioLocationMission43);
    g_allLocations.push_back(&g_scenarioLocationMission50);
    g_allLocations.push_back(&g_scenarioLocationMission51);
    g_allLocations.push_back(&g_scenarioLocationMission52);
    g_allLocations.push_back(&g_scenarioLocationMission53);
    g_allLocations.push_back(&g_scenarioLocationMission60);
    g_allLocations.push_back(&g_scenarioLocationMission61);
    g_allLocations.push_back(&g_scenarioLocationMission62);
    g_allLocations.push_back(&g_scenarioLocationMission63);
    g_allLocations.push_back(&g_scenarioLocationMission70);
    g_allLocations.push_back(&g_scenarioLocationMission71);
    g_allLocations.push_back(&g_scenarioLocationMission72);
    g_allLocations.push_back(&g_scenarioLocationMission73);
    g_allLocations.push_back(&g_scenarioLocationMission74);
    g_allLocations.push_back(&g_scenarioLocationMission75);
    g_allLocations.push_back(&g_scenarioLocationMission76);
    g_allLocations.push_back(&g_scenarioLocationMission77);
    g_allLocations.push_back(&g_scenarioLocationMission80);
    g_allLocations.push_back(&g_scenarioLocationMission81);
    g_allLocations.push_back(&g_scenarioLocationMission82);
    g_allLocations.push_back(&g_scenarioLocationMission83);
    g_allLocations.push_back(&g_scenarioLocationMission84);
    g_allLocations.push_back(&g_scenarioLocationMission85);
    g_allLocations.push_back(&g_scenarioLocationMission86);
    g_allLocations.push_back(&g_scenarioLocationMission87);
    g_allLocations.push_back(&g_scenarioLocationMission90);
    g_allLocations.push_back(&g_scenarioLocationMission91);
    g_allLocations.push_back(&g_scenarioLocationMission92);
    g_allLocations.push_back(&g_scenarioLocationMission93);
    g_allLocations.push_back(&g_scenarioLocationMission94);
    g_allLocations.push_back(&g_scenarioLocationMission95);
    g_allLocations.push_back(&g_scenarioLocationMission96);
    g_allLocations.push_back(&g_scenarioLocationMission100);
    g_allLocations.push_back(&g_scenarioLocationMission101);
    g_allLocations.push_back(&g_scenarioLocationMission102);
    g_allLocations.push_back(&g_scenarioLocationMission103);
    g_allLocations.push_back(&g_scenarioLocationMission110);
}

void ScenarioEnterInnForTown(int32_t town_id, int32_t* ids, int32_t* ids_num) {
    *ids_num = 0;

    switch (g_scenarioState.scenarioChapter) {
    case 10:
        if (town_id == 1) {
            ids[*ids_num] = 0x900cf;
            *ids_num += 1;
            ids[*ids_num] = 0x8083c;
            *ids_num += 1;
            ids[*ids_num] = 0x300a0205;
            *ids_num += 1;
        }
        break;

    case 30:
        if (town_id == 2) {
            ids[*ids_num] = 0x301e0016;
            *ids_num += 1;

            if (g_scenarioState.completedLocationFlags[31] == 0) {
                ids[*ids_num] = 0x301f083c;
                *ids_num += 1;
            }

            ids[*ids_num] = 0x27083e;
            *ids_num += 1;
        }
        break;

    case 40:
        if (town_id == 2) {
            ids[*ids_num] = 0x30280016;
            *ids_num += 1;

            ids[*ids_num] = 0x30083c;
            *ids_num += 1;

            if (g_scenarioState.completedLocationFlags[41] == 0) {
                ids[*ids_num] = 0x302907df;
                *ids_num += 1;
            }

            if (g_scenarioState.completedLocationFlags[42] == 0) {
                ids[*ids_num] = 0x302a083f;
                *ids_num += 1;
            }

            if (g_scenarioState.completedLocationFlags[43] == 0) {
                ids[*ids_num] = 0x302b07d4;
                *ids_num += 1;
            }
        }
        break;

    case 50:
        if (town_id == 2) {
            ids[*ids_num] = 0x310017;
            *ids_num += 1;

            if (g_scenarioState.locationEntryStates[1] != 0 && g_scenarioState.completedLocationFlags[51] == 0) {
                ids[*ids_num] = 0x30330002;
                *ids_num += 1;
            }

            if (g_scenarioState.completedLocationFlags[53] == 0) {
                ids[*ids_num] = 0x303507e3;
                *ids_num += 1;
            }
        }
        break;

    case 60:
    case 70:
    case 80:
        if (town_id == 3 &&
            g_scenarioState.innSceneUnlockedLowConfidence != 0 &&
            g_scenarioState.completedLocationFlags[70] == 0) {
            ids[*ids_num] = 0x304602a8;
            *ids_num += 1;

            if (g_scenarioState.completedLocationFlags[71] == 0) {
                ids[*ids_num] = 0x304702a9;
                *ids_num += 1;
            }
        }

        if (town_id == 3 &&
            g_scenarioState.scenarioChapter == 80 &&
            g_scenarioState.completedLocationFlags[83] == 0 &&
            g_scenarioState.locationEntryStates[4] != 0) {
            ids[*ids_num] = 0x305302a5;
            *ids_num += 1;
        }

        if (town_id == 2 && g_scenarioState.scenarioChapter == 60) {
            if (g_scenarioState.completedLocationFlags[61] == 0) {
                ids[*ids_num] = 0x303d07d6;
                *ids_num += 1;
            }

            if (g_scenarioState.completedLocationFlags[63] == 0) {
                ids[*ids_num] = 0x303f083d;
                *ids_num += 1;
            }
        }

        if (town_id == 2 && g_scenarioState.scenarioChapter == 70) {
            if (g_scenarioState.completedLocationFlags[73] == 0) {
                ids[*ids_num] = 0x304907d4;
                *ids_num += 1;
            }

            if (g_scenarioState.completedLocationFlags[72] == 0) {
                ids[*ids_num] = 0x3048083c;
                *ids_num += 1;
            }
        }

        if (g_scenarioState.scenarioChapter == 80 && town_id == 2) {
            if (g_scenarioState.isMage == 0) {
                if (g_scenarioState.completedLocationFlags[82] == 0) {
                    ids[*ids_num] = 0x305207d9;
                    *ids_num += 1;
                }
            } else if (g_scenarioState.completedLocationFlags[81] == 0) {
                ids[*ids_num] = 0x305107da;
                *ids_num += 1;
            }
        }
        break;

    case 90:
        if (town_id == 2) {
            ids[*ids_num] = 0x305a07d4;
            *ids_num += 1;
        } else if (town_id == 3) {
            if (g_scenarioState.completedLocationFlags[91] == 0) {
                ids[*ids_num] = 0x305b02a9;
                *ids_num += 1;
            }

            if (g_scenarioState.completedLocationFlags[92] == 0) {
                ids[*ids_num] = 0x305c07d3;
                *ids_num += 1;
            }
        }
        break;

    case 100:
        if (town_id == 2) {
            ids[*ids_num] = 0x306407d6;
            *ids_num += 1;

            if (g_scenarioState.completedLocationFlags[102] == 0) {
                ids[*ids_num] = 0x3066083d;
                *ids_num += 1;
            }

            if (g_scenarioState.completedLocationFlags[91] != 0 && g_scenarioState.completedLocationFlags[103] == 0) {
                ids[*ids_num] = 0x306707d5;
                *ids_num += 1;
            }
        } else if ((town_id == 3) && (g_scenarioState.completedLocationFlags[0x65] == 0)) {
            ids[*ids_num] = 0x306502a9;
            *ids_num += 1;
        }
        break;

    case 110:
        if (town_id == 2) {
            ids[*ids_num] = 0x306e07d6;
            *ids_num += 1;
        }
        break;
    }

    if (g_scenarioState.scenarioChapter > 60 && g_scenarioState.laterSceneStateLowConfidence == 1 && town_id == 3) {
        ids[*ids_num] = 0x4f0005;
        *ids_num += 1;
    }

    if (g_scenarioState.scenarioChapter > 60 && g_scenarioState.specialDialogStateLowConfidence == 1 && town_id == 3) {
        ids[*ids_num] = 0x4e02a3;
        *ids_num += 1;
    }

    if (town_id == 2) {
        if (g_scenarioState.completedLocationFlags[63] != 0 &&
            g_scenarioState.completedLocationFlags[74] == 0 &&
            g_scenarioState.completedLocationFlags[75] == 0 &&
            g_scenarioState.completedLocationFlags[76] == 0 &&
            g_scenarioState.completedLocationFlags[77] == 0) {
            if (g_scenarioState.isMage == 0) {
                if (g_scenarioState.isFemale == 0) {
                    ids[*ids_num] = 0x304a07e6;
                    *ids_num += 1;
                } else {
                    ids[*ids_num] = 0x304b07e6;
                    *ids_num += 1;
                }
            } else if (g_scenarioState.isFemale == 0) {
                ids[*ids_num] = 0x304d07e6;
                *ids_num += 1;
            } else {
                ids[*ids_num] = 0x304c07e6;
                *ids_num += 1;
            }
        }

        if ((g_scenarioState.completedLocationFlags[74] != 0 || g_scenarioState.completedLocationFlags[75] != 0 ||
            g_scenarioState.completedLocationFlags[76] != 0 || g_scenarioState.completedLocationFlags[77] != 0) &&
            g_scenarioState.completedLocationFlags[84] == 0 &&
            g_scenarioState.completedLocationFlags[85] == 0 &&
            g_scenarioState.completedLocationFlags[86] == 0 &&
            g_scenarioState.completedLocationFlags[87] == 0) {
            if (g_scenarioState.isMage == 0) {
                if (g_scenarioState.isFemale == 0) {
                    ids[*ids_num] = 0x305407e6;
                    *ids_num += 1;
                } else {
                    ids[*ids_num] = 0x305507e6;
                    *ids_num += 1;
                }
            } else if (g_scenarioState.isFemale == 0) {
                ids[*ids_num] = 0x305707e6;
                *ids_num += 1;
            } else {
                ids[*ids_num] = 0x305607e6;
                *ids_num += 1;
            }
        }

        if ((g_scenarioState.completedLocationFlags[84] != 0 || g_scenarioState.completedLocationFlags[85] != 0 ||
            g_scenarioState.completedLocationFlags[86] != 0 || g_scenarioState.completedLocationFlags[87] != 0) &&
            g_scenarioState.completedLocationFlags[94] == 0 &&
            g_scenarioState.completedLocationFlags[95] == 0 &&
            g_scenarioState.completedLocationFlags[96] == 0 &&
            g_scenarioState.completedLocationFlags[93] == 0) {
            if (g_scenarioState.isMage == 0) {
                if (g_scenarioState.isFemale == 0) {
                    ids[*ids_num] = 0x305d07e6;
                    *ids_num += 1;
                } else {
                    ids[*ids_num] = 0x305e07e6;
                    *ids_num += 1;
                }
            } else if (g_scenarioState.isFemale == 0) {
                ids[*ids_num] = 0x306007e6;
                *ids_num += 1;
            } else {
                ids[*ids_num] = 0x305f07e6;
                *ids_num += 1;
            }
        }
    }

    if (town_id == 2 &&
        g_scenarioState.scenarioChapter > 59 &&
        g_scenarioState.completedLocationFlags[62] == 0 &&
        g_scenarioState.completedLocationFlags[53] != 0) {
        ids[*ids_num] = 0x303e0016;
        *ids_num += 1;
    }

    for (int i = 0; i < 20; i++) {
        if (g_scenarioState.locationEntryLocationIds[i] == town_id) {
            if (g_scenarioState.locationEntryStates[i] == 1) {
                ids[*ids_num] = (i + 1) | 0x10000000 | ((g_scenarioState.locationEntrySelectionFlags[i] > 0) << 31);
                *ids_num += 1;
            } else if (g_scenarioState.locationEntryStates[i] == 2) {
                ids[*ids_num] = (i + 1) | 0x20000000 | ((g_scenarioState.locationEntrySelectionFlags[i] > 0) << 31);
                *ids_num += 1;
            }
        }
    }
}

// scenario.dll: 1000286b
void __stdcall ScenarioEnterInn(int32_t *ids, int32_t* ids_num) {
    int32_t town_id = (g_currentScenarioLocation != nullptr) ? g_currentScenarioLocation->GetId() : 1;
    ScenarioEnterInnForTown(town_id, ids, ids_num);
}

// scenario.dll: 10001d22
void __stdcall ScenarioEnterLocation(ScenarioLocation* loc) {
    g_currentScenarioLocation = loc;
    for (int i = 0; i < 16; i++) {
        g_scenarioState.currentLocationTransientFlags[i] = 0;
    }
    ActiveCampaign().scenario_dirty = true;
}

// scenario.dll: 1000285f
int32_t __stdcall ScenarioEnterShop() {
    return 0;
}

// scenario.dll: 100037de
std::list<ScenarioLocation*>* __stdcall ScenarioGetAvailableLocations() {
    return &g_availableLocations;
}

// scenario.dll: 100038d2
std::list<ScenarioLocation*>* __stdcall ScenarioGetAllLocations() {
    return &g_allLocations;
}

// scenario.dll: 100038c8
ScenarioLocation* __stdcall ScenarioGetCurrentLocation() {
    return g_currentScenarioLocation;
}

// scenario.dll: 100037e8
AssortGenParams* __stdcall ScenarioGetShopAssortment() {
    int32_t town_id = (g_currentScenarioLocation != nullptr) ? g_currentScenarioLocation->GetId() : 1;
    if (town_id < 1 || town_id > 3) {
        town_id = 1;
    }
    return g_ShopsAssortment[town_id];
}

AssortGenParams* ScenarioGetShopAssortmentForTown(int32_t town_id) {
    if (town_id < 1 || town_id > 3) {
        return nullptr;
    }
    return g_ShopsAssortment[town_id];
}

ScenarioLocation* ScenarioFindLocation(int32_t kind, int32_t id) {
    if (g_allLocations.empty()) {
        InitAllScenatioLocations();
    }
    for (ScenarioLocation* loc : g_allLocations) {
        if (loc->GetKind() == kind && loc->GetId() == id) {
            return loc;
        }
    }
    return nullptr;
}

int32_t ScenarioTownIdFromBuildingType(uint8_t type_id) {
    switch (type_id) {
    case Building::TYPE_SHOP_PLAGAT_1:
    case Building::TYPE_SHOP_PLAGAT_2:
    case Building::TYPE_INN_PLAGAT_1:
    case Building::TYPE_INN_PLAGAT_2:
    case Building::TYPE_INN_PLAGAT_3:
        return 1;
    case Building::TYPE_SHOP_KAARG_1:
    case Building::TYPE_SHOP_KAARG_2:
    case Building::TYPE_SHOP_KAARG_3:
    case Building::TYPE_INN_KAARG_1:
    case Building::TYPE_INN_KAARG_2:
    case Building::TYPE_INN_KAARG_3:
        return 2;
    case Building::TYPE_SHOP_DRUID_1:
    case Building::TYPE_SHOP_DRUID_2:
    case Building::TYPE_SHOP_DRUID_3:
    case Building::TYPE_INN_DRUID_1:
    case Building::TYPE_INN_DRUID_2:
    case Building::TYPE_INN_DRUID_3:
        return 3;
    default:
        return 0;
    }
}

bool ScenarioIsCampaignHeroUnitId(uint32_t unit_script_id) {
    return unit_script_id >= 10001 && unit_script_id <= 10003;
}

const char* ScenarioGetMissionTitle(int32_t mission_id) {
    switch (mission_id) {
    case 10:  return "Great Mage Skrakan";
    case 20:  return "The Road to Kaarg";
    case 21:  return "The Brigands Camp";
    case 30:  return "Lyrisha Village";
    case 31:  return "Adamantium Mines";
    case 32:  return "After the Sword";
    case 40:  return "The Astrologer";
    case 41:  return "The Besieged Tower";
    case 42:  return "Killer Dragon";
    case 43:  return "Dirty Work";
    case 50:  return "The Ancient Forest";
    case 51:  return "Rebel Battalion";
    case 52:  return "The Hermit";
    case 53:  return "The Traveler";
    case 60:  return "The Desert Star";
    case 61:  return "Village Under Attack";
    case 62:  return "The Outlaws Camp";
    case 63:  return "Talena's Request";
    case 70:  return "The Elf";
    case 71:  return "Ill-Tempered Squirrels";
    case 72:  return "The Disappearing Caravans";
    case 73:  return "A Rebel Stronghold";
    case 74:  return "Minge the Shaman";
    case 75:  return "The Old Warrior";
    case 76:  return "The Dangerous Forest";
    case 77:  return "A Mage's Spirit";
    case 80:  return "The Scarab Wastes";
    case 81:  return "The Battle Mages";
    case 82:  return "The Elite Knights";
    case 83:  return "The Stone Web";
    case 84:  return "Tekel Knows!";
    case 85:  return "The Storyteller";
    case 86:  return "The Swamp Mage";
    case 87:  return "The Dark Library";
    case 90:  return "A Kings Request";
    case 91:  return "The Orcologist";
    case 92:  return "The Ancient Crypt";
    case 93:  return "The Magic Source of Fire";
    case 94:  return "The Magic Source of Earth";
    case 95:  return "The Magic Source of Water";
    case 96:  return "The Magic Source of Air";
    case 100: return "The King's Hunt";
    case 101: return "Forest Madness";
    case 102: return "Mysterious Amulet";
    case 103: return "The Desert Oracle";
    case 110: return "The Last Battle";
    default:  return "Unknown Mission";
    }
}

const char* ScenarioGetTownTitle(int32_t town_id) {
    switch (town_id) {
    case 1:  return "Plagat";
    case 2:  return "Kaarg";
    case 3:  return "The Druids Camp";
    default: return "Town";
    }
}

// scenario.dll: 10001cfd
int32_t __stdcall ScenarioGetVar(int32_t id) {
    return g_scenarioState.vars[id];
}

// scenario.dll: 10003871
int32_t __stdcall ScenarioIsMissionAvailable(int32_t id) {
    for (ScenarioLocation* loc : g_availableLocations) {
        if (loc->GetKind() == 1 && loc->GetId() == id) {
            return 1;
        }
    }
    return 0;
}

// scenario.dll: 10003800
int32_t __stdcall ScenarioIsTownAvailable(int32_t id) {
    for (ScenarioLocation* loc : g_availableLocations) {
        if (loc->GetKind() == 2) {
            if (id == 0 || loc->GetId() == id) {
                return 1;
            }
        }
    }
    return 0;
}


// scenario.dll: 100032bb
void __stdcall ScenarioLeaveInn() {
}


// scenario.dll: 1000199f
void ScenarioMakeTownAvailable(int32_t id) {
    for (auto pos = g_allLocations.begin(); pos != g_allLocations.end();) {
        ScenarioLocation* loc = *pos++;
        if (loc->GetKind() == 2 && loc->GetId() == id) {
            auto p = ListFind(g_availableLocations, loc);
            if (p == g_availableLocations.end()) {
                g_availableLocations.push_back(loc);
            }
        }
    }
}

// scenario.dll: 1000192f
void ScenarioMakeMissionAvailable(int32_t id) {
    for (auto pos = g_allLocations.begin(); pos != g_allLocations.end();) {
        ScenarioLocation* loc = *pos++;
        if (loc->GetKind() == 1 && loc->GetId() == id) {
            auto p = ListFind(g_availableLocations, loc);
            if (p == g_availableLocations.end()) {
                g_availableLocations.push_back(loc);
            }
        }
    }
}


// split from scenario.dll: 10002806
int32_t ScenarioOnCompleted(int32_t* loc, int32_t id) {
    g_scenarioState.locationTransitionStateLowConfidence = 0;

    if (g_scenarioState.rebuildAvailableLocationsPending != 0) {
        g_scenarioState.rebuildAvailableLocationsPending = 0;
        g_availableLocations.clear();
        g_availableLocations.push_back(&g_scenarioLocationTown1_2);
        g_availableLocations.push_back(&g_scenarioLocationTown3);
        g_availableLocations.push_back(&g_scenarioLocationMission21);
        g_availableLocations.push_back(&g_scenarioLocationMission30);
        g_availableLocations.push_back(&g_scenarioLocationMission31);
        g_availableLocations.push_back(&g_scenarioLocationMission32);
        g_availableLocations.push_back(&g_scenarioLocationMission40);
        g_availableLocations.push_back(&g_scenarioLocationMission41);
        g_availableLocations.push_back(&g_scenarioLocationMission42);
        g_availableLocations.push_back(&g_scenarioLocationMission43);
        g_availableLocations.push_back(&g_scenarioLocationMission50);
        g_availableLocations.push_back(&g_scenarioLocationMission51);
        g_availableLocations.push_back(&g_scenarioLocationMission52);
        g_availableLocations.push_back(&g_scenarioLocationMission53);
        g_availableLocations.push_back(&g_scenarioLocationMission60);
        g_availableLocations.push_back(&g_scenarioLocationMission61);
        g_availableLocations.push_back(&g_scenarioLocationMission62);
        g_availableLocations.push_back(&g_scenarioLocationMission63);
        g_availableLocations.push_back(&g_scenarioLocationMission70);
        g_availableLocations.push_back(&g_scenarioLocationMission71);
        g_availableLocations.push_back(&g_scenarioLocationMission72);
        g_availableLocations.push_back(&g_scenarioLocationMission73);
        g_availableLocations.push_back(&g_scenarioLocationMission74);
        g_availableLocations.push_back(&g_scenarioLocationMission75);
        g_availableLocations.push_back(&g_scenarioLocationMission76);
        g_availableLocations.push_back(&g_scenarioLocationMission77);
        g_availableLocations.push_back(&g_scenarioLocationMission80);
        g_availableLocations.push_back(&g_scenarioLocationMission81);
        g_availableLocations.push_back(&g_scenarioLocationMission82);
        g_availableLocations.push_back(&g_scenarioLocationMission83);
        g_availableLocations.push_back(&g_scenarioLocationMission84);
        g_availableLocations.push_back(&g_scenarioLocationMission85);
        g_availableLocations.push_back(&g_scenarioLocationMission86);
        g_availableLocations.push_back(&g_scenarioLocationMission87);
        g_availableLocations.push_back(&g_scenarioLocationMission90);
        g_availableLocations.push_back(&g_scenarioLocationMission91);
        g_availableLocations.push_back(&g_scenarioLocationMission92);

        if (g_scenarioState.isMage == 0) {
            if (g_scenarioState.isFemale == 0) {
                g_availableLocations.push_back(&g_scenarioLocationMission93);
            } else {
                g_availableLocations.push_back(&g_scenarioLocationMission94);
            }
        } else if (g_scenarioState.isFemale == 0) {
            g_availableLocations.push_back(&g_scenarioLocationMission96);
        } else {
            g_availableLocations.push_back(&g_scenarioLocationMission95);
        }

        g_availableLocations.push_back(&g_scenarioLocationMission100);
        g_availableLocations.push_back(&g_scenarioLocationMission101);
        g_availableLocations.push_back(&g_scenarioLocationMission102);
        g_availableLocations.push_back(&g_scenarioLocationMission103);
        g_availableLocations.push_back(&g_scenarioLocationMission110);
    }

    for (int i = 0; i < 20; i++) {
        if (g_scenarioState.locationEntryStates[i] != 0) {
            if (g_scenarioState.locationEntrySelectionFlags[i] == 0) {
                g_scenarioState.locationEntryStates[i] = 1;
            } else {
                g_scenarioState.locationEntryStates[i] = 2;
            }
        }

        g_scenarioState.locationEntrySelectionFlags[i] = 0;
    }


    auto pos = ListFind(g_availableLocations, g_currentScenarioLocation);
    if (pos != g_availableLocations.end()) {
        g_availableLocations.erase(pos);
    }

    g_currentScenarioLocation = nullptr;
    g_scenarioState.completedLocationFlags[id] = 1;

    switch (id) {
    case 10:
        ScenarioMakeMissionAvailable(20);
        *loc = 1;
        break;

    case 20:
        ScenarioMakeTownAvailable(2);
        if (g_scenarioState.followupLocationUnlockFlagLowConfidence != 0) {
            ScenarioMakeMissionAvailable(21);
        }
        g_scenarioState.locationEntryStates[0] = 1;
        g_scenarioState.locationEntryLocationIds[0] = 2;
        break;

    case 30:
        g_ShopsAssortment[2][0].flags = 0x1383c22c;
        g_ShopsAssortment[2][1].flags = 0x2bc3c324;
        g_ShopsAssortment[2][3].flags = 0x10438324;
        *loc = 2;
        break;

    case 31:
        ScenarioMakeMissionAvailable(32);
        break;

    case 40:
        ScenarioMakeMissionAvailable(50);
        ScenarioMakeMissionAvailable(60);
        g_scenarioState.locationTransitionStateLowConfidence = 23;
        g_ShopsAssortment[2][0].flags = 0x1387c26c;
        g_ShopsAssortment[2][1].flags = 0x2bc7c324;
        g_ShopsAssortment[2][3].flags = 0x10478264;
        break;

    case 50:
        ScenarioMakeTownAvailable(3);
        if (g_scenarioState.mission31UnlockedLowConfidence != 0) {
            g_availableLocations.push_back(&g_scenarioLocationMission52);
        }

        g_scenarioState.innSceneUnlockedLowConfidence = 1;

        for (int i = 0; i < 4; i++) {
            if (i == 2) {
                g_ShopsAssortment[3][2].min_cost = 0;
            } else {
                g_ShopsAssortment[3][i].min_cost = 499;
            }

            if (i == 0 || i == 3) {
                g_ShopsAssortment[3][i].max_count = 100;
            } else {
                g_ShopsAssortment[3][i].max_count = 20;
            }

            if (i == 0 || i == 3) {
                g_ShopsAssortment[3][i].max_same_count = 2;
            } else {
                g_ShopsAssortment[3][i].max_same_count = 1;
            }
        }

        g_ShopsAssortment[3][0].flags = 0x13c7d318;
        g_ShopsAssortment[3][1].flags = 0x2bc7d318;
        g_ShopsAssortment[3][2].flags = AssortFlags::ALLOW_CONSUMABLES;
        g_ShopsAssortment[3][3].flags = 0x2bc042f0;
        g_scenarioState.locationEntryStates[2] = 1;
        g_scenarioState.locationEntryLocationIds[2] = 3;
        break;

    case 60:
        ScenarioMakeMissionAvailable(80);
        g_scenarioState.locationEntryStates[5] = 1;
        g_scenarioState.locationEntryLocationIds[5] = 2;
        g_scenarioState.laterSceneStateLowConfidence = 1;
        g_ShopsAssortment[2][0].flags = 0x1387c268;
        g_ShopsAssortment[2][1].flags = 0x2bc7c268;
        g_ShopsAssortment[2][3].flags = 0x10478260;
        break;

    case 70:
        g_scenarioState.locationEntryStates[3] = 1;
        g_scenarioState.locationEntryLocationIds[3] = 3;
        if (g_scenarioState.unk == 0 && g_scenarioState.pairedObjectiveBCompletedLowConfidence != 0) {
            *loc = 3;
        }

        g_scenarioState.unk = 1;
        g_scenarioState.specialDialogStateLowConfidence = 1;
        break;

    case 80:
        if (g_scenarioState.pairedObjectiveBCompletedLowConfidence == 0 && g_scenarioState.unk != 0) {
            *loc = 3;
        }

        g_scenarioState.pairedObjectiveBCompletedLowConfidence = 1;
        g_ShopsAssortment[2][0].flags = 0x138752e0;
        g_ShopsAssortment[2][1].flags = 0x2bc752e0;
        g_ShopsAssortment[2][3].flags = 0x104702e0;
        break;

    case 90:
        g_ShopsAssortment[2][0].flags = 0x138772c0;
        g_ShopsAssortment[2][1].flags = 0x2bc772c0;
        g_ShopsAssortment[2][3].flags = 0x104722c0;
        break;

    case 100:
        g_scenarioState.locationEntryStates[6] = 1;
        g_scenarioState.locationEntryLocationIds[6] = 2;
        break;

    case 110:
        if (g_scenarioState.endingVariantFlagLowConfidence == 0) {
            *loc = 4;
        } else {
            *loc = 5;
        }
        break;
    }

    if (id % 10 == 0) {
        g_scenarioState.scenarioChapter += 10;
    }

    switch (g_scenarioState.scenarioChapter) {
    case 30:
        for (int i = 0; i < 4; i++) {
            g_ShopsAssortment[2][i].max_cost = 10000;
        }
        break;

    case 40:
        for (int i = 0; i < 4; i++) {
            g_ShopsAssortment[2][i].max_cost = 22000;
        }
        break;

    case 50:
        for (int i = 0; i < 4; i++) {
            g_ShopsAssortment[3][i].max_cost = 60000;
            g_ShopsAssortment[2][i].max_cost = 60000;
        }
        break;

    case 60:
        for (int i = 0; i < 4; i++) {
            g_ShopsAssortment[3][i].max_cost = 150000;
            g_ShopsAssortment[2][i].max_cost = 150000;
        }
        break;

    case 70:
        for (int i = 0; i < 4; i++) {
            g_ShopsAssortment[3][i].max_cost = 400000;
            g_ShopsAssortment[2][i].max_cost = 400000;
        }
        break;

    case 80:
        for (int i = 0; i < 4; i++) {
            g_ShopsAssortment[3][i].max_cost = 800000;
            g_ShopsAssortment[2][i].max_cost = 800000;
        }
        break;

    case 90:
        for (int i = 0; i < 4; i++) {
            g_ShopsAssortment[3][i].max_cost = 1500000;
            g_ShopsAssortment[2][i].max_cost = 1500000;
            if (i != 2) {
                g_ShopsAssortment[2][i].min_cost = 12000;
            }
        }
        break;

    case 100:
        for (int i = 0; i < 4; i++) {
            g_ShopsAssortment[3][i].max_cost = 5000000;
            g_ShopsAssortment[2][i].max_cost = 5000000;
            if (i != 2) {
                g_ShopsAssortment[2][i].min_cost = 40000;
            }
        }
        break;

    case 110:
        for (int i = 0; i < 4; i++) {
            g_ShopsAssortment[3][i].max_cost = 10000000;
            g_ShopsAssortment[2][i].max_cost = 10000000;
        }
        break;
    }
    ActiveCampaign().scenario_dirty = true;
    return 0;
}


// scenario.dll: 10002806
int32_t __stdcall ScenarioLeaveLocation(int32_t* loc) {
    *loc = -1;

    if (!g_currentScenarioLocation) {
        return 0;
    }

    if (g_currentScenarioLocation->GetKind() == 2) {
        if (g_currentScenarioLocation->GetId() == 1) {
            auto pos = ListFind(g_availableLocations, g_currentScenarioLocation);
            if (pos != g_availableLocations.end()) {
                g_availableLocations.erase(pos);
            }
        }
        g_currentScenarioLocation = nullptr;
        ActiveCampaign().scenario_dirty = true;
        return 0;
    }

    return ScenarioOnCompleted(loc, g_currentScenarioLocation->GetId());
}

// scenario.dll: 10002866
void __stdcall ScenarioLeaveShop() {
}

// scenario.dll: 10003686
void __stdcall ScenarioLoad(BinaryFile* fl) {
    fl->Read(&g_scenarioState, 0x1000);

    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            fl->Read(&g_ShopsAssortment[i][j], 20);
        }
    }

    int32_t num = 0;
    fl->Read(&num, 4);

    g_availableLocations.clear();

    InitAllScenatioLocations();

    for (int i = 0; i < num; i++) {
        ScenarioLocation loc;
        loc.Read(fl);

        if (loc.GetKind() == 1) {
            ScenarioMakeMissionAvailable(loc.GetId());
        } else {
            ScenarioMakeTownAvailable(loc.GetId());
        }
    }

    fl->Read(&num, 4);

    if (num >= 0 && num < IntSize(g_availableLocations)) {
        auto pos = g_availableLocations.begin();
        for (int i = 0; i != num; i++) {
            ++pos;
        }
        g_currentScenarioLocation = *pos;
    } else {
        g_currentScenarioLocation = nullptr;
    }
    ActiveCampaign().scenario_dirty = true;
}

// scenario.dll: 10003585
void __stdcall ScenarioSave(BinaryFile* fl) {
    fl->Write(&g_scenarioState, 0x1000);
    for (int i = 0; i < 4; i += 1) {
        for (int j = 0; j < 4; j += 1) {
            fl->Write(&g_ShopsAssortment[i][j], 20);
        }
    }

    int32_t num = IntSize(g_availableLocations);
    fl->Write(&num, 4);

    int32_t current_idx = -1;
    int32_t i = 0;
    for (auto pos = g_availableLocations.begin(); pos != g_availableLocations.end(); i++) {
        ScenarioLocation* loc = *pos++;
        loc->Write(fl);
        if (g_currentScenarioLocation == loc) {
            current_idx = i;
        }
    }

    fl->Write(&current_idx, 4);
}

bool ScenarioSaveToBuffer(std::vector<uint8_t>& out) {
    out.clear();
    auto append = [&out](const void* ptr, size_t len) {
        const uint8_t* bytes = static_cast<const uint8_t*>(ptr);
        out.insert(out.end(), bytes, bytes + len);
    };

    append(&g_scenarioState, sizeof(ScenarioState));
    for (int32_t i = 0; i < 4; i++) {
        for (int32_t j = 0; j < 4; j++) {
            append(&g_ShopsAssortment[i][j], sizeof(AssortGenParams));
        }
    }

    int32_t count = IntSize(g_availableLocations);
    append(&count, sizeof(int32_t));
    for (ScenarioLocation* loc : g_availableLocations) {
        int32_t kind = loc->GetKind();
        int32_t id = loc->GetId();
        append(&kind, sizeof(int32_t));
        append(&id, sizeof(int32_t));
    }

    int32_t cur_kind = (g_currentScenarioLocation != nullptr) ? g_currentScenarioLocation->GetKind() : 0;
    int32_t cur_id = (g_currentScenarioLocation != nullptr) ? g_currentScenarioLocation->GetId() : 0;
    append(&cur_kind, sizeof(int32_t));
    append(&cur_id, sizeof(int32_t));
    return true;
}

bool ScenarioLoadFromBuffer(const uint8_t* data, size_t size) {
    const size_t min_size = sizeof(ScenarioState) + 16 * sizeof(AssortGenParams) + 3 * sizeof(int32_t);
    if (data == nullptr || size < min_size) {
        return false;
    }

    size_t offset = 0;
    auto read_bytes = [&](void* dst, size_t len) -> bool {
        if (offset + len > size) {
            return false;
        }
        std::memcpy(dst, data + offset, len);
        offset += len;
        return true;
    };

    ScenarioState new_state = {};
    AssortGenParams new_shops[4][4] = {};
    if (!read_bytes(&new_state, sizeof(ScenarioState))) {
        return false;
    }
    for (int32_t i = 0; i < 4; i++) {
        for (int32_t j = 0; j < 4; j++) {
            if (!read_bytes(&new_shops[i][j], sizeof(AssortGenParams))) {
                return false;
            }
        }
    }

    int32_t count = 0;
    if (!read_bytes(&count, sizeof(int32_t)) || count < 0 || count > 256) {
        return false;
    }

    std::vector<std::pair<int32_t, int32_t>> avail;
    avail.reserve(count);
    for (int32_t i = 0; i < count; i++) {
        int32_t kind = 0;
        int32_t id = 0;
        if (!read_bytes(&kind, sizeof(int32_t)) || !read_bytes(&id, sizeof(int32_t))) {
            return false;
        }
        avail.push_back({kind, id});
    }

    int32_t cur_kind = 0;
    int32_t cur_id = 0;
    if (!read_bytes(&cur_kind, sizeof(int32_t)) || !read_bytes(&cur_id, sizeof(int32_t))) {
        return false;
    }

    g_scenarioState = new_state;
    for (int32_t i = 0; i < 4; i++) {
        for (int32_t j = 0; j < 4; j++) {
            g_ShopsAssortment[i][j] = new_shops[i][j];
        }
    }

    InitAllScenatioLocations();
    g_availableLocations.clear();
    for (const auto& entry : avail) {
        if (entry.first == 1) {
            ScenarioMakeMissionAvailable(entry.second);
        } else if (entry.first == 2) {
            ScenarioMakeTownAvailable(entry.second);
        }
    }
    g_currentScenarioLocation = (cur_kind != 0) ? ScenarioFindLocation(cur_kind, cur_id) : nullptr;
    ActiveCampaign().scenario_dirty = true;
    return true;
}

bool ScenarioBuildSyncPayload(std::vector<uint8_t>& out) {
    CampaignRuntime& rt = ActiveCampaign();
    out.clear();
    auto append = [&out](const void* ptr, size_t len) {
        const uint8_t* bytes = static_cast<const uint8_t*>(ptr);
        out.insert(out.end(), bytes, bytes + len);
    };

    uint8_t version = 1;
    uint8_t flags = 0;
    if (rt.is_city) {
        flags |= 0x01;
    }
    if (rt.mission_complete_notified) {
        flags |= 0x02;
    }
    uint16_t main_pid = rt.main_player_id;
    int32_t cur_kind = (rt.current_location != nullptr) ? rt.current_location->GetKind() : 0;
    int32_t cur_id = (rt.current_location != nullptr) ? rt.current_location->GetId() : 0;
    if (rt.in_mission && rt.active_mission_id > 0) {
        cur_kind = 1;
        cur_id = rt.active_mission_id;
    } else if (rt.is_city) {
        cur_kind = 2;
        cur_id = rt.current_town_id;
    }

    append(&version, 1);
    append(&flags, 1);
    append(&main_pid, 2);
    append(&cur_kind, 4);
    append(&cur_id, 4);
    append(&rt.state, sizeof(ScenarioState));

    uint16_t avail_count = static_cast<uint16_t>(IntSize(rt.available_locations));
    append(&avail_count, 2);
    for (ScenarioLocation* loc : rt.available_locations) {
        uint8_t kind = static_cast<uint8_t>(loc->GetKind());
        uint16_t id = static_cast<uint16_t>(loc->GetId());
        append(&kind, 1);
        append(&id, 2);
    }
    return true;
}

bool ScenarioApplySyncPayload(const uint8_t* data, size_t size) {
    const size_t header_size = 1 + 1 + 2 + 4 + 4 + sizeof(ScenarioState) + 2;
    if (data == nullptr || size < header_size) {
        return false;
    }

    size_t offset = 0;
    auto read_bytes = [&](void* dst, size_t len) -> bool {
        if (offset + len > size) {
            return false;
        }
        std::memcpy(dst, data + offset, len);
        offset += len;
        return true;
    };

    uint8_t version = 0;
    uint8_t flags = 0;
    uint16_t main_pid = 0;
    int32_t cur_kind = 0;
    int32_t cur_id = 0;
    ScenarioState new_state = {};
    uint16_t avail_count = 0;

    if (!read_bytes(&version, 1) || version != 1) {
        return false;
    }
    if (!read_bytes(&flags, 1) ||
        !read_bytes(&main_pid, 2) ||
        !read_bytes(&cur_kind, 4) ||
        !read_bytes(&cur_id, 4) ||
        !read_bytes(&new_state, sizeof(ScenarioState)) ||
        !read_bytes(&avail_count, 2)) {
        return false;
    }
    if (offset + static_cast<size_t>(avail_count) * 3 > size) {
        return false;
    }

    CampaignRuntime& rt = ActiveCampaign();
    rt.state = new_state;
    InitAllScenatioLocations();
    rt.available_locations.clear();
    for (uint16_t i = 0; i < avail_count; i++) {
        uint8_t kind = 0;
        uint16_t id = 0;
        read_bytes(&kind, 1);
        read_bytes(&id, 2);
        if (kind == 1) {
            ScenarioMakeMissionAvailable(id);
        } else if (kind == 2) {
            ScenarioMakeTownAvailable(id);
        }
    }

    rt.current_location = (cur_kind != 0) ? ScenarioFindLocation(cur_kind, cur_id) : nullptr;
    rt.client_synced = true;
    rt.client_is_city = (flags & 0x01) != 0;
    rt.client_mission_complete = (flags & 0x02) != 0;
    rt.client_main_player_id = main_pid;
    rt.client_current_kind = cur_kind;
    rt.client_current_id = cur_id;
    return true;
}



// scenario.dll: 100033be
void __stdcall ScenarioNewGame() {
    memset(&g_scenarioState, 0, 0x1000);

    InitAllScenatioLocations();

    for (int i = 0; i < 20; i++) {
        g_scenarioState.locationEntryStates[i] = 0;
    }

    g_scenarioState.scenarioChapter = 10;

    g_availableLocations.clear();
    g_availableLocations.push_back(&g_scenarioLocationTown1_1);

    ScenarioEnterLocation(&g_scenarioLocationTown1_1);

    for (int i = 0; i < 4; i++) {
        g_ShopsAssortment[1][i].min_cost = 0;
        g_ShopsAssortment[1][i].max_cost = 1500;
        g_ShopsAssortment[1][i].max_count = ((1 < i) - 1 & 0x50) + 20;
        g_ShopsAssortment[1][i].max_same_count = (i < 2) + 1;
    }

    g_ShopsAssortment[1][0].flags = 0x1381cc03;
    g_ShopsAssortment[1][1].flags = 0x10418103;
    g_ShopsAssortment[1][2].flags = 0x28018100;
    g_ShopsAssortment[1][3].flags = AssortFlags::ALLOW_CONSUMABLES;

    for (int i = 0; i < 4; i++) {
        g_ShopsAssortment[2][i].min_cost = 0;
        g_ShopsAssortment[2][i].max_cost = 5000;

        if (i == 0 || i == 3) {
            g_ShopsAssortment[2][i].max_count = 100;
        } else {
            g_ShopsAssortment[2][i].max_count = 20;
        }

        if (i == 0 || i == 3) {
            g_ShopsAssortment[2][i].max_same_count = 2;
        } else {
            g_ShopsAssortment[2][i].max_same_count = 1;
        }
    }

    g_ShopsAssortment[2][0].flags = 0x1383c305;
    g_ShopsAssortment[2][1].flags = 0x2bc3c304;
    g_ShopsAssortment[2][2].flags = AssortFlags::ALLOW_CONSUMABLES;
    g_ShopsAssortment[2][3].flags = 0x10438305;

    ActiveCampaign().scenario_dirty = true;
}


// scenario.dll: 10001d0e
void __stdcall ScenarioSetVar(int32_t id, int32_t value) {
    if (g_scenarioState.vars[id] != value) {
        g_scenarioState.vars[id] = value;
        ActiveCampaign().scenario_dirty = true;
    }
}

// scenario.dll: 100032c0
void __stdcall ScenarioTalkTo(uint32_t t) {
    ScenarioTavernEntryId talk(t);
    uint32_t entry = talk.entry_id;
    uint32_t id = talk.talk_or_mission_id;
    uint32_t kind = talk.kind;

    if (kind == ScenarioTavernEntryId::KIND_DIALOG_NPC) {
        if (entry == 5) {
            g_scenarioState.locationEntryStates[4] = 1;
            g_scenarioState.locationEntryLocationIds[4] = 3;
            g_scenarioState.laterSceneStateLowConfidence = 2;
        }

        if (entry == 675 && id == 78) {
            g_scenarioState.specialDialogStateLowConfidence = 2;
            g_ShopsAssortment[3][3].flags.shape_mask |= (1u << item_shape::elven);
        }
    } else if (kind == ScenarioTavernEntryId::KIND_HIREABLE_ALLY) {
        g_scenarioState.locationEntrySelectionFlags[entry - 1] = g_scenarioState.locationEntrySelectionFlags[entry - 1] == 0 ? 1 : 0;
    } else if (kind == ScenarioTavernEntryId::KIND_UNLOCK_MISSION) {
        ScenarioMakeMissionAvailable(id);

        if (id == g_scenarioLocationMission10.GetId()) {
            g_scenarioState.startMissionAllowed = 1;
        }

        if (entry == 22 && id == 30) {
            g_scenarioState.locationEntryStates[1] = 1;
            g_scenarioState.locationEntryLocationIds[1] = 2;
        }
    }
    ActiveCampaign().scenario_dirty = true;
}


// scenario.dll: 10003a20
void ScenarioLocation::Read(BinaryFile* fl) {
    fl->Read(&this->id, 4);
    fl->Read(&this->kind, 4);
    fl->Read(&this->rect, sizeof(Rect));
}

// scenario.dll: 10003990
void ScenarioLocation::Write(BinaryFile* fl) {
    fl->Write(&this->id, 4);
    fl->Write(&this->kind, 4);
    fl->Write(&this->rect, sizeof(Rect));
}
