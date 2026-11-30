// Writing Studio 0.122: a book's plan as it is, and putting it back (Library::planState, restorePlanState), so a plan
// import can be undone as a whole.
#include "studio/library.hpp"

#include "internal.hpp"

#include <algorithm>
#include <set>

namespace studio {

using detail::Stmt;

Library::PlanState Library::planState(const Id& bookId, const std::vector<std::string>& alsoSettings) const {
    PlanState s;
    const Book* b = book(bookId);
    if (!b) return s;
    s.valid = true;
    s.book = *b;
    s.alsoSettings = alsoSettings;
    std::set<std::string> ids{bookId};
    for (const ManuscriptNode& n : nodes_)
        if (n.bookId == bookId) {
            s.nodes.push_back(n);
            s.contents[n.id] = nodeContent(n.id);
            ids.insert(n.id);
        }
    std::set<Id> series;
    for (const Membership& m : memberships_) if (m.bookId == bookId) series.insert(m.seriesId);
    for (const Membership& m : memberships_) if (series.count(m.seriesId)) s.memberships.push_back(m);
    Stmt q(db_, "SELECT key, value FROM meta WHERE key LIKE 'setting:%'");
    while (q && q.row()) {
        const std::string key = q.text(0).substr(8);
        bool mine = false;
        for (const std::string& id : ids) if (!id.empty() && key.find(id) != std::string::npos) { mine = true; break; }
        if (mine) s.settings[key] = q.text(1);
    }
    for (const std::string& k : alsoSettings) s.settings[k] = setting(k);
    return s;
}

bool Library::restorePlanState(const PlanState& s) {
    if (!s.valid || !book(s.book.id)) { error_ = "No such book."; return false; }
    const Id bookId = s.book.id;
    // Series the book has joined since: left again.
    for (const Membership& m : std::vector<Membership>(memberships_))
        if (m.bookId == bookId) {
            bool had = false;
            for (const Membership& o : s.memberships) had = had || (o.bookId == bookId && o.seriesId == m.seriesId);
            if (!had) removeBookFromSeries(bookId, m.seriesId);
        }
    std::set<Id> before;
    for (const ManuscriptNode& n : s.nodes) before.insert(n.id);
    std::set<std::string> ids{bookId};
    for (const ManuscriptNode& n : nodes_) if (n.bookId == bookId) ids.insert(n.id);
    for (const Id& id : before) ids.insert(id);
    if (!begin()) return false;
    // Settings: as they were; those made since, cleared.
    std::vector<std::string> now;
    {
        Stmt q(db_, "SELECT key FROM meta WHERE key LIKE 'setting:%'");
        while (q && q.row()) {
            const std::string key = q.text(0).substr(8);
            for (const std::string& id : ids) if (!id.empty() && key.find(id) != std::string::npos) { now.push_back(key); break; }
        }
    }
    for (const std::string& k : now)
        if (!s.settings.count(k)) {
            Stmt d(db_, "DELETE FROM meta WHERE key = ?1");
            d.bind(1, "setting:" + k);
            if (!d.run()) { error_ = sqlite3_errmsg(db_); rollback(); return false; }
        }
    for (const auto& [k, v] : s.settings) {
        Stmt w(db_, "INSERT INTO meta(key, value) VALUES (?1, ?2) ON CONFLICT(key) DO UPDATE SET value = excluded.value");
        w.bind(1, "setting:" + k).bind(2, v);
        if (!w.run()) { error_ = sqlite3_errmsg(db_); rollback(); return false; }
    }
    // Nodes made since: gone (children first, though the foreign key would take them anyway).
    for (const ManuscriptNode& n : std::vector<ManuscriptNode>(nodes_))
        if (n.bookId == bookId && !before.count(n.id)) {
            Stmt d(db_, "DELETE FROM nodes WHERE id = ?1");
            d.bind(1, n.id);
            if (!d.run()) { error_ = sqlite3_errmsg(db_); rollback(); return false; }
        }
    // Nodes as they were: parents first, so a parent is there before its children.
    std::vector<ManuscriptNode> order = s.nodes;
    std::stable_sort(order.begin(), order.end(), [&](const ManuscriptNode& a, const ManuscriptNode& b) {
        auto depth = [&](const ManuscriptNode& n) {
            int d = 0;
            for (Id p = n.parentId; !p.empty() && d < 8; ++d) {
                Id next;
                for (const ManuscriptNode& o : s.nodes) if (o.id == p) next = o.parentId;
                p = next;
            }
            return d;
        };
        return depth(a) < depth(b);
    });
    for (const ManuscriptNode& n : order)
        if (!saveNode(n)) { rollback(); return false; }
    for (const auto& [id, content] : s.contents) {
        Stmt c(db_, "UPDATE nodes SET content = ?2 WHERE id = ?1");
        c.bind(1, id).bind(2, content);
        if (!c.run()) { error_ = sqlite3_errmsg(db_); rollback(); return false; }
    }
    if (!saveBook(s.book)) { rollback(); return false; }
    for (const Membership& m : s.memberships)
        if (membership(m.seriesId, m.bookId) && !saveMembership(m)) { rollback(); return false; }
    if (!commit()) return false;
    if (!load()) return false;
    if (!begin()) return false;
    if (!updateBookWordCountTx(bookId)) { rollback(); return false; }
    return commit();
}

}  // namespace studio
