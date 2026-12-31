#ifndef DB_MYSQL_H_INCLUDED
#define DB_MYSQL_H_INCLUDED

#include <cstdint>
#include <memory>
#include <string>

#include "db.h"

namespace db {

struct MySqlConfig {
    std::string host;
    uint16_t port = 3306;
    std::string user;
    std::string password;
    std::string database;
};

class MySqlDatabase : public Database {
public:
    explicit MySqlDatabase(MySqlConfig config);
    ~MySqlDatabase() override;

    bool Open() override;
    void Close() override;
    bool IsOpen() const override;

    std::string LastError() const override;

    bool Execute(const std::string& query) override;
    std::unique_ptr<Result> Query(const std::string& query) override;
    int AffectedRows() const override;

    std::string Escape(const std::string& str) const override;

    bool CreateTables() override;
    bool CreateTableCheckpoint() override;
    bool CreateTableTreasure() override;
    bool UpdateVersion1() override;
    bool UpdateAllowFemale() override;
    bool UpdateReclassed() override;
    bool UpdateSigil() override;
    bool UpdateCheckpoint() override;
    bool UpdateCirclesAndTreasures(bool* added_character_columns = nullptr) override;
    bool UpdateCampaign() override;
    bool RenameTable(const std::string& from, const std::string& to) override;

protected:
    bool HasColumn(const std::string& table, const std::string& column) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace db

#endif // DB_MYSQL_H_INCLUDED
