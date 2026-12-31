#pragma once

#include "save_data.hpp"
#include "rng.hpp"

#include <bit>
#include <sqlite3.h>
#include <stdexcept>
#include <type_traits>

namespace saves::sql {

using Integer=sqlite3_int64;
inline Integer bits(std::uint64_t v) { return std::bit_cast<Integer>(v); }
inline Integer checksum(std::span<const std::uint8_t> data) {
    std::uint64_t h=0;
    for (auto v:data) h=rng::hash(h,v);
    return bits(h);
}

inline void check(int result) {
    if (result!=SQLITE_OK) throw std::runtime_error(sqlite3_errstr(result));
}
struct Database {
    sqlite3* db=nullptr;
    ~Database() { if (db) sqlite3_close(db); }
    void exec(const char* sql) { check(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)); }
    void migrateMissions();
    void open(const Location& location) {
        if (location.file.has_parent_path()) std::filesystem::create_directories(location.file.parent_path());
        auto path=location.file.u8string();
        check(sqlite3_open_v2(reinterpret_cast<const char*>(path.c_str()),&db,
                              SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,nullptr));
        sqlite3_busy_timeout(db,3000);
        exec("CREATE TABLE IF NOT EXISTS clock(seed INTEGER PRIMARY KEY,steps INTEGER,sun REAL,seconds REAL);"
             "CREATE TABLE IF NOT EXISTS missions_progress(seed INTEGER PRIMARY KEY,"
             "trophy INTEGER NOT NULL,imported INTEGER NOT NULL,"
             "completed_lo INTEGER NOT NULL,completed_hi INTEGER NOT NULL);"
             "CREATE TABLE IF NOT EXISTS police(seed INTEGER PRIMARY KEY,data BLOB,checkval INTEGER);"
             "CREATE TABLE IF NOT EXISTS regions(id INTEGER PRIMARY KEY,layout INTEGER,data BLOB,checkval INTEGER);"
             "CREATE TABLE IF NOT EXISTS campaigns(region INTEGER,window INTEGER,layout INTEGER,data BLOB,checkval INTEGER,"
             "PRIMARY KEY(region,window)) WITHOUT ROWID;"
             "CREATE TABLE IF NOT EXISTS cells(region INTEGER,x INTEGER,z INTEGER,data BLOB,checkval INTEGER,"
             "PRIMARY KEY(region,x,z)) WITHOUT ROWID;");
        migrateMissions();
    }
};

struct Query {
    sqlite3_stmt* q=nullptr;
    Query(Database& db,const char* sql) { check(sqlite3_prepare_v2(db.db,sql,-1,&q,nullptr)); }
    ~Query() { sqlite3_finalize(q); }
    void integer(int col,Integer v) { check(sqlite3_bind_int64(q,col,v)); }
    void real(int col,double v) { check(sqlite3_bind_double(q,col,v)); }
    Integer integer(int col) const { return sqlite3_column_int64(q,col); }
    double real(int col) const { return sqlite3_column_double(q,col); }
    bool next() {
        const int rc=sqlite3_step(q);
        if (rc==SQLITE_ROW) return true;
        if (rc!=SQLITE_DONE) check(rc);
        return false;
    }
    void finish() { next(); check(sqlite3_reset(q)); }
    void put(int col,const Bytes& data) {
        check(sqlite3_bind_blob64(q,col,data.data(),data.size(),SQLITE_TRANSIENT));
        integer(col+1,checksum(data));
        finish();
    }
    template<class T> std::span<const std::uint8_t> blob(int col) const {
        auto* ptr=static_cast<const std::uint8_t*>(sqlite3_column_blob(q,col));
        const int length=sqlite3_column_bytes(q,col);
        // A region can contain several million small ember records. Single
        // cells keep their existing validation bound.
        constexpr int maxBlob=std::is_same_v<T,Region> ? (512<<20) : (128<<20);
        if (!ptr || length<=0 || length>maxBlob) return {};
        return {ptr,std::size_t(length)};
    }
    template<class T> bool get(int col,T& value) {
        const auto data=blob<T>(col);
        return !data.empty() && checksum(data)==integer(col+1) && decode(data,value);
    }
};

bool readIndexed(Database& db,const Location& location,Snapshot& snapshot,DamageIndex& cells);

}
