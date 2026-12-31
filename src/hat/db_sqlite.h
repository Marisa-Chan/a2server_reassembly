#ifndef DB_SQLITE_H_INCLUDED
#define DB_SQLITE_H_INCLUDED

#include <memory>
#include <string>

#include "db.h"

namespace db {

class SqliteDatabase : public Database {
public:
    explicit SqliteDatabase(std::string path);
    ~SqliteDatabase() override;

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

#endif // DB_SQLITE_H_INCLUDED
