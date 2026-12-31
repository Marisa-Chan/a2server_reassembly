#ifndef DB_H_INCLUDED
#define DB_H_INCLUDED

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace db {

class Result {
public:
    virtual ~Result() = default;

    virtual int NumRows() const = 0;
    virtual bool NextRow() = 0;

    virtual std::string GetString(const std::string& field) const = 0;
    int32_t GetInt(const std::string& field) const;
    int64_t GetInt64(const std::string& field) const;
};

class Database {
public:
    virtual ~Database() = default;

    virtual bool Open() = 0;
    virtual void Close() = 0;
    virtual bool IsOpen() const = 0;

    virtual std::string LastError() const = 0;

    virtual bool Execute(const std::string& query) = 0;
    virtual std::unique_ptr<Result> Query(const std::string& query) = 0;
    virtual int AffectedRows() const = 0;

    virtual std::string Escape(const std::string& str) const = 0;
    virtual std::string FormatBlob(const uint8_t* data, size_t size) const;

    virtual bool CreateTables() = 0;
    virtual bool CreateTableCheckpoint() = 0;
    virtual bool CreateTableTreasure() = 0;
    virtual bool UpdateVersion1() = 0;
    virtual bool UpdateAllowFemale() = 0;
    virtual bool UpdateReclassed() = 0;
    virtual bool UpdateSigil() = 0;
    virtual bool UpdateCheckpoint() = 0;
    virtual bool UpdateCirclesAndTreasures(bool* added_character_columns = nullptr) = 0;
    virtual bool UpdateCampaign() = 0;
    virtual bool RenameTable(const std::string& from, const std::string& to) = 0;

protected:
    virtual bool HasColumn(const std::string& table, const std::string& column) = 0;
    bool UpdateCirclesAndTreasuresColumns(const char* circles_type,
                                          const char* treasures_type,
                                          bool* added_character_columns);
};

} // namespace db

#endif // DB_H_INCLUDED
