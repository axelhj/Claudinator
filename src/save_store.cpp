#include "save_data.hpp"
#include "mission_store.hpp"
#include "missions/mission.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <sqlite3.h>
#include <bit>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <type_traits>
#include <unordered_set>

namespace saves {
namespace {
constexpr unsigned version=2;

std::uint64_t fingerprint(const town::Plan& p) {
    if (p.frame().streaming)
        return rng::hash(p.frame().worldSeed,version,0xC41701,p.frame().id,p.seed(),town::kChartHalfCells);
    auto h=rng::hash(p.frame().worldSeed,version,p.frame().id,p.seed(),
        p.bounds().halfCells.x,p.bounds().halfCells.y,p.roads().roads.size(),p.plots().size(),
        p.airfields().size(),p.harbours().size(),p.studios().size(),p.showrooms().size());
    const auto point=[&](glm::dvec2 at) { h=rng::hash(h,std::llround(at.x),std::llround(at.y)); };
    for (const auto& a:p.airfields()) {
        point(a.centre);
        h=rng::hash(h,std::llround(a.length),std::llround(a.height),int(a.military));
    }
    const auto sample=[&](const auto& items,auto inspect) {
        const auto stride=std::max<std::size_t>(1,items.size()/64);
        for (std::size_t i=0;i<items.size();i+=stride) inspect(items[i]);
    };
    sample(p.plots(),[&](const auto& b){point(b.centre); h=rng::hash(h,b.seed);});
    sample(p.roads().roads,[&](const auto& r){
        h=rng::hash(h,r.pts.size());
        if (!r.pts.empty()) { point(r.pts.front()); point(r.pts.back()); }
    });
    for (int i=1;i<32;++i) {
        const auto q=p.bounds().half()*glm::dvec2(std::cos(i*2.4),std::sin(i*2.4))*(i/32.);
        h=rng::hash(h,std::llround(p.island().ground(q)));
    }
    return h;
}

using Integer=sqlite3_int64;
Integer bits(std::uint64_t v) { return std::bit_cast<Integer>(v); }
Integer checksum(std::span<const std::uint8_t> data) {
    std::uint64_t h=0;
    for (auto v:data) h=rng::hash(h,v);
    return bits(h);
}

void check(int result) {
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
    template<class T> bool get(int col,T& value) {
        auto* ptr=static_cast<const std::uint8_t*>(sqlite3_column_blob(q,col));
        const int length=sqlite3_column_bytes(q,col);
        // A region can contain several million small ember records. Single
        // cells keep their existing validation bound.
        constexpr int maxBlob=std::is_same_v<T,Region> ? (512<<20) : (128<<20);
        if (!ptr || length<=0 || length>maxBlob) return false;
        const std::span data(ptr,std::size_t(length));
        return checksum(data)==integer(col+1) && decode(data,value);
    }
};
// Two SQLite integers cover all 75 missions. OR keeps an older travelling
// window from clearing any completions earned since its snapshot.
static_assert(missions::kMissions<=128);
void mergeMissions(Database& db,const MissionRecords& records) {
    Query status(db,"INSERT INTO missions_progress(seed,trophy,imported,completed_lo,completed_hi) "
                    "VALUES(?,?,?,?,?) ON CONFLICT(seed) DO UPDATE SET "
                    "trophy=max(trophy,excluded.trophy),imported=max(imported,excluded.imported),"
                    "completed_lo=completed_lo|excluded.completed_lo,"
                    "completed_hi=completed_hi|excluded.completed_hi");
    for (const auto& [seed,record]:records) {
        std::uint64_t mask[2]{};
        for (int id:record.ids)
            if (id>=0 && id<missions::kMissions) mask[id/64]|=std::uint64_t{1}<<(id%64);
        status.integer(1,bits(seed));
        status.integer(2,record.trophy);
        status.integer(3,record.imported);
        status.integer(4,bits(mask[0]));
        status.integer(5,bits(mask[1]));
        status.finish();
    }
}

void Database::migrateMissions() {
    if (!Query(*this,"SELECT 1 FROM sqlite_master WHERE type='table' "
                     "AND name IN ('mission_progress','missions_completed')").next()) return;
    exec("BEGIN IMMEDIATE");
    MissionRecords old;
    if (Query(*this,"SELECT 1 FROM sqlite_master WHERE type='table' AND name='mission_progress'").next()) {
        Query status(*this,"SELECT seed,trophy,imported FROM mission_progress");
        while (status.next()) {
            auto& record=old[std::uint64_t(status.integer(0))];
            record.trophy=status.integer(1)!=0;
            record.imported=status.integer(2)!=0;
        }
    }
    if (Query(*this,"SELECT 1 FROM sqlite_master WHERE type='table' AND name='missions_completed'").next()) {
        Query done(*this,"SELECT seed,mission_id FROM missions_completed");
        while (done.next()) {
            const auto id=done.integer(1);
            if (id>=0 && id<missions::kMissions)
                old[std::uint64_t(done.integer(0))].ids.insert(int(id));
        }
    }
    mergeMissions(*this,old);
    exec("DROP TABLE IF EXISTS missions_completed; DROP TABLE IF EXISTS mission_progress; COMMIT;");
}

}

Location location(const std::filesystem::path& directory,const town::Plan& plan) {
    auto seed=plan.frame().worldSeed;
    const auto& f=plan.frame();
    auto file="seed-"+std::to_string(seed)+(f.streaming ? "-regional.sqlite3" : ".sqlite3");
    Location location{directory/file,seed,fingerprint(plan),f.id};
    if (f.streaming) {
        const auto key=grid::pack(f.province.x,f.province.y);
        location.window=f.neighbours==15 ? key : rng::hash(key,0xC418,int(f.neighbours));
    }
    return location;
}

bool readMissions(const std::filesystem::path& file, MissionRecords& records) try {
    if (!std::filesystem::exists(file)) return true;
    Database db;
    db.open(Location{file});
    Query status(db,"SELECT seed,trophy,imported,completed_lo,completed_hi FROM missions_progress");
    while (status.next()) {
        auto& record=records[std::uint64_t(status.integer(0))];
        record.trophy=status.integer(1)!=0;
        record.imported=status.integer(2)!=0;
        const std::uint64_t mask[]{std::uint64_t(status.integer(3)),std::uint64_t(status.integer(4))};
        for (int id=0;id<missions::kMissions;++id)
            if ((mask[id/64]>>(id%64))&1) record.ids.insert(id);
    }
    return true;
} catch (const std::exception& e) {
    std::fprintf(stderr,"Mission progress read failed: %s\n",e.what());
    return false;
}

bool writeMissions(const std::filesystem::path& file, const MissionRecords& records) try {
    Database db;
    db.open(Location{file});
    db.exec("BEGIN IMMEDIATE");
    mergeMissions(db,records);
    db.exec("COMMIT");
    return true;
} catch (const std::exception& e) {
    std::fprintf(stderr,"Mission progress write failed: %s\n",e.what());
    return false;
}

Result read(const Location& l,Snapshot& s,Read scope) try {
    s={};
    if (!std::filesystem::exists(l.file)) return Result::Empty;
    Database db;
    db.open(l);
    db.exec("BEGIN");
    // Another window of the active chart inherits live damage and clocks.
    // Read only its private campaign, even if the latest snapshot on disk
    // contains several million burned trees.
    const auto campaign=[&] {
        Query fronts(db,"SELECT data,checkval FROM campaigns WHERE region=? AND window=? AND layout=?");
        fronts.integer(1,l.region);
        fronts.integer(2,bits(*l.window));
        fronts.integer(3,bits(l.fingerprint));
        s.hasCampaign=fronts.next();
        Region local;
        if (s.hasCampaign && !fronts.get(0,local)) return false;
        s.region.battles=std::move(local.battles);
        return true;
    };
    if (scope==Read::CampaignOnly)
        return l.window && campaign() ? (s.hasCampaign ? Result::Loaded : Result::Empty) : Result::Error;
    Query time(db,"SELECT steps,sun,seconds FROM clock WHERE seed=?");
    time.integer(1,bits(l.seed));
    if (!time.next()) return Result::Empty;
    s.clock={std::uint64_t(time.integer(0)),time.real(1),time.real(2)};
    if (!std::isfinite(s.clock.daylight) || !std::isfinite(s.clock.seconds) ||
        s.clock.seconds<0 || s.clock.daylight<0) return Result::Error;
    Query record(db,"SELECT data,checkval FROM police WHERE seed=?");
    record.integer(1,bits(l.seed));
    if (record.next() && !record.get(0,s.record)) return Result::Error;
    Query region(db,"SELECT layout,data,checkval FROM regions WHERE id=?");
    region.integer(1,l.region);
    if (!region.next() || region.integer(0)!=bits(l.fingerprint)) return Result::GlobalClock;
    if (!region.get(1,s.region)) return Result::Error;
    if (l.window && !campaign()) return Result::Error;
    Query cells(db,"SELECT x,z,data,checkval FROM cells WHERE region=?");
    cells.integer(1,l.region);
    while (cells.next()) {
        auto& cell=s.cells.emplace_back();
        if (!cells.get(2,cell) || cell.damage.coord.x!=cells.integer(0) ||
            cell.damage.coord.z!=cells.integer(1)) return Result::Error;
    }
    return Result::Loaded;
} catch (const std::exception& e) {
    std::fprintf(stderr,"World save read failed: %s\n",e.what());
    return Result::Error;
}

// One indexed read on entering a region. A pristine cell with a newly
// burning tree has no damage row yet. Never overwrite an unreadable row.
std::vector<Patch> otherFires(const Location& l) try {
    if (!std::filesystem::exists(l.file)) return {};
    Database db;
    db.open(l);
    db.exec("BEGIN");
    Query time(db,"SELECT 1 FROM clock WHERE seed=?");
    time.integer(1,bits(l.seed));
    if (!time.next()) return {};
    Query list(db,"SELECT id,layout,data,checkval FROM regions WHERE id<>?");
    list.integer(1,l.region);
    Query cell(db,"SELECT data,checkval FROM cells WHERE region=? AND x=? AND z=?");
    std::vector<Patch> result;
    while (list.next()) {
        Patch p;
        if (list.integer(0)<0 || list.integer(0)>=town::kRegionCount || !list.get(2,p.region)) continue;
        p.id=unsigned(list.integer(0));
        p.fingerprint=std::bit_cast<std::uint64_t>(list.integer(1));
        auto& r=p.region;
        if (r.embers.empty() && r.fires.empty() && r.burning.empty()) continue;
        bool valid=true;
        std::unordered_set<std::uint64_t> seen;
        auto get=[&](grid::CellCoord c) {
            if (!valid || !seen.insert(grid::key(c)).second) return;
            cell.integer(1,p.id);
            cell.integer(2,c.x);
            cell.integer(3,c.z);
            auto& data=p.cells.emplace_back();
            data.damage.coord=c;
            if (cell.next()) valid=cell.get(0,data) && data.damage.coord==c;
            check(sqlite3_reset(cell.q));
        };
        for (auto& b:r.fires) get(b.cell);
        for (auto& e:r.embers) get(e.tree.cell);
        for (auto& f:r.burning) get(f.cell);
        for (auto& stand:r.stands) get(stand.cell);
        // A newly generated stand may contain damage older than the fire.
        // Query the chart index in 16 km blocks, covering even a continuous
        // five-hour chain of 24 m crown transfers at 27 s per generation.
        if (l.window && !r.embers.empty()) {
            constexpr int side=64;
            static_assert(side*grid::kCellSize>24.*(1.+fire::kWildfireLife/27.));
            Query nearby(db,"SELECT x,z FROM cells WHERE region=? AND x>=? AND x<? AND z>=? AND z<?");
            std::unordered_set<std::uint64_t> blocks;
            for (const auto& e:r.embers) {
                const auto c=e.tree.cell;
                if (std::abs(double(c.x))>town::kChartHalfCells || std::abs(double(c.z))>town::kChartHalfCells) continue;
                const auto x=grid::floorDiv(c.x,side),z=grid::floorDiv(c.z,side);
                if (!blocks.insert(grid::pack(x,z)).second) continue;
                nearby.integer(1,p.id);
                nearby.integer(2,(x-1)*side);
                nearby.integer(3,(x+2)*side);
                nearby.integer(4,(z-1)*side);
                nearby.integer(5,(z+2)*side);
                while (nearby.next()) get({int(nearby.integer(0)),int(nearby.integer(1))});
                check(sqlite3_reset(nearby.q));
            }
        }
        if (valid) result.push_back(std::move(p));
    }
    return result;
} catch (const std::exception& e) {
    std::fprintf(stderr,"Could not resume remote fires: %s\n",e.what());
    return {};
}

bool write(const Location& l,const Snapshot& s,bool replace) try {
    Database db;
    db.open(l);
    db.exec("BEGIN IMMEDIATE");
    if (replace) {
        Query remove(db,"DELETE FROM cells WHERE region=?");
        remove.integer(1,l.region);
        remove.finish();
    }
    Query time(db,"INSERT OR REPLACE INTO clock VALUES(?,?,?,?)");
    time.integer(1,bits(l.seed));
    time.integer(2,bits(s.clock.steps));
    time.real(3,s.clock.daylight);
    time.real(4,s.clock.seconds);
    time.finish();
    Query record(db,"INSERT OR REPLACE INTO police VALUES(?,?,?)");
    record.integer(1,bits(l.seed));
    record.put(2,encode(s.record));
    Query region(db,"INSERT OR REPLACE INTO regions VALUES(?,?,?,?)");
    region.integer(1,l.region);
    region.integer(2,bits(l.fingerprint));
    region.put(3,encode(s.region));
    if (l.window) {
        Query fronts(db,"INSERT OR REPLACE INTO campaigns VALUES(?,?,?,?,?)");
        fronts.integer(1,l.region);
        fronts.integer(2,bits(*l.window));
        fronts.integer(3,bits(l.fingerprint));
        Region local;
        local.battles=s.region.battles;
        fronts.put(4,encode(local));
    }
    Query cells(db,"INSERT OR REPLACE INTO cells VALUES(?,?,?,?,?)");
    auto update=[&](unsigned id,const std::vector<Cell>& changed) {
        cells.integer(1,id);
        for (const auto& c:changed) {
            cells.integer(2,c.damage.coord.x);
            cells.integer(3,c.damage.coord.z);
            cells.put(4,encode(c));
        }
    };
    update(l.region,s.cells);
    Query remote(db,"UPDATE regions SET data=?,checkval=? WHERE id=? AND layout=?");
    for (const auto& patch:s.away) {
        if (patch.id==l.region || patch.id>=town::kRegionCount) continue;
        remote.integer(3,patch.id);
        remote.integer(4,bits(patch.fingerprint));
        remote.put(1,encode(patch.region));
        if (sqlite3_changes(db.db)) update(patch.id,patch.cells);
    }
    db.exec("COMMIT");
    return true;
} catch (const std::exception& e) {
    std::fprintf(stderr,"World save write failed: %s\n",e.what());
    return false;
}

}
