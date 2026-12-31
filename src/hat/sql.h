#ifndef SQL_HPP_INCLUDED
#define SQL_HPP_INCLUDED

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "db.h"

void SQL_SetDatabase(std::unique_ptr<db::Database> database);
db::Database* SQL_GetDatabase();

bool SQL_Init();
void SQL_Close();
bool SQL_CheckConnected();

class CCharacter;

std::string SQL_Escape(std::string string);
std::string SQL_FormatBlob(const std::vector<uint8_t>& data);
std::string SQL_BuildInsertCharacterQuery(uint32_t login_id, CCharacter& chr);

std::string SQL_Error();

void SQL_DropTables();
void SQL_CreateTables();
void SQL_CreateTableCheckpoint();
void SQL_FixShelves();

void SQL_UpdateTables();

void SQL_UpdateVersion1();
void SQL_UpdateAllowFemale();
void SQL_UpdateReclassed();
void SQL_UpdateSigil();
void SQL_UpdateCheckpoint();
void SQL_UpdateCirclesAndTreasures(bool force_backfill = false);
void SQL_UpdateCampaign();

int SQL_Query(std::string query);
std::unique_ptr<db::Result> SQL_Select(const std::string& query);
int SQL_AffectedRows();

struct SimpleSQL {
    std::string query;
    bool success;
    std::unique_ptr<db::Result> result;

    // Execute a query. If it's a SELECT/PRAGMA query, stores the result.
    SimpleSQL(std::string query);
    ~SimpleSQL() = default;

    operator bool() const {
        return this->success;
    }
};

#endif // SQL_HPP_INCLUDED
