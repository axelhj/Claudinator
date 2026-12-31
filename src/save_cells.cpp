#include "damage_index.hpp"
#include "planning_batch.hpp"
#include "save_database.hpp"

#include <chrono>
#include <cstdio>

namespace saves {
namespace {
using Coord=grid::CellCoord;
using ReadClock=std::chrono::steady_clock;

struct Reader {
    sql::Query query;
    Reader(sql::Database& db,unsigned region)
        : query(db,"SELECT data,checkval FROM cells WHERE region=? AND x=? AND z=?") {
        query.integer(1,region);
    }
    struct Row {
        Coord cell;
        Bytes data;
        sql::Integer expected;
        bool decodeInto(Cell& out) const {
            return sql::checksum(data)==expected && decode(data,out) && out.damage.coord==cell;
        }
    };
    bool copy(Coord c,Row& row) {
        query.integer(2,c.x);
        query.integer(3,c.z);
        if (!query.next()) return false;
        const auto blob=query.blob<Cell>(0);
        if (blob.empty()) return false;
        row.cell=c;
        row.data.assign(blob.begin(),blob.end());
        row.expected=query.integer(1);
        sql::check(sqlite3_reset(query.q));
        return true;
    }
    bool read(Coord c,Cell& out) {
        query.integer(2,c.x);
        query.integer(3,c.z);
        const bool ok=query.next() && query.get(0,out) && out.damage.coord==c;
        sql::check(sqlite3_reset(query.q));
        return ok;
    }
};
}

bool sql::readIndexed(Database& db,const Location& location,Snapshot& s,DamageIndex& index) {
    const auto start=ReadClock::now();
    Query keys(db,"SELECT x,z FROM cells WHERE region=?");
    keys.integer(1,location.region);
    std::vector<Coord> rows;
    while (keys.next()) {
        const auto x=keys.integer(0),z=keys.integer(1);
        if (std::abs(double(x))>town::kChartHalfCells+2. || std::abs(double(z))>town::kChartHalfCells+2.) return false;
        rows.push_back({int(x),int(z)});
    }
    DamageIndex::nearest(rows,index.focus);
    FireReserve required;
    for (const auto& b:s.region.fires) required.protect(b.cell);
    for (const auto& b:s.region.burning) required.protect(b.cell);
    for (const auto& e:s.region.embers) required.protect(e.tree.cell);
    Reader input(db,location.region);
    std::size_t sample=0;
    const auto needed=[&](Coord c) {
        return !index.full() || DamageIndex::visible(c,index.focus) || required.contains(c);
    };
    const auto account=[&](Cell& current) {
        index.loaded(current);
        if (index.count()-sample>=32768) {
            const double seconds=std::chrono::duration<double>(ReadClock::now()-start).count();
            index.budget.measure(index.count(),seconds);
            sample=index.count();
        }
    };
    // Read SQLite on one thread. Above a small save's worth of data,
    // verify and decode independent cells concurrently, retaining the
    // near-to-far order when publishing and adjusting the budget.
    constexpr std::size_t window=512;
    std::vector<Reader::Row> pending;
    auto it=rows.begin();
    while (it!=rows.end()) {
        if (!needed(*it)) {
            index.park(*it++);
            continue;
        }
        if (index.count()<16384 || index.full() || rows.end()-it<16) {
            auto& current=s.cells.emplace_back();
            if (!input.read(*it++,current)) return false;
            account(current);
            continue;
        }
        if (pending.empty()) pending.resize(window);
        std::size_t n=0,bytes=0;
        while (it!=rows.end() && n<window && bytes<2u*1024*1024) {
            if (!input.copy(*it++,pending[n])) return false;
            bytes+=pending[n++].data.size();
        }
        const auto begin=s.cells.size();
        s.cells.resize(begin+n);
        std::atomic<bool> valid=true;
        town::planBatch<8,4>(n,[&](std::size_t i) {
            if (!pending[i].decodeInto(s.cells[begin+i])) valid=false;
        });
        if (!valid) return false;
        std::size_t end=begin;
        for (std::size_t i=begin;i<begin+n;++i) {
            auto& current=s.cells[i];
            if (!needed(current.damage.coord)) {
                index.park(current.damage.coord);
                continue;
            }
            account(current);
            if (i!=end) s.cells[end]=std::move(current);
            ++end;
        }
        s.cells.resize(end);
    }
    if (index.count()>=65536 || index.sleeping())
        std::printf("Damage index: %zu objects in %zu/%zu cells, measured capacity %zu in %.3f s\n",
            index.count(),s.cells.size(),rows.size(),index.budget.limit,
            std::chrono::duration<double>(ReadClock::now()-start).count());
    return true;
}

std::optional<std::vector<Cell>> fetch(const Location& location,std::span<const Coord> cells) try {
    sql::Database db;
    db.open(location);
    db.exec("BEGIN");
    sql::Query current(db,"SELECT layout FROM regions WHERE id=?");
    current.integer(1,location.region);
    if (!current.next() || current.integer(0)!=sql::bits(location.fingerprint)) return {};
    Reader input(db,location.region);
    std::vector<Cell> result(cells.size());
    for (std::size_t i=0;i<cells.size();++i)
        if (!input.read(cells[i],result[i])) return {};
    return result;
} catch (const std::exception& e) {
    std::fprintf(stderr,"Could not restore nearby damage: %s\n",e.what());
    return {};
}

}
