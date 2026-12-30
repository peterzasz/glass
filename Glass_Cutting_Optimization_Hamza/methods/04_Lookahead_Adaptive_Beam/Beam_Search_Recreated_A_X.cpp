// Reconstructed bounded beam search with adaptive suffix search.
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

struct Rect {
    int x, y, w, h;
};

struct Item {
    int id, w, h, stack, seq;
};

struct Node {
    int plate, id, x, y, w, h, type, cut, parent;
};

struct Params {
    int plates = 100, W = 6000, H = 3210, min1 = 100, max1 = 3500, min2 = 100, waste = 20;
};

vector<string> split(const string &s) {
    vector<string> a;
    string t;
    stringstream ss(s);
    while (getline(ss, t, ';')) {
        if (!t.empty() && t.back() == '\r')
            t.pop_back();
        a.push_back(t);
    }
    return a;
}

vector<vector<string>> csv(const string &path) {
    ifstream f(path);
    if (!f)
        throw runtime_error("Cannot open " + path);
    vector<vector<string>> v;
    string s;
    while (getline(f, s))
        if (!s.empty())
            v.push_back(split(s));
    return v;
}

bool overlaps(Rect a, Rect b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

struct Solver {
    Params p;
    vector<Item> items;
    vector<vector<Rect>> defects;
    map<int, vector<int>> stacks;

    struct State {
        vector<size_t> next;
        vector<Node> nodes;
        int placed = 0, usedPlates = 0;
    };
    vector<int> stackIds;
    map<int, int> stackPos;

    bool clean(int plate, Rect r) const {
        for (auto d : defects[plate])
            if (overlaps(r, d))
                return false;
        return true;
    }

    bool verticalSafe(int plate, int x) const {
        for (auto d : defects[plate])
            if (d.x < x && x < d.x + d.w)
                return false;
        return true;
    }

    bool verticalSegmentSafe(int plate, int x, int y, int h) const {
        for (auto d : defects[plate])
            if (d.x < x && x < d.x + d.w && d.y < y + h && y < d.y + d.h)
                return false;
        return true;
    }

    bool horizontalSafe(int plate, int x, int y, int w) const {
        for (auto d : defects[plate])
            if (d.x < x + w && x < d.x + d.w && d.y < y && y < d.y + d.h)
                return false;
        return true;
    }

    int add(State &s, int plate, int x, int y, int w, int h, int type, int cut, int parent) const {
        int id = (int) s.nodes.size();
        s.nodes.push_back({plate, id, x, y, w, h, type, cut, parent});
        return id;
    }

    // Only the next unplaced item in each stack is eligible.
    vector<int> available(const State &s) const {
        vector<int> a;
        for (size_t j = 0; j < stackIds.size(); ++j) {
            auto &v = stacks.at(stackIds[j]);
            if (s.next[j] < v.size())
                a.push_back(v[s.next[j]]);
        }
        return a;
    }

    struct Choice {
        int idx = -1, w = 0, h = 0, sw = 0;
        double score = -1e100;
    };

    // Check rotations, minimum waste and defects before accepting a row.
    Choice rowChoice(const State &s, int plate, int x, int y, int sw, int strategy, mt19937 &rng) const {
        Choice best;
        for (int idx : available(s))
            for (int rot = 0; rot < (strategy >= 100 && strategy < 200 ? 1 : 2); ++rot) {
                const Item &it = items[idx];
                int w = rot ? it.h : it.w, h = rot ? it.w : it.h;
                if (w > sw || h > p.H - y || h < p.min2)
                    continue;
                int right = sw - w;
                if (right && right < p.waste)
                    continue;
                int bottom = p.H - y - h;
                if (bottom && bottom < p.waste)
                    continue;
                if (!horizontalSafe(plate, x, y + h, sw) || !clean(plate, {x, y, w, h}))
                    continue;
                // Check the actual length of a third-stage cut.
                if (right && !verticalSegmentSafe(plate, x + w, y, h))
                    continue;
                double area = (double) w * h, score = area / (double) sw + 0.0001 * area;
                int mode = strategy % 10;
                if (mode == 1)
                    score = area / (double) sw + 0.3 * h;
                if (mode == 2)
                    score = area / (double) sw + 0.2 * w;
                if (mode == 3)
                    score = area / (double) sw + 0.001 * area;
                if (mode == 4)
                    score = area / (double) sw + 2.0 * h + 0.0001 * area;
                if (mode == 5)
                    score = area / (double) sw + 2.0 * w + 0.0001 * area;
                if (mode == 6)
                    score = area / (double) sw + 0.7 * min(w, h);
                if (mode == 7)
                    score = area / (double) sw + 0.7 * max(w, h);
                if (mode == 8)
                    score = area / (double) sw + 0.0004 * area + 0.2 * h;
                if (mode == 9)
                    score = area / (double) sw + 0.0004 * area + 0.2 * w;
                score += uniform_real_distribution<double>(0, strategy == 0 ? 150.0 : 50.0 + 25 * (strategy % 7))(rng);
                if (score > best.score)
                    best = {idx, w, h, sw, score};
            }
        return best;
    }

    struct Strip {
        int sw = 0;
        vector<Choice> rows;
        vector<vector<Choice>> groups;
        vector<pair<int, int>> wasteRows;
        int packed = 0;
        double value = -1e100;
    };

    Strip planStrip(const State &start, int plate, int x, int sw, int strategy, mt19937 &rng) const {
        Strip result;
        result.sw = sw;
        State s;
        s.next = start.next;
        int y = 0;
        while (y < p.H) {
            Choice ch = rowChoice(s, plate, x, y, sw, strategy, rng);
            if (ch.idx >= 0) {
                result.rows.push_back(ch);
                vector<Choice> group{ch};
                result.packed += ch.w * ch.h;
                s.next[stackPos.at(items[ch.idx].stack)]++;
                int used = ch.w;
                // Append compatible items; mode 300 and above permits fourth-stage trimming.
                if (strategy >= 200)
                    while (used < sw) {
                        Choice extra;
                        for (int idx : available(s))
                            for (int rot = 0; rot < 2; ++rot) {
                                auto it = items[idx];
                                int w = rot ? it.h : it.w, h = rot ? it.w : it.h;
                                int rem = sw - used - w;
                                if ((strategy >= 300 ? (h > ch.h || (h != ch.h && (ch.h - h < p.waste
                                    || !horizontalSafe(plate, x + used, y + h, w)))) : h != ch.h) || rem < 0 || (rem
                                    && rem < p.waste) || !clean(plate, {x + used, y, w, h}) || (rem
                                    && !verticalSegmentSafe(plate, x + used + w, y, ch.h)))
                                    continue;
                                double score = (strategy % 2 ? w : double(w) * h / ch.h) + uniform_real_distribution<double>(0, 100)(rng);
                                if (score > extra.score)
                                    extra = {idx, w, h, sw, score};
                            }
                        if (extra.idx < 0)
                            break;
                        group.push_back(extra);
                        used += extra.w;
                        result.packed += extra.w * extra.h;
                        s.next[stackPos.at(items[extra.idx].stack)]++;
                    }
                result.groups.push_back(move(group));
                y += ch.h;
                continue;
            }
            // A legal waste row may pass a defect without cutting through it.
            int jump = -1;
            for (auto d : defects[plate])
                if (d.x < x + sw && x < d.x + d.w && d.y + d.h > y) {
                    int v = max(y + p.waste, d.y + d.h);
                    if (v <= p.H && (p.H - v == 0 || p.H - v >= p.waste) && horizontalSafe(plate, x, v, sw) && (jump < 0
                        || v < jump))
                        jump = v;
                }
            if (jump < 0 || jump == y) {
                if (y < p.H)
                    result.wasteRows.push_back({y, p.H - y});
                break;
            }
            if (jump - y < p.waste)
                break;
            result.wasteRows.push_back({y, jump - y});
            y = jump;
        }
        if (result.rows.empty())
            return result;
        result.value = result.packed / (double)(sw * p.H) + 0.005 * result.rows.size();
        return result;
    }

    // Emit the guillotine cut tree and advance stack positions in cutting order.
    bool commitStrip(State &s, int plate, int x, const Strip &plan, int root) const {
        if (plan.rows.empty())
            return false;
        int strip = add(s, plate, x, 0, plan.sw, p.H, -2, 1, root);
        int y = 0;
        size_t wi = 0, ri = 0;
        while (y < p.H) {
            if (wi < plan.wasteRows.size() && plan.wasteRows[wi].first == y) {
                int h = plan.wasteRows[wi++].second;
                add(s, plate, x, y, plan.sw, h, -1, 2, strip);
                y += h;
                continue;
            }
            if (ri >= plan.groups.size()) {
                add(s, plate, x, y, plan.sw, p.H - y, -1, 2, strip);
                break;
            }
            const auto &g = plan.groups[ri++];
            int h = g[0].h;
            int row = strip;
            bool split = g.size() > 1 || g[0].w < plan.sw;
            if (split)
                row = add(s, plate, x, y, plan.sw, h, -2, 2, strip);
            int xx = x;
            for (auto z : g) {
                if (z.h < h) {
                    int cell = add(s, plate, xx, y, z.w, h, -2, 3, row);
                    add(s, plate, xx, y, z.w, z.h, items[z.idx].id, 4, cell);
                    add(s, plate, xx, y + z.h, z.w, h - z.h, -1, 4, cell);
                }
                else
                    add(s, plate, xx, y, z.w, h, items[z.idx].id, split ? 3 : 2, row);
                xx += z.w;
                s.next[stackPos.at(items[z.idx].stack)]++;
                s.placed++;
            }
            if (xx < x + plan.sw)
                add(s, plate, xx, y, x + plan.sw - xx, h, -1, 3, row);
            y += h;
        }
        return true;
    }

    State attempt(int strategy, unsigned seed, State s) const {
        mt19937 rng(seed);
        if (s.next.empty())
            s.next.assign(stackIds.size(), 0);
        for (int plate = s.usedPlates; plate < p.plates && s.placed < (int) items.size(); ++plate) {
            int x = 0;
            bool started = false;
            int root = -1;
            while (x < p.W && s.placed < (int) items.size()) {
                vector<int> widths;
                for (int idx : available(s)) {
                    auto it = items[idx];
                    for (int w : {it.w, it.h})
                        if (w >= p.min1 && w <= p.max1 && x + w <= p.W)
                            widths.push_back(w);
                }
                for (int idx : available(s)) {
                    auto it = items[idx];
                    for (int w : {it.w, it.h})
                        for (int pad : {20, 100, 250})
                            if (w + pad <= p.max1 && x + w + pad <= p.W)
                                widths.push_back(w + pad);
                }
                if (strategy >= 200) {
                    auto av = available(s);
                    for (int i : av)
                        for (int j : av)
                            if (i != j)
                                for (int r = 0; r < 2; r++)
                                    for (int t = 0; t < 2; t++) {
                                        auto a = items[i], b = items[j];
                                        int w = (r ? a.h : a.w) + (t ? b.h : b.w);
                                        if ((strategy >= 300 || (r ? a.w : a.h) == (t ? b.w : b.h)) && w >= p.min1
                                            && w <= p.max1 && x + w <= p.W)
                                            widths.push_back(w);
                                    }
                }
                sort(widths.begin(), widths.end());
                widths.erase(unique(widths.begin(), widths.end()), widths.end());
                if (widths.size() > 180) {
                    shuffle(widths.begin(), widths.end(), rng);
                    widths.resize(180);
                }
                Strip best;
                vector<Strip> pool;
                for (int sw : widths) {
                    if (!verticalSafe(plate, x + sw))
                        continue;
                    int rem = p.W - x - sw;
                    if (rem > 0 && rem < p.waste)
                        continue;
                    Strip trial = planStrip(s, plate, x, sw, strategy, rng);
                    if (trial.rows.empty())
                        continue;
                    double val = trial.value + (strategy % 3 == 0 ? 0.0 : strategy % 3 == 1 ? 0.000000015 : 0.000000025) * trial.packed;
                    if (strategy % 5 == 0)
                        val -= 0.00022 * sw;
                    if (strategy % 5 == 1)
                        val += 0.00002 * sw;
                    trial.value = val;
                    pool.push_back(move(trial));
                }
                if (pool.empty())
                    break;
                sort(pool.begin(), pool.end(), [](const Strip &a, const Strip &b) {
                    return a.value > b.value;
                });
                size_t limit = 1;
                if (strategy % 5 == 1 && x == 0)
                    limit = min<size_t>(3, pool.size());
                if (strategy % 5 == 2 && x == 0)
                    limit = min<size_t>(2, pool.size());
                size_t pick = uniform_int_distribution<size_t>(0, limit - 1)(rng);
                if (x == 0 && (strategy % 5 == 1 || strategy % 5 == 2)) {
                    double top = -1e100;
                    size_t chosen = pick;
                    for (size_t a = 0; a < min<size_t>(4, pool.size()); ++a) {
                        const auto &first = pool[a];
                        State next;
                        next.next = s.next;
                        for (const auto &g : first.groups)
                            for (auto z : g)
                                next.next[stackPos.at(items[z.idx].stack)]++;
                        // Estimate how well a second strip fits after the first.
                        int nx = x + first.sw, rem = p.W - nx;
                        double future = 0;
                        set<int> ws;
                        for (int idx : available(next)) {
                            auto it = items[idx];
                            for (int w : {it.w, it.h})
                                if (w >= p.min1 && w <= p.max1 && w <= rem)
                                    ws.insert(w);
                        }
                        if (rem >= p.min1 && rem <= p.max1)
                            ws.insert(rem);
                        for (int w : ws) {
                            if (!verticalSafe(plate, nx + w) || (rem - w > 0 && rem - w < p.waste))
                                continue;
                            auto t = planStrip(next, plate, nx, w, strategy, rng);
                            future = max(future, double(t.packed));
                        }
                        double score = first.packed + future + 0.12 * first.value * p.H * first.sw;
                        if (score > top) {
                            top = score;
                            chosen = a;
                        }
                    }
                    pick = chosen;
                }
                best = move(pool[pick]);
                if (!started) {
                    root = add(s, plate, 0, 0, p.W, p.H, -2, 0, -1);
                    started = true;
                }
                commitStrip(s, plate, x, best, root);
                x += best.sw;
            }
            if (!started)
                break;
            if (x < p.W)
                add(s, plate, x, 0, p.W - x, p.H, s.placed == (int) items.size() ? -3 : -1, 1, root);
            ++s.usedPlates;
        }
        return s;
    }

    State beamAttempt(int strategy, unsigned seed, int width, State initial) const {

        struct Branch {
            State s;
            int x = 0, root = -1;
            long long area = 0;
            double rank = 0;
        };
        mt19937 rng(seed);
        if (initial.next.empty())
            initial.next.assign(stackIds.size(), 0);
        long long initArea = 0;
        for (size_t j = 0; j < stackIds.size(); ++j)
            for (size_t k = 0; k < initial.next[j]; ++k) {
                auto it = items[stacks.at(stackIds[j])[k]];
                initArea += 1LL * it.w * it.h;
            }
        vector<Branch> parents{{move(initial), 0, -1, initArea, 0}};
        auto order = [](const Branch &a, const Branch &b) {
            if (a.rank != b.rank)
                return a.rank > b.rank;
            return a.x < b.x;
        };
        for (int plate = parents[0].s.usedPlates; plate < p.plates; ++plate) {
            vector<Branch> frontier = move(parents), closed;
            for (auto &b : frontier) {
                b.x = 0;
                b.root = -1;
            }
            State bestComplete;
            int bestR = -1;
            for (int depth = 0; !frontier.empty() && depth < p.W / p.min1 + 1; ++depth) {
                vector<Branch> children;
                for (const Branch &b : frontier) {
                    if (b.x > 0) {
                        Branch q = b;
                        if (q.x < p.W)
                            add(q.s, plate, q.x, 0, p.W - q.x, p.H, q.s.placed == (int) items.size() ? -3 : -1, 1, q.root);
                        q.s.usedPlates = plate + 1;
                        if (q.s.placed == (int) items.size()) {
                            if (p.W - q.x > bestR) {
                                bestR = p.W - q.x;
                                bestComplete = move(q.s);
                            }
                            continue;
                        }
                        q.rank = double(q.area);
                        closed.push_back(move(q));
                    }
                    if (b.x == p.W)
                        continue;
                    vector<int> widths;
                    auto av = available(b.s);
                    for (int idx : av) {
                        auto it = items[idx];
                        for (int w : {it.w, it.h})
                            for (int pad : {0, 20, 100, 250})
                                widths.push_back(w + pad);
                    }
                    for (int i : av)
                        for (int j : av)
                            if (i != j)
                                for (int wi : {items[i].w, items[i].h})
                                    for (int wj : {items[j].w, items[j].h})
                                        widths.push_back(wi + wj);
                    widths.push_back(p.W - b.x);
                    sort(widths.begin(), widths.end());
                    widths.erase(unique(widths.begin(), widths.end()), widths.end());
                    widths.erase(remove_if(widths.begin(), widths.end(), [&](int w) {
                        int rem = p.W - b.x - w;
                        return w < p.min1 || w > p.max1 || rem < 0 || (rem && rem < p.waste)
                            || !verticalSafe(plate, b.x + w);
                    }), widths.end());
                    if (widths.size() > 110) {
                        shuffle(widths.begin(), widths.end(), rng);
                        widths.resize(110);
                    }
                    vector<Strip> opts;
                    for (int sw : widths) {
                        auto t = planStrip(b.s, plate, b.x, sw, strategy, rng);
                        if (t.rows.empty())
                            continue;
                        opts.push_back(move(t));
                    }
                    // Rank strips by packed area and keep a bounded set of candidates.
                    auto utility = [&](const Strip &t) {
                        return double(t.packed) - 0.83 * p.H * t.sw;
                    };
                    sort(opts.begin(), opts.end(), [&](const Strip &a, const Strip &c) {
                        return utility(a) > utility(c);
                    });
                    if (opts.size() > size_t(width))
                        opts.resize(width);
                    for (const auto &t : opts) {
                        Branch q = b;
                        if (q.root < 0)
                            q.root = add(q.s, plate, 0, 0, p.W, p.H, -2, 0, -1);
                        commitStrip(q.s, plate, q.x, t, q.root);
                        q.x += t.sw;
                        q.area += t.packed;
                        q.rank = q.area + 0.83 * p.H * (p.W - q.x);
                        children.push_back(move(q));
                    }
                }
                sort(children.begin(), children.end(), order);
                frontier.clear();
                // Discard equivalent stack-progress and width states.
                set<pair<vector<size_t>, int>> seen;
                for (auto &q : children) {
                    if (!seen.insert({q.s.next, q.x}).second)
                        continue;
                    frontier.push_back(move(q));
                    if (frontier.size() >= size_t(width))
                        break;
                }
            }
            if (bestR >= 0)
                return bestComplete;
            sort(closed.begin(), closed.end(), order);
            parents.clear();
            set<vector<size_t>> seen;
            for (auto &q : closed) {
                if (!seen.insert(q.s.next).second)
                    continue;
                parents.push_back(move(q));
                if (parents.size() >= size_t(width))
                    break;
            }
            if (parents.empty())
                return State{};
        }
        return parents[0].s;
    }

    void output(const State &s, const string &path) const {
        ofstream f(path);
        if (!f)
            throw runtime_error("Cannot write " + path);
        f << "PLATE_ID;NODE_ID;X;Y;WIDTH;HEIGHT;TYPE;CUT;PARENT\n";
        for (auto n : s.nodes) {
            f << n.plate << ';' << n.id << ';' << n.x << ';' << n.y << ';' << n.w << ';' << n.h << ';' << n.type << ';'
                << n.cut << ';';
            if (n.parent >= 0)
                f << n.parent;
            f << '\n';
        }
    }
};

int main(int argc, char **argv) {
    try {
        if (argc < 5) {
            cerr
                << "Usage: glass_solver batch.csv defects.csv global_param.csv solution.csv [restarts=200] [F|R|PL|PL2|OL|ALL] [NO|DA|WH|HW|ALL]\n";
            return 2;
        }
        Solver sol;
        auto pp = csv(argv[3]);
        for (size_t i = 1; i < pp.size(); ++i) {
            if (pp[i].size() < 2)
                continue;
            auto k = pp[i][0];
            int v = stoi(pp[i][1]);
            if (k == "nPlates")
                sol.p.plates = v;
            else if (k == "widthPlates")
                sol.p.W = v;
            else if (k == "heightPlates")
                sol.p.H = v;
            else if (k == "min1Cut")
                sol.p.min1 = v;
            else if (k == "max1Cut")
                sol.p.max1 = v;
            else if (k == "min2Cut")
                sol.p.min2 = v;
            else if (k == "minWaste")
                sol.p.waste = v;
        }
        sol.defects.resize(sol.p.plates);
        auto dd = csv(argv[2]);
        for (size_t i = 1; i < dd.size(); ++i) {
            auto &r = dd[i];
            if (r.size() < 6)
                continue;
            int plate = stoi(r[1]);
            if (plate >= 0 && plate < sol.p.plates)
                sol.defects[plate].push_back({(int) stod(r[2]),(int) stod(r[3]),(int) ceil(stod(r[4])),(int) ceil(stod(r[5]))});
        }
        auto bb = csv(argv[1]);
        for (size_t i = 1; i < bb.size(); ++i) {
            auto &r = bb[i];
            if (r.size() < 5)
                continue;
            int idx = (int) sol.items.size();
            sol.items.push_back({stoi(r[0]), stoi(r[1]), stoi(r[2]), stoi(r[3]), stoi(r[4])});
            sol.stacks[sol.items.back().stack].push_back(idx);
        }
        for (auto & [id, v] : sol.stacks) {
            sort(v.begin(), v.end(), [&](int a, int b) {
                return sol.items[a].seq < sol.items[b].seq;
            });
            sol.stackPos[id] = (int) sol.stackIds.size();
            sol.stackIds.push_back(id);
        }
        int restarts = argc >= 6 ? max(1, stoi(argv[5])) : 120;
        string method = argc >= 7 ? argv[6] : "ALL", ordering = argc >= 8 ? argv[7] : "ALL";
        const set<string> methods = {"F", "R", "PL", "PL2", "OL", "ALL"};
        const set<string> orders = {"NO", "DA", "WH", "HW", "ALL"};
        if (!methods.count(method) || !orders.count(ordering))
            throw runtime_error("method must be F/R/PL/PL2/OL/ALL and order NO/DA/WH/HW/ALL");
        auto residualWidth = [](const Solver::State &st) {
            int width = 0;
            for (const auto &n : st.nodes)
                if (n.plate == st.usedPlates - 1 && n.type == -3)
                    width = max(width, n.w);
            return width;
        };
        Solver::State best;
        bool found = false;
        int completed = 0;
        if (argc >= 9) {
            best.next.assign(sol.stackIds.size(), 0);
            auto data = csv(argv[8]);
            map<int, int> ids;
            for (int j = 0; j < (int) sol.items.size(); ++j)
                ids[sol.items[j].id] = j;
            for (size_t j = 1; j < data.size(); ++j) {
                auto &r = data[j];
                Node n{stoi(r[0]), stoi(r[1]), stoi(r[2]), stoi(r[3]), stoi(r[4]), stoi(r[5]), stoi(r[6]), stoi(r[7]), r.size() > 8 && !r[8].empty() ? stoi(r[8]) : -1};
                best.nodes.push_back(n);
                best.usedPlates = max(best.usedPlates, n.plate + 1);
                if (n.type >= 0) {
                    best.placed++;
                    best.next[sol.stackPos.at(sol.items[ids.at(n.type)].stack)]++;
                }
            }
            found = true;
        }
        Solver::State current = best;
        mt19937 control(argc >= 10 ? stoul(argv[9]) : 982347);
        vector<double> weights(4, 1.0);
        for (int k = 0; k < restarts; ++k) {
            int strategy = k == 0 ? (method == "F" ? 100 : 0) : (k % 10);
            if (method == "F" && k > 0)
                strategy += 100;
            if (ordering == "DA" && k > 0)
                strategy = 3 + (k % 2) * 5;
            if (ordering == "WH" && k > 0)
                strategy = 2 + (k % 2) * 7;
            if (ordering == "HW" && k > 0)
                strategy = 1 + (k % 2) * 3;
            if (method == "PL" && k > 0)
                strategy = 6 + k % 2;
            if (method == "PL2" && k > 0)
                strategy = 8 + k % 2;
            if (method == "OL" && k > 0)
                strategy = 4 + k % 2;
            if (method == "ALL")
                strategy += (k % 4 == 0 ? 300 : k % 4 == 1 ? 200 : k % 4 == 2 ? 300 : 0);
            int op = discrete_distribution < int > (weights.begin(), weights.end())(control);
            Solver::State prefix;
            // Choose a suffix length using the adaptive neighborhood weights.
            if (found && current.usedPlates > 0 && op != 3) {
                int n = current.usedPlates;
                int lo = op == 0 ? 1 : op == 1 ? min(4, n) : min(10, n);
                int hi = op == 0 ? min(4, n) : op == 1 ? min(12, n) : n;
                int depth = uniform_int_distribution<int>(lo, hi)(control);
                int keep = n - depth;
                prefix.next.assign(sol.stackIds.size(), 0);
                prefix.usedPlates = keep;
                map<int, int> ids;
                for (int j = 0; j < (int) sol.items.size(); ++j)
                    ids[sol.items[j].id] = j;
                for (auto n : current.nodes)
                    if (n.plate < keep) {
                        prefix.nodes.push_back(n);
                        if (n.type >= 0) {
                            prefix.placed++;
                            prefix.next[sol.stackPos.at(sol.items[ids.at(n.type)].stack)]++;
                        }
                    }
            }
            auto s = sol.beamAttempt(strategy < 200 ? 300 + strategy : strategy, control(), argc >= 11 ? max(1, stoi(argv[10])) : 8, move(prefix));
            if (s.placed == (int) sol.items.size()) {
                auto cost = [&](const Solver::State &z) {
                    return double(z.usedPlates) * sol.p.W - residualWidth(z);
                };
                // Accept some worse candidates while the temperature cools.
                double delta = cost(s) - cost(current);
                double temp = 2600 * pow(0.05, double(k) / restarts);
                bool improve = !found || cost(s) < cost(best);
                bool accept = current.placed != (int) sol.items.size() || delta <= 0
                    || uniform_real_distribution<double>(0, 1)(control) < exp(-delta / temp);
                if (accept)
                    current = s;
                weights[op] = max(0.15, 0.9 * weights[op] + 0.1 * (improve ? 5 : accept ? 1.5 : 0.2));
                if (k % 25 == 24)
                    current = best;
            }
            if (s.placed == (int) sol.items.size())
                completed++;
            // Prefer more placed items, then fewer plates, then larger last-plate residual.
            if (!found || s.placed > best.placed || (s.placed == best.placed && (s.usedPlates < best.usedPlates
                || (s.usedPlates == best.usedPlates && residualWidth(s) > residualWidth(best))))) {
                best = move(s);
                found = true;
                cerr << "improvement " << k << ": " << best.usedPlates << " residual " << residualWidth(best) << "\n";
                sol.output(best, argv[4]);
            }
        }
        if (best.placed != (int) sol.items.size()) {
            cerr << "INCOMPLETE: " << best.placed << "/" << sol.items.size() << " items, no CSV written.\n";
            return 1;
        }
        sol.output(best, argv[4]);
        cerr << "CANDIDATE generated: " << best.placed << " items, " << best.usedPlates
            << " plates; last-plate residual width " << residualWidth(best) << "; feasible restarts " << completed << "/"
            << restarts << ". CHECKER VALIDATION REQUIRED.\n";
        return 0;
    }
    catch (const exception & e) {
        cerr << "ERROR: " << e.what() << '\n';
        return 2;
    }
}
